#pragma once

#include <vector>

class threaded_process_v2_t;

namespace ipod::itunes
{
	struct device;

	struct preview_item
	{
		metadb_handle_ptr track;
		bool skipped;
	};

	// Called on the transfer worker. The prompt takes ownership of the selection.
	bool confirm_startup(threaded_process_v2_t& process);
	bool confirm_transfer(threaded_process_v2_t& process, std::vector<preview_item> items,
		size_t playlist_count, const device* destination);
}
