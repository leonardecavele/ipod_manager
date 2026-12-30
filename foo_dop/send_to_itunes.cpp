#include "stdafx.h"

#include "actions_base.h"
#include "itunes_automation.h"
#include "resource.h"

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

	std::vector<std::wstring> prepare_files(metadb_handle_list_cref tracks, threaded_process_v2_t& process)
	{
		std::vector<std::wstring> files;
		std::set<std::wstring, path_less> seen;
		for (t_size i = 0; i < tracks.get_count(); ++i)
		{
			process.checkpoint();
			pfc::string8 native;
			if (tracks[i]->get_subsong_index() != 0 || !filesystem::g_get_native_path(tracks[i]->get_path(), native))
				throw std::runtime_error("Select complete files on disk. Convert streams or cue tracks in foobar2000 first.");
			std::wstring path(pfc::stringcvt::string_wide_from_utf8(native).get_ptr());
			if (!ipod::itunes::supported_file(path))
				throw std::runtime_error("Choose MP3, M4A, AAC, WAV or AIFF. Convert other formats such as FLAC in foobar2000 first.");
			ipod::itunes::require_file(path);
			if (seen.insert(path).second)
				files.push_back(std::move(path));
		}
		if (files.empty())
			throw std::runtime_error("Select at least one audio file.");
		return files;
	}

	struct progress_adapter
	{
		threaded_process_v2_t& process;
		void check() const { process.checkpoint(); }
		auto now() const { return std::chrono::steady_clock::now(); }
		void wait() const { Sleep(100); }
		void update(size_t done, size_t count) const { process.update_progress_subpart_helper(done, count); }
	};

	class send_to_itunes : public ipod_action_v2_t
	{
	public:
		DOP_IPOD_ACTION_ENTRY_PARAM(send_to_itunes);

	private:
		metadb_handle_list m_items;
		pfc::string8 m_report;

		explicit send_to_itunes(metadb_handle_list_cref items)
			: ipod_action_v2_t("Add to iTunes for iPod touch"), m_items(items) {}

		void on_run() override
		{
			using namespace ipod::itunes;
			size_t accepted = 0;
			bool started = false, device_requested = false;
			size_t total = 0;
			try
			{
				t_uint32 steps[] = {1};
				m_process.set_steps(steps, 1);
				m_process.update_text("Checking selected files");
				const auto files = prepare_files(m_items, m_process);
				total = files.size();
				m_process.update_text("Connecting to iTunes");
				coinitialise_scope apartment(COINIT_APARTMENTTHREADED);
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

				m_process.checkpoint();
				destination_prompt prompt{L"Create a new iTunes playlist with " + std::to_wstring(total)
					+ (total == 1 ? L" track.\n\n" : L" tracks.\n\n"), candidate.has_value()};
				if (candidate)
				{
					prompt.message += L"Use the iPod only if you manage its music manually. Otherwise, add the playlist to this PC and sync it in iTunes.\n\n"
						L"Device: " + candidate->name + L" (iOS " + candidate->version + L")";
				}
				else
				{
					prompt.message += L"No single compatible iPod was identified. Connect just your iPod touch by USB "
						L"and retry, or add the playlist to this PC and sync it later in iTunes.";
				}
				const auto choice = prompt.show(m_process.get_wnd());
				const bool direct = candidate && choice == IDC_ITUNES_DEVICE;
				if (!direct && choice != IDC_ITUNES_PC)
					return;

				SYSTEMTIME now;
				GetLocalTime(&now);
				wchar_t label[64];
				std::swprintf(label, 64, L"foobar2000 - %04u-%02u-%02u %02u.%02u.%02u",
					now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
				m_process.checkpoint();
				m_process.update_text(direct ? "Adding to the iPod via iTunes" : "Adding to iTunes on this PC");
				device_requested = direct;
				auto playlist = create_playlist(app, label, direct ? &*candidate : nullptr);
				started = true;
				progress_adapter progress{m_process};
				add_tracks(playlist, files, progress, accepted);
				m_report << "iTunes confirmed " << accepted << (accepted == 1 ? " track in " : " tracks in ")
					<< pfc::stringcvt::string_utf8_from_wide(label) << ".\r\n\r\n"
					<< (direct ? "Wait for iTunes to finish, then check Music on the iPod before ejecting."
						: "The playlist is on this PC. Select it in the iPod's Music settings in iTunes and review the sync. "
						  "Cancel any Erase and Sync prompt if you want to keep the current music.");
				return;
			}
			catch (const exception_aborted&)
			{
				m_report << "Stopped.";
			}
			catch (const std::exception& ex)
			{
				if (started && accepted < total)
					m_report << "File " << (accepted + 1) << " of " << total << ". ";
				m_report << ex.what();
			}
			if (device_requested && !started)
				m_report << "\r\n\r\nCheck that music is managed manually or select the PC playlist instead.";
			if (started)
				m_report << "\r\n\r\n" << accepted << (accepted == 1 ? " track confirmed. " : " tracks confirmed. ")
					<< "Check iTunes before retrying. "
					"An in-progress copy may still finish. For an automatically synced iPod, choose the PC playlist.";
		}

		void on_exit() override
		{
			if (!m_report.is_empty())
				popup_message::g_show(m_report, "iPod touch - iTunes");
		}
	};
}

void g_add_to_itunes(metadb_handle_list_cref items)
{
	send_to_itunes::g_run(core_api::get_main_window(), items);
}
