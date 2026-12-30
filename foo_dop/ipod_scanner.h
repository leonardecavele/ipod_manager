#pragma once

namespace ipod
{
	namespace tasks
	{
		class drive_scanner_t
		{
		public:
			void run(threaded_process_v2_t& status, abort_callback& abort);
			void run();
			// A true result must be handled before accessing any native drive.
			bool use_itunes_for_transfer(threaded_process_v2_t& status);
			bool use_usb_properties(threaded_process_v2_t& status);
			pfc::list_t<ipod_device_ptr_t> m_ipods;
			pfc::string8 m_failure_message;
		private:
			enum class purpose { native, transfer, properties };
			bool scan(purpose command, abort_callback* abort);
		};
	};
};
