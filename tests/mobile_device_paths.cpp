#include "../foo_dop/mobile_device_paths.h"

#include <cassert>
#include <set>

int main()
{
	using ipod::mobile::resolve_libraries;
	const std::wstring mobile = L"C:\\Apple\\Mobile Device Support\\";
	const std::wstring app = L"C:\\Apple\\Apple Application Support\\";
	const auto shared = mobile + L"iTunesMobileDevice.dll";
	const auto current = mobile + L"MobileDevice.dll";
	std::set<std::wstring> files{shared, app + L"CoreFoundation.dll"};
	const auto exists = [&](const std::wstring& path) {
		assert(ipod::mobile::absolute_path(path));
		return files.count(path) != 0;
	};

	auto split = resolve_libraries(shared, L"", app, exists);
	assert(split && split->mobile_device == shared && split->support_dir == app);
	assert(resolve_libraries(L"", mobile, app, exists));
	assert(!resolve_libraries(shared, L"", L"", exists));

	files = {current, mobile + L"CoreFoundation.dll", app + L"CoreFoundation.dll"};
	auto merged = resolve_libraries(L"", mobile.substr(0, mobile.size() - 1), L"", exists);
	assert(merged && merged->mobile_device == current && merged->support_dir == mobile);
	auto stale = resolve_libraries(shared, mobile, app, exists);
	assert(stale && stale->mobile_device == current && stale->support_dir == mobile);
	assert(resolve_libraries(current, L"", L"", exists));
	assert(!resolve_libraries(L"", L"", L"", exists));
	assert(!resolve_libraries(L"MobileDevice.dll", L".", L"C:relative", exists));
}
