#include "stdafx.h"

#include "load_to_playlist.h"
#include "touch_media.h"

#include <algorithm>

namespace
{
	void scan_touch_music(ipod_device_ptr_cref_t device, threaded_process_v2_t& status, metadb_handle_list& handles)
	{
		// The legacy database reader also updates a cache on the device. Read
		// only the audio files exposed by AFC and let foobar2000 read their tags.
		status.update_text("Scanning iPod touch music (read-only)");
		auto& abort = status.get_abort();
		pfc::string8 music;
		device->get_database_path(music);
		music << "/Music";
		pfc::list_t<pfc::string_simple> folders;
		foobar2000_io::listDirectories(music, folders, abort);
		static_api_ptr_t<metadb> db;
		for (t_size i = 0; i < folders.get_count(); ++i)
		{
			status.checkpoint();
			const char* folder = folders[i].get_ptr();
			if (!ipod::touch_4g::is_music_folder(music.get_ptr(), folder))
				continue;

			pfc::list_t<pfc::string_simple> files;
			foobar2000_io::listFiles(folder, files, abort);
			for (t_size j = 0; j < files.get_count(); ++j)
			{
				abort.check();
				const char* file_path = files[j].get_ptr();
				if (!ipod::touch_4g::is_audio_track(folder, file_path))
					continue;
				metadb_handle_ptr item;
				db->handle_create(item, make_playable_location(file_path, 0));
				if (!item.is_valid())
					throw pfc::exception("Could not load an iPod touch track.");
				handles.add_item(item);
			}
			status.update_progress_subpart_helper(i + 1, folders.get_count());
		}
		status.checkpoint();
		const auto count = handles.get_count();
		if (!count)
			throw pfc::exception("No supported audio files found on the iPod touch. Playlist unchanged.");

		status.advance_progresstep();
		status.update_text("Reading iPod touch tags");
		static_api_ptr_t<main_thread_callback_manager> main_thread;
		// The callback borrows its input until completion. Check cancellation
		// between small batches and never abandon an in-flight batch.
		for (t_size start = 0; start < count; )
		{
			status.checkpoint();
			const auto size = (std::min)(count - start, t_size{64});
			pfc::list_partial_ref_t<metadb_handle_ptr> batch(handles, start, size);
			service_ptr_t<t_main_thread_scan_file_info> loader = new service_impl_t<t_main_thread_scan_file_info>
				(batch, metadb_io::load_info_force, status.get_wnd());
			main_thread->add_callback(loader);
			if (!loader->m_signal.wait_for(-1))
				throw pfc::exception("Timed out reading iPod touch tags. Playlist unchanged.");
			if (loader->m_ret == metadb_io::load_info_aborted)
				throw exception_aborted();
			if (loader->m_ret != metadb_io::load_info_success)
				throw pfc::exception("Could not read all iPod touch tracks. Playlist unchanged.");
			start += size;
			status.update_progress_subpart_helper(start, count);
		}
		status.checkpoint();
	}
}

void ipod_load_library_v2_t::on_exit()
{
	if (!m_process.get_abort().is_aborting() && !m_failed)
	{
		static_api_ptr_t<playlist_manager> playlist_api;
		const auto index = playlist_api->find_or_create_playlist(settings::devices_panel_autosend_playlist, pfc_infinite);
		if (m_touch_scan)
		{
			if (index == pfc_infinite || playlist_api->playlist_lock_is_present(index))
			{
				fbh::show_info_box_threadsafe(NULL, "iPod manager", "The destination playlist is unavailable or locked.");
				return;
			}
			// Append before removing the previous items so a failed insert
			// cannot empty the user's playlist.
			const auto old_count = playlist_api->playlist_get_item_count(index);
			playlist_api->playlist_undo_backup(index);
			if (!playlist_api->playlist_add_items(index, m_handles, bit_array_val(false)))
			{
				fbh::show_info_box_threadsafe(NULL, "iPod manager", "Could not add iPod touch tracks to the playlist.");
				return;
			}
			if (old_count && !playlist_api->playlist_remove_items(index, pfc::bit_array_range(0, old_count)))
			{
				playlist_api->playlist_undo_restore(index);
				fbh::show_info_box_threadsafe(NULL, "iPod manager", "Could not replace the destination playlist.");
				return;
			}
		}
		else
		{
			playlist_api->playlist_clear(index);
			playlist_api->playlist_add_items(index, m_handles, bit_array_val(false));
		}
		playlist_api->set_active_playlist(index);
	}
}

void ipod_load_library_v2_t::on_run()
{
	TRACK_CALL_TEXT("ipod_load_library_v2_t");
	try {
		t_uint32 steps[] = {1, 10, 30};
		m_process.set_steps(steps, tabsize(steps));
		m_drive_scanner.run(m_process, m_process.get_abort());
		m_process.advance_progresstep();
		auto& device = m_drive_scanner.m_ipods[0];
		if (m_expected_device.is_valid() && device != m_expected_device)
			throw pfc::exception("The selected iPod was disconnected. Playlist unchanged.");
		m_touch_scan = device->is_touch_4g_read_only();
		if (m_touch_scan)
			scan_touch_music(device, m_process, m_handles);
		else
		{
			m_library.run(device, m_process, m_process.get_abort());
			m_process.advance_progresstep();
			m_library.refresh_cache(m_process.get_wnd(), device, false, m_process, m_process.get_abort());
			m_library.update_smart_playlists();
			m_handles = m_library.m_handles;
		}
		if (m_mappings.sort_ipod_library_playlist)
		{
			service_ptr_t<titleformat_object> to;
			static_api_ptr_t<titleformat_compiler>()->compile_safe(to, m_mappings.ipod_library_sort_script);
			fbh::sort_metadb_handle_list_by_format(m_handles, to, NULL);
		}
		m_process.advance_progresstep();
		m_failed = false;
	}
	catch (const exception_aborted &) {}
	catch (const pfc::exception & e)
	{
		fbh::show_info_box_threadsafe(NULL, "Error", e.what());
	}
}
