#include "hxef/Waker.h"

#include <condition_variable>
#include <exception>
#include <mutex>
#include <string>
#include <thread>

namespace hxef::Events
{
	struct Waker::State
	{
		std::mutex                lock;
		std::condition_variable   wake;
		Clock::time_point         until{};  // the beat runs while now is before it
		std::once_flag            made;
		bool                      ok = false;  // the thread was made, written once inside made
		std::chrono::milliseconds every;
		Tick                      tick;
		std::string               without;
	};

	Waker::Waker(std::chrono::milliseconds a_every, Tick a_tick, std::string_view a_without) :
		_state(new State{ .lock = {}, .wake = {}, .until = {}, .made = {}, .ok = false, .every = a_every, .tick = a_tick, .without = std::string{ a_without } })
	{}

	bool Waker::Start()
	{
		auto* state = _state;
		std::call_once(state->made, [state] {
			try {
				std::thread{ [state] {
					for (;;) {
						{
							std::unique_lock l{ state->lock };
							state->wake.wait(l, [state] { return Clock::now() < state->until; });
						}
						std::this_thread::sleep_for(state->every);
						state->tick();
					}
				} }.detach();
				state->ok = true;
			} catch (const std::exception&) {
				REX::WARN("{:s}", state->without);
			}
		});
		return state->ok;
	}

	bool Waker::Wake(Clock::time_point a_until)
	{
		if (!Start()) {
			return false;
		}
		{
			const std::scoped_lock l{ _state->lock };
			_state->until = a_until;
		}
		_state->wake.notify_one();
		return true;
	}

	void Waker::Sleep()
	{
		const std::scoped_lock l{ _state->lock };
		_state->until = {};
	}
}
