#pragma once

#include <chrono>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ipod::itunes
{
	// ITSourceKindIPod is also used for iPhones and iPads. An iTunes name is
	// only a label. Require one USB touch and one unambiguous iTunes source.
	struct device
	{
		long id;
		std::wstring name;
		std::wstring version;

		bool matches(const device& other) const
		{
			return id == other.id && name == other.name && version == other.version;
		}
	};

	// Only physical USB parents count. A composite device can also have
	// multiple USB interfaces with an &MI_xx suffix.
	struct usb_inventory
	{
		unsigned touches = 0;
		unsigned other_apple_players = 0;
		bool complete = true;

		void observe(std::wstring_view id)
		{
			constexpr std::wstring_view prefix = L"USB\\VID_05AC&PID_";
			if (id.size() < prefix.size() + 5 || id[prefix.size() + 4] != L'\\')
				return;
			auto upper = [](wchar_t c) { return c >= L'a' && c <= L'z' ? c - 32 : c; };
			for (size_t i = 0; i < prefix.size(); ++i)
				if (upper(id[i]) != prefix[i])
					return;
			const auto pid = id.substr(prefix.size(), 4);
			if (pid.substr(0, 3) == L"129" && upper(pid[3]) == L'E')
				++touches;
			else if (pid.substr(0, 2) == L"12" || pid.substr(0, 2) == L"13")
				++other_apple_players;
		}

		bool unambiguous() const { return complete && touches == 1 && other_apple_players == 0; }
	};

	// Native registration and USB enumeration are independent. In particular,
	// a touch may be present even when the optional 32-bit driver is disabled.
	enum class route { native, itunes, ambiguous, missing, scan_failed };

	inline route select_route(usb_inventory usb, size_t registered, bool has_touch, bool read_only)
	{
		if ((registered > 1 && has_touch) || (registered && !has_touch && usb.touches)
			|| ((usb.touches || has_touch) && (usb.touches > 1 || usb.other_apple_players)))
			return route::ambiguous;
		if (!usb.complete)
			return route::scan_failed;
		if (registered)
			return read_only ? route::itunes : route::native;
		return usb.unambiguous() ? route::itunes : route::missing;
	}

	inline bool supported_version(std::wstring_view version)
	{
		if (version.size() < 3 || version[0] < L'4' || version[0] > L'6' || version[1] != L'.')
			return false;
		bool digit = false;
		bool patch = false;
		for (auto ch : version.substr(2))
		{
			if (ch >= L'0' && ch <= L'9')
				digit = true;
			else if (ch == L'.' && digit && !patch)
			{
				patch = true;
				digit = false;
			}
			else
				return false;
		}
		return digit;
	}

	inline bool supported_file(std::wstring_view path)
	{
		const auto dot = path.rfind(L'.');
		if (dot == path.npos || path.size() - dot > 5)
			return false;
		std::wstring extension(path.substr(dot + 1));
		for (auto& ch : extension)
			if (ch >= L'A' && ch <= L'Z')
				ch += L'a' - L'A';
		return extension == L"mp3" || extension == L"m4a" || extension == L"aac"
			|| extension == L"wav" || extension == L"aif" || extension == L"aiff";
	}

	// Add one file at a time to preserve order. Never retry a write after an
	// ambiguous reply. Stop leaves already accepted items in the new playlist.
	template<class Playlist, class Progress, class SharedTracks>
	void add_tracks(Playlist& playlist, const std::vector<std::wstring>& files,
		Progress& progress, size_t& accepted, SharedTracks& shared)
	{
		for (const auto& file : files)
		{
			progress.check();
			auto entry = shared.find(file);
			if (entry != shared.end() && entry->second)
				playlist.add_existing(*entry->second);
			else
			{
				auto status = playlist.add(file);
				const auto deadline = progress.now() + std::chrono::minutes(2);
				while (status.busy())
				{
					progress.check();
					if (progress.now() >= deadline)
						throw std::runtime_error("iTunes is still processing the last file. Check its status before retrying.");
					progress.wait();
				}
				if (status.count() != 1)
					throw std::runtime_error("iTunes did not confirm one track for this file. Check its format and availability.");
				if (entry != shared.end())
					entry->second.emplace(status.first_track());
			}
			progress.update(++accepted, files.size());
		}
		if (playlist.count() != static_cast<long>(files.size()))
			throw std::runtime_error("The playlist length reported by iTunes differs from the selection. Check it in iTunes.");
	}
}
