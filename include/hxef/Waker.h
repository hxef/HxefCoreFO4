#pragma once

#include <chrono>
#include <string_view>

// A thread of its own that wakes a plugin's work at a fixed beat while it is
// woken and sleeps at no cost the rest of the time. The work itself goes on
// F4SE's task queue, so the thread never touches the game.
namespace hxef::Events
{
	// The thread is made at the first Start and never ends, is never joined
	// and never meets its state freed, so quitting the game never waits for
	// it. While woken it runs a_tick every a_every, on its own thread: a_tick
	// only queues work (Later, LaterOnce) and reads atomics. Declare 1 per
	// use at namespace scope:
	//
	//   hxef::Events::Waker g_watch{ std::chrono::milliseconds{ 500 }, [] { Events::LaterOnce(g_queued, Check); },
	//       "No thread for the watch, so ..." };
	//
	// Any thread may call it.
	class Waker
	{
	public:
		using Clock = std::chrono::steady_clock;
		using Tick = void (*)();

		// a_without is the whole warning written once when no thread can be
		// made, saying what the plugin then does instead.
		Waker(std::chrono::milliseconds a_every, Tick a_tick, std::string_view a_without);
		~Waker() = default;
		Waker(const Waker&) = delete;
		Waker& operator=(const Waker&) = delete;

		// Makes the thread the first time. False when it cannot be made, at
		// every call, with the warning written once: a_tick then never runs.
		bool Start();

		// Starts it and keeps a_tick running until a_until, or until Sleep.
		// A later call sets a new end. False as Start.
		bool Wake(Clock::time_point a_until = Clock::time_point::max());

		// Lets the thread sleep from its next beat on. A beat that already
		// began may still run a_tick once.
		void Sleep();

	private:
		struct State;
		State* _state;  // made once and never freed
	};
}
