#include "stdafx.h"

#include "actions_base.h"
#include "itunes_automation.h"
#include "resource.h"
#include "send_to_itunes.h"

#include <map>

#include <set>

namespace
{
	struct destination_prompt
	{
		std::wstring message;
		bool has_device;

		static INT_PTR CALLBACK procedure(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
		{
			if (msg == WM_INITDIALOG)
			{
				const auto& prompt = *reinterpret_cast<const destination_prompt*>(lp);
				SetDlgItemTextW(wnd, IDC_ITUNES_SUMMARY, prompt.message.c_str());
				EnableWindow(GetDlgItem(wnd, IDC_ITUNES_DEVICE), prompt.has_device);
				return TRUE;
			}
			const auto button = LOWORD(wp);
			if (msg == WM_COMMAND && (button == IDCANCEL || button == IDC_ITUNES_DEVICE || button == IDC_ITUNES_PC))
			{
				EndDialog(wnd, button);
				return TRUE;
			}
			return FALSE;
		}

		INT_PTR show(HWND owner) const
		{
			const auto result = DialogBoxParamW(mmh::get_current_instance(), MAKEINTRESOURCEW(IDD_ITUNES_DESTINATION),
				owner, procedure, reinterpret_cast<LPARAM>(this));
			if (result == -1)
				throw std::runtime_error("Could not display the iTunes destination dialog.");
			return result;
		}
	};

	struct path_less
	{
		bool operator()(const std::wstring& left, const std::wstring& right) const
		{
			return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
		}
	};

	struct batch
	{
		std::wstring name;
		std::vector<std::wstring> files;
	};

	struct transfer_plan
	{
		std::vector<batch> lists;
		std::set<std::wstring, path_less> paths;
		// Retain COM references only for tracks shared by several lists, and
		// only for the lifetime of this transfer to one confirmed source.
		std::map<std::wstring, std::optional<ipod::itunes::value>, path_less> shared;
		size_t entries = 0;
		size_t skipped = 0;

		void include(std::wstring name, metadb_handle_list_cref tracks, threaded_process_v2_t& process)
		{
			std::set<std::wstring, path_less> seen;
			batch list{std::move(name), {}};
			for (t_size i = 0; i < tracks.get_count(); ++i)
			{
				process.checkpoint();
				pfc::string8 native;
				if (tracks[i]->get_subsong_index() != 0 || !filesystem::g_get_native_path(tracks[i]->get_path(), native))
				{
					++skipped;
					continue;
				}
				std::wstring path(pfc::stringcvt::string_wide_from_utf8(native).get_ptr());
				if (!ipod::itunes::supported_file(path))
				{
					++skipped;
					continue;
				}
				if (!seen.insert(path).second)
					continue;
				if (paths.insert(path).second)
					ipod::itunes::require_file(path);
				else
					shared.try_emplace(path);
				list.files.push_back(std::move(path));
			}
			if (!list.files.empty())
			{
				entries += list.files.size();
				lists.push_back(std::move(list));
			}
		}
	};

	struct progress_adapter
	{
		threaded_process_v2_t& process;
		size_t total;
		void check() const { process.checkpoint(); }
		auto now() const { return std::chrono::steady_clock::now(); }
		void wait() const { process.get_abort().sleep(0.1); }
		void update(size_t done, size_t) const { process.update_progress_subpart_helper(done, total); }
	};

	std::wstring default_label()
	{
		SYSTEMTIME now;
		GetLocalTime(&now);
		wchar_t label[64];
		std::swprintf(label, 64, L"foobar2000 - %04u-%02u-%02u %02u.%02u.%02u",
			now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
		return label;
	}

	class send_to_itunes : public ipod_action_v2_t
	{
	public:
		DOP_IPOD_ACTION_ENTRY_PARAM(send_to_itunes);

	private:
		metadb_handle_list m_items;
		explicit send_to_itunes(metadb_handle_list_cref items)
			: ipod_action_v2_t("Add to iTunes for iPod touch"), m_items(items) {}

		void on_run() override
		{
			ipod::itunes::transfer(m_process, m_items, pfc::list_t<ipod::itunes::selected_playlist>(), false);
		}
	};
}

void g_add_to_itunes(metadb_handle_list_cref items)
{
	send_to_itunes::g_run(core_api::get_main_window(), items);
}

namespace ipod::itunes
{
	void show_usb_properties()
	{
		pfc::string8 msg;
		msg << "iPod touch 4G (A1367) detected by USB.\r\n";
		try
		{
			coinitialise_scope apartment(COINIT_APARTMENTTHREADED);
			auto app = value::connect();
			if (auto target = find_touch(app))
			{
				msg << "Name: " << pfc::stringcvt::string_utf8_from_wide(target->details.name.c_str())
					<< "\r\niOS: " << pfc::stringcvt::string_utf8_from_wide(target->details.version.c_str())
					<< "\r\nUse Synchronise to add playlists through iTunes.";
			}
			else
				msg << "Wait for the iPod to appear in iTunes and disconnect other Apple players.";
		}
		catch (const std::exception& ex)
		{
			msg << ex.what();
		}
		msg << "\r\n\r\nNative file access is unavailable. It is not required for iTunes transfers.";
		fbh::show_info_box_threadsafe("iPod Device Information", msg);
	}

