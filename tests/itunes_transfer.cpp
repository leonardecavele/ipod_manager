#include "../foo_dop/itunes_transfer.h"
#include <iostream>
#include <map>
#include <optional>

using namespace ipod::itunes;

namespace
{
	struct operation
	{
		std::wstring path;
		int polls;
		long tracks;
		bool busy() { return polls-- > 0; }
		long count() const { return tracks; }
		std::wstring first_track() const { return path; }
	};

	struct playlist
	{
		std::vector<std::wstring> received;
		int polls = 1;
		long result = 1;
		bool disconnected = false;
		bool incomplete = false;
		operation add(const std::wstring& file)
		{
			if (disconnected && !received.empty())
				throw std::runtime_error("device removed");
			received.push_back(file);
			return {file, polls, result};
		}
		int linked = 0;
		void add_existing(const std::wstring& file) { received.push_back(file); ++linked; }
		long count() const { return static_cast<long>(received.size()) - (incomplete ? 1 : 0); }
	};

	struct progress
	{
		std::chrono::seconds elapsed{0};
		int remaining = 100;
		size_t completed = 0;
		void check() { if (remaining-- == 0) throw std::runtime_error("cancelled"); }
		auto now() const { return elapsed; }
		void wait() { elapsed += std::chrono::seconds(30); }
		void update(size_t done, size_t) { completed = done; }
	};
}

int main()
{
#define CHECK(test) do { if (!(test)) { std::cerr << "Failed line " << __LINE__ << ": " #test "\n"; return 1; } } while (0)
	usb_inventory usb;
	usb.observe(L"USB\\VID_05AC&PID_129E&MI_00\\interface");
	usb.observe(L"USB\\VID_0001&PID_129E\\other");
	CHECK(!usb.unambiguous());
	usb.observe(L"usb\\vid_05ac&pid_129e\\test");
	CHECK(usb.unambiguous());
	auto two = usb;
	two.observe(L"USB\\VID_05AC&PID_129E\\second");
	CHECK(!two.unambiguous());
	usb.observe(L"USB\\VID_05AC&PID_12A8\\phone");
	CHECK(!usb.unambiguous());

	for (auto version : {L"4.3.5", L"5.0", L"5.1.1", L"6.1.6"})
		CHECK(supported_version(version));
	for (auto version : {L"", L"6", L"6.1.", L"6..6", L"6.1beta", L"6.1.6.1", L"6.x", L"7.0", L"16.1"})
		CHECK(!supported_version(version));
	device selected{1, L"Test", L"6.1.6"};
	CHECK(selected.matches({1, L"Test", L"6.1.6"}));
	CHECK(!selected.matches({2, L"Test", L"6.1.6"}));
	CHECK(!selected.matches({1, L"Other", L"6.1.6"}));
	CHECK(!selected.matches({1, L"Test", L"5.1.1"}));

	for (auto file : {L"light.MP3", L"music.m4A", L"test.aac", L"test.wav", L"test.aif", L"test.aiff"})
		CHECK(supported_file(file));
	for (auto file : {L"folder.mp3\\other", L"test.mp3.exe", L"test", L"test.flac", L"test.m4p", L"test.m3u"})
		CHECK(!supported_file(file));

	const std::vector<std::wstring> files{L"C:\\Music\\\u594f.mp3", L"D:\\A & B\\\u00e9.m4a"};
	playlist list;
	progress status;
	size_t accepted = 0;
	std::map<std::wstring, std::optional<std::wstring>> shared;
	shared.try_emplace(files.back());
	add_tracks(list, files, status, accepted, shared);
	CHECK(list.received == files && accepted == 2 && status.completed == 2);
	CHECK(status.elapsed.count() == 60);

	CHECK(list.linked == 0 && shared.at(files.back()) == files.back());
	playlist second;
	add_tracks(second, {files.back(), L"third.mp3"}, status, accepted, shared);
	CHECK(second.linked == 1 && accepted == 4 && second.received.front() == files.back());
	CHECK(second.received.back() == L"third.mp3");
	shared.clear();

	auto fails = [&](playlist test, int remaining, size_t confirmed, size_t attempts) {
		progress watch;
		watch.remaining = remaining;
		size_t done = 0;
		try { add_tracks(test, files, watch, done, shared); }
		catch (const std::runtime_error&)
		{
			return done == confirmed && watch.completed == confirmed && test.received.size() == attempts;
		}
		return false;
	};
	CHECK(fails({}, 0, 0, 0));
	CHECK(fails({}, 1, 0, 1));
	CHECK(fails({}, 2, 1, 1));
	playlist stalled;
	stalled.polls = 8;
	CHECK(fails(stalled, 100, 0, 1));
	playlist rejected;
	rejected.result = 0;
	CHECK(fails(rejected, 100, 0, 1));
	rejected.result = 2;
	CHECK(fails(rejected, 100, 0, 1));
	playlist removed;
	removed.disconnected = true;
	CHECK(fails(removed, 100, 1, 1));
	playlist mismatch;
	mismatch.incomplete = true;
	CHECK(fails(mismatch, 100, 2, 2));
}
