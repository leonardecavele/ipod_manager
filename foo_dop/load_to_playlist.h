#ifndef _LOAD_TO_DOP_H_
#define _LOAD_TO_DOP_H_

#include "actions_base.h"

class ipod_load_library_v2_t : public ipod_action_v2_t
{
public:
	DOP_IPOD_ACTION_ENTRY(ipod_load_library_v2_t);

	static void run_for_device(HWND wnd, ipod_device_ptr_cref_t device)
	{
		auto action = instantiate();
		action->m_expected_device = device;
		action->run(wnd);
	}

protected:
	virtual void on_run();
	virtual void on_exit();
	ipod_load_library_v2_t()
		: ipod_action_v2_t("Load iPod Library")
	{};
	bool m_failed = true;
	bool m_touch_scan = false;
	ipod_device_ptr_t m_expected_device;
	metadb_handle_list m_handles;
};

#endif //_LOAD_TO_DOP_H_
