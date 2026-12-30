#pragma once

#include <optional>
#include <string>

namespace ipod::mobile
{
	struct library_paths
	{
		std::wstring mobile_device;
		std::wstring support_dir;
	};

	// Only use absolute paths provided by Apple's machine-wide installer.
	// An absent registry value must never become a DLL search in the current folder.
	inline bool absolute_path(const std::wstring& path)
	{
		return path.size() >= 3 && path[1] == L':' && path[2] == L'\\'
			&& ((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z'));
	}

	template<typename FileExists>
	std::optional<library_paths> resolve_libraries(const std::wstring& shared_dll,
		std::wstring mobile_dir, std::wstring app_dir, FileExists file_exists)
	{
		if (absolute_path(mobile_dir) && mobile_dir.back() != L'\\')
			mobile_dir += L'\\';
		if (absolute_path(app_dir) && app_dir.back() != L'\\')
			app_dir += L'\\';

		for (const auto& dll : {shared_dll, mobile_dir + L"MobileDevice.dll", mobile_dir + L"iTunesMobileDevice.dll"})
		{
			if (!absolute_path(dll) || !file_exists(dll))
				continue;

			// Recent Apple Mobile Device Support installers bundle CoreFoundation
			// alongside MobileDevice.dll and no longer register Application Support.
			const auto sibling = dll.substr(0, dll.find_last_of(L'\\') + 1);
			for (const auto& dir : {sibling, app_dir})
				if (absolute_path(dir) && file_exists(dir + L"CoreFoundation.dll"))
					return library_paths{dll, dir};
		}
		return std::nullopt;
	}
}
