#pragma once

#include "itunes_transfer.h"
#include <windows.h>
#include <oleauto.h>
#include <setupapi.h>
#include <tlhelp32.h>
#include <memory>
#include <optional>
#include <cstdio>
#include <cwchar>
#include <utility>

namespace ipod::itunes
{
	inline void require_file(const std::wstring& path)
	{
		const auto attributes = GetFileAttributesW(path.c_str());
		if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY))
			throw std::runtime_error("A file is missing or inaccessible. Check your selection and any network drives.");
	}

	// Use the out-of-process Automation server. No iTunes SDK headers,
	// in-process Apple DLLs or shell command line are needed for this path.
	class value
	{
		VARIANT data{};

		struct invoke_details
		{
			EXCEPINFO info{};
			~invoke_details()
			{
				SysFreeString(info.bstrSource);
				SysFreeString(info.bstrDescription);
				SysFreeString(info.bstrHelpFile);
			}
		};

		static void check(HRESULT hr, const char* operation, EXCEPINFO* details = nullptr)
		{
			if (SUCCEEDED(hr))
				return;

			// DISP_E_EXCEPTION is the Automation wrapper. iTunes puts its
			// actual error code and localized description in EXCEPINFO.
			const bool exception = hr == DISP_E_EXCEPTION && details;
			if (exception && details->pfnDeferredFillIn)
				details->pfnDeferredFillIn(details);
			const HRESULT code = exception && details->scode ? details->scode :
				exception && details->wCode ? details->wCode : hr;
			char error[180];
			std::snprintf(error, sizeof(error), "iTunes %s failed (0x%08lX).", operation, static_cast<unsigned long>(code));
			std::string message(error);
			if (static_cast<unsigned long>(code) == 0xA0040203UL) // ITUNES_E_OBJECTLOCKED
				message += " The selected destination is read-only in iTunes.";
			if (exception && details->bstrDescription && *details->bstrDescription)
			{
				const auto text = details->bstrDescription;
				const int bytes = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
				if (bytes > 1)
				{
					std::string description(bytes, '\0');
					if (WideCharToMultiByte(CP_UTF8, 0, text, -1, description.data(), bytes, nullptr, nullptr))
						message.append("\r\n").append(description.data(), bytes - 1);
				}
			}
			if (std::string_view(operation) == "CreatePlaylistInSource")
				message += "\r\n\r\nCheck manual music management in iTunes. To prepare a local playlist, "
					"right-click the tracks and choose Add to iTunes on this PC.";
			throw std::runtime_error(message);
		}

		value invoke(const wchar_t* name, WORD flags, VARIANT* args = nullptr, UINT count = 0) const
		{
			if (data.vt != VT_DISPATCH || !data.pdispVal)
				throw std::runtime_error("iTunes returned no Automation object.");
			auto key = const_cast<LPOLESTR>(name);
			DISPID id;
			const std::string operation(name, name + std::wcslen(name)); // ASCII member names
			check(data.pdispVal->GetIDsOfNames(IID_NULL, &key, 1, LOCALE_USER_DEFAULT, &id), operation.c_str());
			DISPID property = DISPID_PROPERTYPUT;
			const bool setting = flags == DISPATCH_PROPERTYPUT;
			DISPPARAMS parameters{args, setting ? &property : nullptr, count, setting ? 1u : 0u};
			invoke_details details;
			value result;
			check(data.pdispVal->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT, flags,
				&parameters, setting ? nullptr : &result.data, &details.info, nullptr), operation.c_str(), &details.info);
			return result;
		}

		explicit value(const std::wstring& text)
		{
			data.vt = VT_BSTR;
			data.bstrVal = SysAllocString(text.c_str());
			if (!data.bstrVal)
				throw std::bad_alloc();
		}
	public:
		value() = default;
		~value() { VariantClear(&data); }
		value(const value&) = delete;
		value& operator=(const value&) = delete;
		value(value&& other) noexcept : data(other.data) { VariantInit(&other.data); }

		// Adopt the reference returned by CoCreateInstance or QueryInterface.
		static value take_dispatch(IDispatch* object)
		{
			if (!object)
				throw std::runtime_error("iTunes returned no Automation object.");
			value result;
			result.data.vt = VT_DISPATCH;
			result.data.pdispVal = object;
			return result;
		}

		// A process in another Windows session cannot serve this user. An
		// incomplete snapshot must not be mistaken for permission to start.
		static bool is_running()
		{
			constexpr auto failure = "Windows could not determine whether iTunes is running. Please retry.";
			DWORD session;
			if (!ProcessIdToSessionId(GetCurrentProcessId(), &session))
				throw std::runtime_error(failure);
			const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
			if (snapshot == INVALID_HANDLE_VALUE)
				throw std::runtime_error(failure);
			std::unique_ptr<void, decltype(&CloseHandle)> guard(snapshot, CloseHandle);
			PROCESSENTRY32W entry{};
			entry.dwSize = sizeof(entry);
			for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry))
			{
				if (!_wcsicmp(entry.szExeFile, L"iTunes.exe"))
				{
					DWORD owner;
					if (!ProcessIdToSessionId(entry.th32ProcessID, &owner))
						throw std::runtime_error(failure);
					if (owner == session)
						return true;
				}
			}
			if (GetLastError() != ERROR_NO_MORE_FILES)
				throw std::runtime_error(failure);
			return false;
		}

		static value connect(bool allow_start = false, bool* started = nullptr)
		{
			if (started)
				*started = false;
			CLSID clsid;
			if (FAILED(CLSIDFromProgID(L"iTunes.Application", &clsid)))
				throw std::runtime_error("Desktop iTunes for Windows and its Automation interface are required.");
			const bool running = is_running();
			if (!running && !allow_start)
				throw std::runtime_error("iTunes is closed. Open it to see device details.");
			IDispatch* instance = nullptr;
			check(CoCreateInstance(clsid, nullptr, CLSCTX_LOCAL_SERVER, IID_IDispatch,
				reinterpret_cast<void**>(&instance)), "connection");
			auto app = take_dispatch(instance);
			if (started)
				*started = !running;
			return app;
		}

		void minimize_browser() const
		{
			VARIANT flag{};
			flag.vt = VT_BOOL;
			flag.boolVal = VARIANT_TRUE;
			get(L"BrowserWindow").invoke(L"Minimized", DISPATCH_PROPERTYPUT, &flag, 1);
		}

		// Collection items and newly created playlists may be returned through
		// their base interfaces, which do not expose SoftwareVersion or AddFile.
		value as(const IID& iid) const
		{
			if (data.vt != VT_DISPATCH || !data.pdispVal)
				throw std::runtime_error("iTunes did not return the requested object.");
			IDispatch* object = nullptr;
			check(data.pdispVal->QueryInterface(iid, reinterpret_cast<void**>(&object)), "QueryInterface");
			return take_dispatch(object);
		}

		value get(const wchar_t* name) const { return invoke(name, DISPATCH_PROPERTYGET); }
		value item(long index) const
		{
			VARIANT arg{};
			arg.vt = VT_I4;
			arg.lVal = index;
			return invoke(L"Item", DISPATCH_PROPERTYGET, &arg, 1);
		}
		long number() const
		{
			if (data.vt != VT_I4)
				throw std::runtime_error("Expected a number from iTunes.");
			return data.lVal;
		}
		std::wstring text() const
		{
			if (data.vt != VT_BSTR || !data.bstrVal)
				throw std::runtime_error("Expected text from iTunes.");
			return data.bstrVal;
		}
		value create(const std::wstring& name, value* source) const
		{
			value label(name);
			if (!source)
				return invoke(L"CreatePlaylist", DISPATCH_METHOD, &label.data, 1);

			// IDispatch arguments are reversed. The iSource parameter is a VARIANT*.
			VARIANT args[2]{};
			args[0].vt = VT_BYREF | VT_VARIANT;
			args[0].pvarVal = &source->data;
			args[1] = label.data;
			return invoke(L"CreatePlaylistInSource", DISPATCH_METHOD, args, 2);
		}
		value add(const std::wstring& file) const
		{
			// AddFile also accepts directories. Recheck after the transfer
			// preview and any preceding copies, especially on network shares.
			require_file(file);
			value path(file);
			auto status = invoke(L"AddFile", DISPATCH_METHOD, &path.data, 1);
			if (status.data.vt != VT_DISPATCH || !status.data.pdispVal)
				throw std::runtime_error("iTunes did not accept this file. Check its format and availability.");
			return status;
		}
		value first_track() const { return get(L"Tracks").item(1); }
		void add_existing(value& track) const
		{
			const auto source = get(L"SourceID").number();
			if (track.get(L"SourceID").number() != source)
				throw std::runtime_error("Cannot reuse a track from a different iTunes source.");
			VARIANT arg{};
			arg.vt = VT_BYREF | VT_VARIANT;
			arg.pvarVal = &track.data;
			auto added = invoke(L"AddTrack", DISPATCH_METHOD, &arg, 1);
			if (added.get(L"SourceID").number() != source)
				throw std::runtime_error("iTunes did not confirm the track on the selected source.");
		}
		bool busy() const
		{
			auto flag = get(L"InProgress");
			if (flag.data.vt != VT_BOOL)
				throw std::runtime_error("iTunes did not report progress.");
			return flag.data.boolVal != VARIANT_FALSE;
		}
		long count() const
		{
			auto tracks = get(L"Tracks");
			if (tracks.data.vt != VT_DISPATCH || !tracks.data.pdispVal)
				return 0;
			return tracks.get(L"Count").number();
		}
	};

	// Count physical devices, not the individual interfaces of composite devices.
	inline usb_inventory inspect_usb()
	{
		const auto devices = SetupDiGetClassDevsW(nullptr, L"USB", nullptr, DIGCF_PRESENT | DIGCF_ALLCLASSES);
		if (devices == INVALID_HANDLE_VALUE)
			return {0, 0, false};
		SP_DEVINFO_DATA info{};
		info.cbSize = sizeof(info);
		usb_inventory inventory;
		bool complete = true;
		for (DWORD i = 0; ; ++i)
		{
			if (!SetupDiEnumDeviceInfo(devices, i, &info))
			{
				complete = GetLastError() == ERROR_NO_MORE_ITEMS;
				break;
			}
			wchar_t id[256];
			if (!SetupDiGetDeviceInstanceIdW(devices, &info, id, 256, nullptr))
			{
				complete = false;
				break;
			}
			inventory.observe(id);
		}
		SetupDiDestroyDeviceInfoList(devices);
		inventory.complete = complete;
		return inventory;
	}

	struct target
	{
		device details;
		value source;
	};

	// Call after checking the USB inventory for the current detection attempt.
	inline std::optional<target> inspect_itunes_sources(const value& app)
	{
		auto sources = app.get(L"Sources");
		std::optional<target> selected;
		const auto count = sources.get(L"Count").number();
		for (long index = 1; index <= count; ++index)
		{
			auto source = sources.item(index);
			const long kind = source.get(L"Kind").number();
			if (kind == 5) // ITSourceKindDevice, cannot identify this source
				return {};
			if (kind != 2) // ITSourceKindIPod
				continue;
			if (selected)
				return {};
			constexpr IID ipod_source = {0xcf4d8ace, 0x1720, 0x4fb9, {0xb0, 0xae, 0x98, 0x77, 0x24, 0x9e, 0x89, 0xb0}};
			device details{source.get(L"SourceID").number(), source.get(L"Name").text(),
				source.as(ipod_source).get(L"SoftwareVersion").text()};
			if (details.name.empty() || !supported_version(details.version))
				return {};
			selected.emplace(target{std::move(details), std::move(source)});
		}
		return selected;
	}

	inline std::optional<target> find_touch(const value& app)
	{
		if (!inspect_usb().unambiguous())
			return {};
		return inspect_itunes_sources(app);
	}

	inline value create_playlist(const value& app, const std::wstring& label, const device* requested)
	{
		constexpr IID user_playlist = {0x0a504ded, 0xa0b5, 0x465a, {0x8a, 0x94, 0x50, 0xe2, 0x0d, 0x7d, 0xf6, 0x92}};
		if (!requested)
			return app.create(label, nullptr).as(user_playlist);
		auto current = find_touch(app);
		if (!current || !current->details.matches(*requested))
			throw std::runtime_error("The connected device changed. Check the iPod and retry.");
		auto playlist = app.create(label, &current->source);
		if (playlist.get(L"SourceID").number() != requested->id)
			throw std::runtime_error("iTunes returned a playlist on a different source. No tracks were sent.");
		return playlist.as(user_playlist);
	}
}
