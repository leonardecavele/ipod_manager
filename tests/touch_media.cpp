#include "../foo_dop/touch_media.h"

#include <string>

using ipod::touch_4g::is_audio_track;
using ipod::touch_4g::is_music_folder;

int main()
{
	const std::string root = "applemobiledevice://test-device:/iTunes_Control/Music";
	const auto folder = root + "/F00";
	for (const auto* name : {"F00", "F09", "F10", "F99", "f23"})
		if (!is_music_folder(root, root + "/" + name))
			return 1;
	for (const auto* name : {"", ".", "..", "F1", "F123", "F0a", "F.F", "G01", "F00/F01", "../F00", "F01/"})
		if (is_music_folder(root, root + "/" + name))
			return 2;
	if (is_music_folder(root, "applemobiledevice://other:/iTunes_Control/Music/F00")
		|| is_music_folder(root, root + "Backup/F00") || is_music_folder(root, root))
		return 3;

	for (const auto* name : {"ABCD.mp3", "1234.M4A", "A.B.m4B", "a.AAC", "A b.Wav", "A.AIF", "A.aiff", "a.AiFc"})
		if (!is_audio_track(folder, folder + "/" + name))
			return 4;
	for (const auto* name : {"", ".mp3", "._ABCD.mp3", "ABCD", "ABCD.", "ABC.mp3.bak", "A.m4p", "A.M4V", "A.mov",
		"A.plist", "A.m3u", "A.jpg", "A.mp3/other.m4a", "../A.mp3", "..\\A.mp3", "A:foo.mp3", "A.mp3?arg"})
		if (is_audio_track(folder, folder + "/" + name))
			return 5;
	if (is_audio_track(folder, root + "/F01/ABCD.mp3") || is_audio_track(folder, folder))
		return 6;
	return 0;
}
