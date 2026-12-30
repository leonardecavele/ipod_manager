#include "stdafx.h"

#include "actions_base.h"
#include "itunes_automation.h"
#include "itunes_preview.h"
#include "send_to_itunes.h"

#include <map>
#include <set>

namespace
{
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
		std::vector<ipod::itunes::preview_item> preview;
		std::set<std::wstring, path_less> paths;
		// Retain COM references only for tracks shared by several lists, and
		// only for the lifetime of this transfer to one confirmed source.
		std::map<std::wstring, std::optional<ipod::itunes::value>, path_less> shared;
		size_t entries = 0;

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
					preview.push_back({tracks[i], true});
					continue;
				}
				std::wstring path(pfc::stringcvt::string_wide_from_utf8(native).get_ptr());
				if (!ipod::itunes::supported_file(path))
				{
					preview.push_back({tracks[i], true});
					continue;
				}
				if (!seen.insert(path).second)
					continue;
				if (paths.insert(path).second)
				{
					ipod::itunes::require_file(path);
					preview.push_back({tracks[i], false});
				}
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
		void wait_for_device() const { process.get_abort().sleep(0.4); }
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
			: ipod_action_v2_t("Add to iTunes on this PC"), m_items(items) {}

		void on_run() override
		{
			ipod::itunes::transfer(m_process, m_items, pfc::list_t<ipod::itunes::selected_playlist>(),
				ipod::itunes::transfer_mode::this_pc);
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
			if (!value::is_running())
				msg << "Use Synchronise to add playlists. iTunes can start when needed.";
			else if (auto target = find_touch(value::connect()))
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
		const pfc::list_base_const_t<selected_playlist>& playlists, transfer_mode mode)
	{
		pfc::string8 report;
		size_t accepted = 0, created = 0;
		const bool direct = mode != transfer_mode::this_pc;
		bool attempted = false;
		try
		{
			t_uint32 steps[] = {1};
			process.set_steps(steps, 1);
			process.update_text("Checking selected files");
			coinitialise_scope apartment(COINIT_APARTMENTTHREADED);
			transfer_plan plan;
			if (tracks.get_count())
				plan.include(mode == transfer_mode::media_library ? L"foobar2000 - Media Library" : default_label(), tracks, process);
			for (t_size i = 0; i < playlists.get_count(); ++i)
			{
				const auto& list = playlists[i];
				std::wstring name(pfc::stringcvt::string_wide_from_utf8(list.name).get_ptr());
				plan.include(name.empty() ? default_label() : std::move(name), list.items, process);
			}
			if (!plan.entries)
				throw std::runtime_error(!plan.preview.empty()
					? "Choose local MP3, M4A, AAC, WAV or AIFF files. Convert FLAC or cue tracks in foobar2000 first."
					: "Select a non-empty playlist, the media library or at least one audio file.");

			progress_adapter progress{process, plan.entries};
			process.checkpoint();
			auto app = connect_for_transfer<value>([&](bool running) {
				if (!running && !confirm_startup(process))
					return false;
				process.checkpoint();
				if (direct || !running)
				{
					const auto usb = inspect_usb();
					const bool pc_only = !direct && usb.complete && !usb.touches && !usb.other_apple_players;
					if (!pc_only && !usb.unambiguous())
						throw std::runtime_error("Check the USB connection and disconnect other Apple players before continuing.");
				}
				process.update_text(running ? "Connecting to iTunes" : "Starting iTunes");
				return true;
			}, [](const char* reason) {
				console::formatter() << "iPod manager: Could not minimise iTunes. " << reason;
			});
			if (!app)
				return;

			std::optional<device> candidate;
			if (direct)
			{
				process.update_text("Waiting for iPod touch");
				candidate = wait_for_device(progress, inspect_usb, [&]() -> std::optional<device> {
					if (auto target = inspect_itunes_sources(*app))
						return std::move(target->details);
					return {};
				});
			}

			process.update_text("Review the selected tracks");
			const auto* target = direct ? &candidate.value() : nullptr;
			if (!confirm_transfer(process, std::move(plan.preview), plan.lists.size(), target))
				return;

			for (const auto& list : plan.lists)
			{
				process.checkpoint();
				process.update_text(direct ? "Adding to the iPod via iTunes" : "Adding to iTunes on this PC");
				attempted = true;
				auto playlist = create_playlist(*app, list.name, target);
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
			if (!attempted)
				return;
			report << "Stopped.";
		}
		catch (const std::exception& ex)
		{
			report << ex.what();
		}
		if (created)
			report << "\r\n\r\nConfirmed entries: " << accepted << ". An in-progress copy may still finish.";
		if (attempted)
			report << "\r\nCheck iTunes before retrying.";
		fbh::show_info_box_threadsafe("iPod touch - iTunes", report, OIC_WARNING);
	}
}
