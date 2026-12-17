#include "hxef/Random.h"

#include <array>
#include <chrono>
#include <exception>
#include <random>
#include <thread>

namespace hxef::Random
{
	namespace
	{
		// The engine's start for the calling thread: 4 words of the system's
		// random source, then the clock and the thread, so 2 threads that
		// start at the same moment still differ. Without the system's source
		// the clock and the thread alone start it.
		std::mt19937_64 Started()
		{
			std::array<std::uint32_t, 8> words{};
			try {
				std::random_device system;
				for (std::size_t i = 0; i < 4; i++) {
					words[i] = system();
				}
			} catch (const std::exception&) {
			}
			const auto clock = static_cast<std::uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
			const auto thread = static_cast<std::uint64_t>(std::hash<std::thread::id>{}(std::this_thread::get_id()));
			words[4] = static_cast<std::uint32_t>(clock);
			words[5] = static_cast<std::uint32_t>(clock >> 32);
			words[6] = static_cast<std::uint32_t>(thread);
			words[7] = static_cast<std::uint32_t>(thread >> 32);
			std::seed_seq seeds(words.begin(), words.end());
			return std::mt19937_64{ seeds };
		}
	}

	std::uint64_t Seed()
	{
		// 1 engine per thread, made the first time that thread asks, so no
		// lock is needed and no thread ever reads another's engine.
		thread_local auto t_engine = Started();
		return t_engine();
	}
}
