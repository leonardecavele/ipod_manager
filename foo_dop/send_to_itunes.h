#pragma once

class threaded_process_v2_t;

namespace ipod::itunes
{
	enum class transfer_mode { selection, media_library, this_pc };

	struct selected_playlist
	{
		pfc::string8 name;
		metadb_handle_list items;
	};

	// Run on the caller's worker while it owns the existing sync lock.
	void transfer(threaded_process_v2_t& process, metadb_handle_list_cref tracks,
		const pfc::list_base_const_t<selected_playlist>& playlists,
		transfer_mode mode = transfer_mode::selection);
	void show_usb_properties();
}

void g_add_to_itunes(metadb_handle_list_cref items);
