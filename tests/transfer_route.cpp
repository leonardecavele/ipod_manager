#include "../foo_dop/itunes_transfer.h"
#include "../foo_dop/touch_4g.h"

#include <iostream>

int main()
{
	using namespace ipod::itunes;
	using ipod::touch_4g::classify;
	using ipod::touch_4g::usb_identity;

	int failures = 0;
	auto check = [&](const char* scenario, usb_inventory usb, size_t registered,
		bool has_touch, bool read_only, route expected) {
		if (select_route(usb, registered, has_touch, read_only) != expected)
		{
			std::cerr << "Unexpected transfer route: " << scenario << '\n';
			++failures;
		}
	};

	// No native device registration when mobile support is off. A USB parent
	// still enables the iTunes destination picker, not an automatic transfer.
	usb_inventory touch;
	touch.observe(L"USB\\VID_05AC&PID_129E\\touch");
	touch.observe(L"USB\\VID_05AC&PID_129E&MI_00\\interface");
	check("mobile driver disabled", touch, 0, false, false, route::itunes);
	check("disconnected", {}, 0, false, false, route::missing);
	const usb_inventory other{0, 1};
	check("only an unregistered Apple device", other, 0, false, false, route::missing);

	const auto ios6 = classify("iPod4,1", "6.1.6", usb_identity::touch_4g);
	const auto ios4 = classify("iPod4,1", "4.3.5", usb_identity::touch_4g);
	check("registered iOS 6", touch, 1, ios6.detected, ios6.read_only, route::itunes);
	check("registered iOS 4", touch, 1, ios4.detected, ios4.read_only, route::native);
	check("registered classic", other, 1, false, false, route::native);
	check("registered without USB match", {}, 1, false, false, route::native);

	check("classic registered, touch visible", touch, 1, false, false, route::ambiguous);
	check("two registered including touch", touch, 2, true, false, route::ambiguous);
	check("two USB touches", {2, 0}, 0, false, false, route::ambiguous);
	check("USB touch and phone", {1, 1}, 0, false, false, route::ambiguous);
	check("registered touch and other USB device", other, 1, true, true, route::ambiguous);

	touch.complete = false;
	check("partial USB scan", touch, 0, false, false, route::scan_failed);
	check("partial scan with native touch", touch, 1, true, false, route::scan_failed);
	check("failed scan with classic", {0, 0, false}, 1, false, false, route::scan_failed);
	return failures ? 1 : 0;
}
