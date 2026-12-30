#include "../foo_dop/itunes_transfer.h"
#include <iostream>
#include <optional>

using namespace ipod::itunes;
using namespace std::chrono_literals;

namespace
{
	struct state
	{
		bool running = false, snapshot_failed = false, minimize_failed = false;
		int connections = 0, minimizations = 0;
		std::string warning;
	} app;

	struct session
	{
		session() = default;
		session(const session&) = delete;
		session(session&&) = default;

		static bool is_running()
		{
			if (app.snapshot_failed)
				throw std::runtime_error("unknown process state");
			return app.running;
		}

		static session connect(bool allow_start, bool* started)
		{
			++app.connections;
			if (!app.running && !allow_start)
				throw std::runtime_error("closed before connect");
			*started = !app.running;
			app.running = true;
			return {};
		}

		void minimize_browser() const
		{
			++app.minimizations;
			if (app.minimize_failed)
				throw std::runtime_error("window unavailable");
		}
	};

	struct progress
	{
		std::chrono::seconds elapsed{0};
		std::chrono::seconds abort_at{60};
		void check() const { if (elapsed >= abort_at) throw std::runtime_error("cancelled"); }
		auto now() const { return std::chrono::steady_clock::time_point{} + elapsed; }
		void wait_for_device() { elapsed += 1s; }
	};

	template<typename Action>
	bool fails(Action action, std::string_view expected = {})
	{
		try { action(); }
		catch (const std::runtime_error& ex) { return expected.empty() || expected == ex.what(); }
		return false;
	}
}

int main()
{
#define CHECK(test) do { if (!(test)) { std::cerr << "Failed line " << __LINE__ << ": " #test "\n"; return 1; } } while (0)
	auto warn = [](const char* text) { app.warning = text; };
	auto accept = [](bool) { return true; };
	CHECK(!connect_for_transfer<session>([](bool) { return false; }, warn));
	CHECK(!app.running && app.connections == 0);
	CHECK(connect_for_transfer<session>([](bool running) { return !running; }, warn));
	CHECK(app.running && app.connections == 1 && app.minimizations == 1 && app.warning.empty());
	CHECK(connect_for_transfer<session>([](bool running) { return running; }, warn));
	CHECK(app.connections == 2 && app.minimizations == 1);

	// Ownership can change between observing the process and connecting.
	app = {};
	CHECK(connect_for_transfer<session>([](bool) { app.running = true; return true; }, warn));
	CHECK(app.minimizations == 0);
	CHECK(fails([&] { connect_for_transfer<session>([](bool) { app.running = false; return true; }, warn); },
		"closed before connect"));
	CHECK(!app.running && app.minimizations == 0);

	app = {};
	app.snapshot_failed = true;
	CHECK(fails([&] { connect_for_transfer<session>(accept, warn); }, "unknown process state"));
	CHECK(app.connections == 0);
	app.snapshot_failed = false;
	app.minimize_failed = true;
	CHECK(connect_for_transfer<session>(accept, warn));
	CHECK(app.connections == 1 && app.minimizations == 1 && app.warning == "window unavailable");

	const device touch{42, L"Test", L"6.1.6"};
	auto usb = [] { return usb_inventory{1, 0}; };
	int reads = 0;
	auto ready = [&] { ++reads; return std::optional<device>(touch); };
	progress watch;
	CHECK(wait_for_device(watch, usb, ready).matches(touch));
	CHECK(reads == 1 && watch.elapsed == 0s);

	// A successful read with no source yet resets the transient error counter.
	reads = 0;
	auto slow = [&]() -> std::optional<device> {
		if (++reads == 3) return {};
		if (reads < 6) throw std::runtime_error("busy");
		return touch;
	};
	CHECK(wait_for_device(watch, usb, slow).matches(touch));
	CHECK(reads == 6 && watch.elapsed == 5s);

	reads = 0;
	watch = {};
	auto busy = [&]() -> std::optional<device> { ++reads; throw std::runtime_error("busy"); };
	CHECK(fails([&] { wait_for_device(watch, usb, busy); }, "busy"));
	CHECK(reads == 3 && watch.elapsed == 2s);

	watch = {};
	auto absent = [] { return std::optional<device>{}; };
	CHECK(fails([&] { wait_for_device(watch, usb, absent); }));
	CHECK(watch.elapsed == 20s);

	reads = 0;
	watch = {};
	auto ambiguous = [] { return usb_inventory{1, 1}; };
	CHECK(fails([&] { wait_for_device(watch, ambiguous, ready); }));
	CHECK(reads == 0 && watch.elapsed == 0s);
	auto unplug = [&] { return watch.elapsed == 0s ? usb() : usb_inventory{}; };
	CHECK(fails([&] { wait_for_device(watch, unplug, absent); }));
	CHECK(watch.elapsed == 1s);

	watch = {};
	watch.abort_at = 0s;
	CHECK(fails([&] { wait_for_device(watch, usb, ready); }, "cancelled"));
	CHECK(reads == 0);
	watch.abort_at = 2s;
	CHECK(fails([&] { wait_for_device(watch, usb, absent); }, "cancelled"));
	CHECK(watch.elapsed == 2s);
}
