#pragma once

#include <string_view>

namespace ipod::touch_4g
{
	enum class usb_identity { unavailable, touch_4g, other };

	struct access
	{
		bool detected;
		bool read_only;
	};

	// Only the released iOS 4 versions for iPod4,1 can use the legacy writer.
	// Match complete values rather than trusting a "4." prefix.
	constexpr bool supports_legacy_writer(std::string_view version)
	{
		return version == "4.1" || version == "4.2.1" || version == "4.3"
			|| version == "4.3.1" || version == "4.3.2" || version == "4.3.3"
			|| version == "4.3.4" || version == "4.3.5";
	}

	constexpr bool is_product(std::string_view product)
	{
		// ProductType is an ASCII identifier. Match the component's case-insensitive lookup.
		constexpr std::string_view id = "ipod4,1";
		if (product.size() != id.size())
			return false;
		for (std::size_t i = 0; i < id.size(); ++i)
		{
			const char c = product[i];
			if ((c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c) != id[i])
				return false;
		}
		return true;
	}

	constexpr access classify(std::string_view product, std::string_view version, usb_identity usb)
	{
		const bool by_product = is_product(product);
		if (!by_product && usb != usb_identity::touch_4g)
			return {false, false};

		// A missing USB instance is normal over Wi-Fi. A contradictory ID is not.
		const bool conflict = usb == usb_identity::other || (!product.empty() && !by_product);
		return {true, conflict || !supports_legacy_writer(version)};
	}
}