	void transfer(threaded_process_v2_t& process, metadb_handle_list_cref tracks,
		const pfc::list_base_const_t<selected_playlist>& playlists, bool media_library)
	{
		pfc::string8 report;
		size_t accepted = 0, created = 0;
		bool direct = false;
		try
		{
			t_uint32 steps[] = {1};
			process.set_steps(steps, 1);
			process.update_text("Checking selected files");
			coinitialise_scope apartment(COINIT_APARTMENTTHREADED);
			transfer_plan plan;
			if (tracks.get_count())
				plan.include(media_library ? L"foobar2000 - Media Library" : default_label(), tracks, process);
			for (t_size i = 0; i < playlists.get_count(); ++i)
			{
				const auto& list = playlists[i];
				std::wstring name(pfc::stringcvt::string_wide_from_utf8(list.name).get_ptr());
				plan.include(name.empty() ? default_label() : std::move(name), list.items, process);
			}
			if (!plan.entries)
				throw std::runtime_error(plan.skipped
					? "Choose local MP3, M4A, AAC, WAV or AIFF files. Convert FLAC or cue tracks in foobar2000 first."
					: "Select a non-empty playlist, the media library or at least one audio file.");

			process.update_text("Connecting to iTunes");
			auto app = value::connect();
			std::optional<device> candidate;
			try
			{
				if (auto target = find_touch(app))
					candidate = target->details;
			}
			catch (const std::runtime_error& ex)
			{
				console::formatter() << "iPod manager: Device lookup failed. " << ex.what();
			}

			process.checkpoint();
			destination_prompt prompt{L"New playlists: " + std::to_wstring(plan.lists.size())
				+ L"    Files: " + std::to_wstring(plan.paths.size()), candidate.has_value()};
			if (plan.skipped)
				prompt.message += L"    Unsupported entries skipped: " + std::to_wstring(plan.skipped);
			prompt.message += L"\nAdds only. Nothing will be removed or ejected. Repeating a transfer may create duplicates.\n\n";
			if (candidate)
			{
				prompt.message += L"Device: " + candidate->name + L" (iOS " + candidate->version + L")\n"
					L"Choose the iPod only for manual music management. Otherwise, add to this PC and review sync in iTunes.";
			}
			else
			{
				prompt.message += inspect_usb().unambiguous()
					? L"Windows sees the iPod touch, but iTunes did not expose a compatible device. "
					: L"Connect only the iPod touch by USB. ";
				prompt.message += L"Wait for it to appear in iTunes and retry, or add to this PC for later sync.";
			}
			const auto choice = prompt.show(process.get_wnd());
			direct = candidate && choice == IDC_ITUNES_DEVICE;
			if (!direct && choice != IDC_ITUNES_PC)
				return;

			progress_adapter progress{process, plan.entries};
			for (const auto& list : plan.lists)
			{
				process.checkpoint();
				process.update_text(direct ? "Adding to the iPod via iTunes" : "Adding to iTunes on this PC");
				auto playlist = create_playlist(app, list.name, direct ? &*candidate : nullptr);
				++created;
				add_tracks(playlist, list.files, progress, accepted, plan.shared);
			}
			report << "iTunes confirmed " << accepted << (accepted == 1 ? " entry in " : " entries in ")
				<< created << (created == 1 ? " new playlist." : " new playlists.") << "\r\n\r\n"
				<< (direct ? "Wait for iTunes to finish, then check Music on the iPod before ejecting."
					: "The playlists are on this PC. Select them in the iPod's Music settings in iTunes and review the sync. "
					  "Cancel any Erase and Sync prompt if you want to keep the current music.");
			fbh::show_info_box_threadsafe("iPod touch - iTunes", report);
			return;
		}
		catch (const exception_aborted&)
		{
			report << "Stopped.";
		}
		catch (const std::exception& ex)
		{
			report << ex.what();
		}
		if (direct && !created)
			report << "\r\n\r\nCheck that music is managed manually or select the PC destination instead.";
		if (created)
			report << "\r\n\r\nConfirmed entries: " << accepted << ". An in-progress copy may still finish.";
		if (direct || created)
			report << "\r\nCheck iTunes before retrying.";
		fbh::show_info_box_threadsafe("iPod touch - iTunes", report, OIC_WARNING);
	}
}
