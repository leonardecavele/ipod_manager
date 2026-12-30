#include "stdafx.h"

#include "ipod_manager.h"
#include "ipod_scanner.h"
#include "itunes_automation.h"

extern volatile bool g_mobile_devices_enabled;

namespace ipod::tasks
{
	void drive_scanner_t::run()
	{
		scan(purpose::native, nullptr);
	}

	void drive_scanner_t::run(threaded_process_v2_t& status, abort_callback& abort)
	{
		status.checkpoint();
		status.update_text("Scanning for iPod");
		scan(purpose::native, &abort);
	}

	bool drive_scanner_t::use_itunes_for_transfer(threaded_process_v2_t& status)
	{
		status.checkpoint();
		status.update_text("Checking connected iPods");
		return scan(purpose::transfer, &status.get_abort());
	}

	bool drive_scanner_t::use_usb_properties(threaded_process_v2_t& status)
	{
		status.checkpoint();
		return scan(purpose::properties, &status.get_abort());
	}

	bool drive_scanner_t::scan(purpose command, abort_callback* abort)
	{
		const auto ready = abort ? abort->waitForEvent(g_drive_manager.m_event_initialised.get(), 5)
			: g_drive_manager.wait_for_initialisation(5);
		if (!ready)
			throw pfc::exception("iPod detection is still starting. Try again in a few seconds.");

		auto usb = itunes::inspect_usb();
		g_drive_manager.get_drives(m_ipods);
		// Subscribing to mobile notifications does not finish pairing. Only
		// wait on workers, and never require native access for a USB transfer.
		if (abort && g_mobile_devices_enabled && (g_drive_manager.get_pending_mobile_device_connection()
			|| (usb.unambiguous() && !m_ipods.get_count() && command == purpose::native)))
		{
			for (unsigned i = 0; i < 50; ++i)
			{
				if (!g_drive_manager.get_pending_mobile_device_connection() && (m_ipods.get_count() || i >= 10))
					break;
				abort->sleep(0.1);
				g_drive_manager.get_drives(m_ipods);
			}
			usb = itunes::inspect_usb();
			g_drive_manager.get_drives(m_ipods);
		}
		if (abort)
			abort->check();
		bool has_touch = false;
		for (t_size i = 0; i < m_ipods.get_count(); ++i)
		{
			const auto& handle = m_ipods[i]->mobile_device;
			if (handle.is_valid() && handle->m_touch_4g)
				has_touch = true;
		}

		const auto count = m_ipods.get_count();
		const auto route = itunes::select_route(usb, count, has_touch, count == 1 && m_ipods[0]->is_touch_4g_read_only());
		switch (route)
		{
		case itunes::route::native:
			return false;
		case itunes::route::ambiguous:
			throw pfc::exception("Multiple devices detected. Connect only the iPod you want to use.");
		case itunes::route::scan_failed:
			throw pfc::exception("Windows could not enumerate USB devices. Reconnect the iPod and retry.");
		case itunes::route::missing:
			throw pfc::exception("No iPod detected. Connect the unlocked iPod by USB and wait for it to appear in iTunes.");
		case itunes::route::itunes:
			if (command == purpose::transfer)
				return true;
			if (count)
				return false;
			if (command == purpose::properties)
				return true;
			if (!g_mobile_devices_enabled)
				throw pfc::exception("iPod touch 4G detected by USB. For file access, enable mobile device support in Preferences > Tools > iPod Manager > Mobile Devices and restart foobar2000. Synchronise works through desktop iTunes without this option.");
			throw pfc::exception("iPod touch 4G detected by USB. Native file access is unavailable. Unlock the iPod and check the 32-bit Apple mobile drivers. Use Synchronise to transfer via iTunes.");
		}
		throw pfc::exception_bug_check();
	}
}
