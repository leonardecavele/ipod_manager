#include "../foo_dop/touch_4g.h"

#include <iostream>

using ipod::touch_4g::classify;
using usb = ipod::touch_4g::usb_identity;

int main()
{
	int failures = 0;
	auto check = [&](std::string_view product, std::string_view version, usb identity, bool detected, bool read_only) {
		const auto result = classify(product, version, identity);
		if (result.detected != detected || result.read_only != read_only)
		{
			std::cerr << "Unexpected policy for " << product << " / " << version
				<< " / USB " << static_cast<int>(identity) << '\n';
			++failures;
		}
	};

	for (const auto version : {"4.1", "4.2.1", "4.3", "4.3.1", "4.3.2", "4.3.3", "4.3.4", "4.3.5"})
	{
		check("iPod4,1", version, usb::touch_4g, true, false);
		check("iPod4,1", version, usb::unavailable, true, false);
		check("", version, usb::touch_4g, true, false);
	}

	for (const auto version : {"", "4", "4.", "4.0", "4.3.", "4.3.6", "04.3", "4.3.5beta", "4.3.5 ",
		"4.3.5.0", "4.30", "3.1.3", "5.0", "5.1.1", "6.0", "6.1.6", "10.0"})
	{
		check("iPod4,1", version, usb::touch_4g, true, true);
		check("iPod4,1", version, usb::unavailable, true, true);
		check("", version, usb::touch_4g, true, true);
	}

	// Either ID is sufficient to restrict writes when the two disagree.
	check("iPod4,1", "4.3.5", usb::other, true, true);
	check("iPhone4,1", "4.3.5", usb::touch_4g, true, true);
	check("iPod4,10", "4.3.5", usb::touch_4g, true, true);
	check("IPOD4,1", "6.1.6", usb::unavailable, true, true);

	// Other devices keep their existing behaviour.
	check("iPhone4,1", "6.1.6", usb::other, false, false);
	check("iPod3,1", "5.1.1", usb::unavailable, false, false);
	check("iPod4,10", "6.1.6", usb::unavailable, false, false);
	check("", "", usb::unavailable, false, false);
	return failures ? 1 : 0;
}
