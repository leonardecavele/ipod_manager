#include "stdafx.h"

#include "ipod_manager.h"
#include "ipod_scanner.h"

namespace ipod
{
	namespace tasks
	{
		void drive_scanner_t::run()
		{
			g_drive_manager.m_event_initialised.wait_for(5);
			g_drive_manager.get_drives(m_ipods);
			if (!m_ipods.get_count())
				throw pfc::exception("No iPod found");
			// Legacy commands implicitly use m_ipods[0]. Never guess which
			// device to read or change when a touch 4G is one of several.
			if (m_ipods.get_count() > 1)
			{
				for (t_size i = 0; i < m_ipods.get_count(); ++i)
				{
					const auto& handle = m_ipods[i]->mobile_device;
					if (handle.is_valid() && handle->m_touch_4g)
						throw pfc::exception("Multiple devices detected. Connect only the iPod you want to use.");
				}
			}
		}
	}
}
