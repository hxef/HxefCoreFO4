#pragma once

#include <RE/Fallout.h>
#include <F4SE/F4SE.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>

// Game events, F4SE's task queue and moments kept across threads: the jobs
// every plugin of hxef repeats around them.
namespace hxef::Events
{
	// -------------------------------------------------------------------
	// A game event sink registered once
	// -------------------------------------------------------------------

	namespace detail
	{
		template <class Event>
		std::type_identity<Event> EventOf(const RE::BSTEventSink<Event>&);
	}

	// The event a sink class takes, from the 1 BSTEventSink it derives from.
	template <class Sink>
	using EventOf = typename decltype(detail::EventOf(std::declval<const Sink&>()))::type;

	// What WatchOnce did.
	enum class Watched : std::uint8_t
	{
		kNow,       // the sink is registered by this call
		kBefore,    // an earlier call registered it
		kNoSource,  // the source is not there yet, so nothing is registered
	};

	// Registers 1 Sink of the plugin's own with a_source, once for the game.
	// The game's event sources outlive every full reset, and a second sink
	// would take every event twice. a_source is read by the caller, as
	// RE::UI::GetSingleton() for the menus or TESHitEvent::GetEventSource(),
	// and may be nullptr, which a later call can mend. The sink lives as long
	// as the game. The caller keeps its own time and its own lines for each
	// answer.
	template <class Sink>
	Watched WatchOnce(RE::BSTEventSource<EventOf<Sink>>* a_source)
	{
		static std::atomic<bool> registered{ false };
		if (registered.load()) {
			return Watched::kBefore;
		}
		if (!a_source) {
			return Watched::kNoSource;
		}
		if (registered.exchange(true)) {
			return Watched::kBefore;
		}
		static Sink sink;
		a_source->RegisterSink(&sink);
		return Watched::kNow;
	}

	// -------------------------------------------------------------------
	// F4SE's task queue
	// -------------------------------------------------------------------

	// Hands a_task to F4SE's task queue, which runs it at its next pass on
	// the thread that runs the game's tasks. False with nothing queued when
	// F4SE has no task interface, so the caller runs its own fallback.
	inline bool Later(std::function<void()> a_task)
	{
		const auto* tasks = F4SE::GetTaskInterface();
		if (!tasks) {
			return false;
		}
		tasks->AddTask(std::move(a_task));
		return true;
	}

	// -------------------------------------------------------------------
	// A moment kept across threads
	// -------------------------------------------------------------------

	// 1 moment by the steady clock, so waiting or sleeping in the game counts
	// nothing, or never. Every read and write is atomic.
	class Stamp
	{
	public:
		using Clock = std::chrono::steady_clock;

		// The moment is now.
		void Now() noexcept { _at.store(Clock::now().time_since_epoch().count()); }

		// The moment never came.
		void Forget() noexcept { _at.store(NEVER); }

		// The time since the moment, none while it never came.
		[[nodiscard]] std::optional<Clock::duration> Since() const noexcept { return SinceAt(_at.load()); }

		// The same, and the moment never came from then on, in 1 step, so 2
		// threads never both take it.
		[[nodiscard]] std::optional<Clock::duration> Take() noexcept { return SinceAt(_at.exchange(NEVER)); }

	private:
		static constexpr Clock::rep NEVER = std::numeric_limits<Clock::rep>::min();

		[[nodiscard]] static std::optional<Clock::duration> SinceAt(Clock::rep a_at) noexcept
		{
			if (a_at == NEVER) {
				return std::nullopt;
			}
			return Clock::now() - Clock::time_point{ Clock::duration{ a_at } };
		}

		std::atomic<Clock::rep> _at{ NEVER };
	};
}
