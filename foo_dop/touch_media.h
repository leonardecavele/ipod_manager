#pragma once

#include <string_view>

namespace ipod::touch_4g
{
	// AFC returns full URLs. Never follow a nested path or another device's URL.
	constexpr std::string_view child_name(std::string_view parent, std::string_view url)
	{
		if (url.size() <= parent.size() || url.substr(0, parent.size()) != parent || url[parent.size()] != '/')
			return {};
		const auto name = url.substr(parent.size() + 1);
		if (name.empty() || name.front() == '.' || name.find_first_of("/\\:") != std::string_view::npos)
			return {};
		return name;
	}

	constexpr bool is_music_folder(std::string_view parent, std::string_view url)
	{
		const auto name = child_name(parent, url);
		return name.size() == 3 && (name[0] == 'F' || name[0] == 'f')
			&& name[1] >= '0' && name[1] <= '9' && name[2] >= '0' && name[2] <= '9';
	}

	constexpr bool is_audio_track(std::string_view parent, std::string_view url)
	{
		const auto name = child_name(parent, url);
		const auto dot = name.rfind('.');
		if (dot == std::string_view::npos)
			return false;

		// Exclude videos, protected files, playlists and sidecars.
		const auto extension = name.substr(dot + 1);
		char lowercase[4]{};
		if (extension.size() > sizeof(lowercase))
			return false;
		for (std::size_t i = 0; i < extension.size(); ++i)
		{
			const auto c = extension[i];
			lowercase[i] = c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
		}
		const std::string_view ext(lowercase, extension.size());
		return ext == "mp3" || ext == "m4a" || ext == "m4b" || ext == "aac"
			|| ext == "wav" || ext == "aif" || ext == "aiff" || ext == "aifc";
	}
}
