#include "hxef/Shown.h"

#include "hxef/Events.h"
#include "hxef/Runtime.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace hxef::Events
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		// The check runs this often while a task waits.
		constexpr auto CHECK_EVERY = std::chrono::milliseconds{ 100 };

		// The most 1 check adds to the time of play, so a hitch or a frame
		// that never ran never counts as play.
		constexpr auto STEP_MOST = std::chrono::milliseconds{ 250 };

		// Vanilla's texture round: a pending byte, the textures done and the
		// textures asked. Its blocking pass (AE 2229488, OG 567356) waits for
		// pending 0 or done >= asked, compared unsigned. Only read here, never
		// written, and the pass is never called.
		constexpr RE::RuntimeID ROUND_PENDING{ 2698346, 970743 };
		constexpr RE::RuntimeID ROUND_DONE{ 2698349, 64175 };
		constexpr RE::RuntimeID ROUND_ASKED{ 2698352, 1403651 };

		struct Wait
		{
			std::function<void(const Shown&)> task;
			Clock::duration                    played{};
			Clock::time_point                  last;
			bool                               held = false;  // the last check saw a loading screen or a pause, so the time since is not play
		};

		struct State
		{
			std::mutex              lock;
			std::condition_variable wake;
			std::optional<Wait>     wait;
			std::atomic<int>        loads{ 0 };  // every open and close of a loading screen since the last check
			std::atomic<bool>       queued{ false };
			std::atomic<bool>       known{ false };  // the 3 values below are found
			std::atomic<bool>       noThread{ false };
			std::uintptr_t          pending = 0;
			std::uintptr_t          done = 0;
			std::uintptr_t          asked = 0;
		};

		// Made once and never freed, so the thread never meets it gone as the
		// game quits.
		State& TheState()
		{
			static auto* state = new State;
			return *state;
		}

		bool Open(std::string_view a_menu)
		{
			const auto* ui = RE::UI::GetSingleton();
			return ui && ui->GetMenuOpen(a_menu);
		}

		// Whether the frame's jobs run: no menu pauses the game and the
		// game's time is not frozen.
		bool Runs()
		{
			const auto* ui = RE::UI::GetSingleton();
			const auto* main = RE::Main::GetSingleton();
			return ui && main && ui->menuMode == 0 && !main->freezeTime;
		}

		bool Find()
		{
			auto& state = TheState();
			if (state.known.load()) {
				return true;
			}
			if (!ROUND_PENDING.has() || !ROUND_DONE.has() || !ROUND_ASKED.has()) {
				return false;
			}
			state.pending = ROUND_PENDING.address();
			state.done = ROUND_DONE.address();
			state.asked = ROUND_ASKED.address();
			state.known.store(true);
			return true;
		}

		// The round's 3 values as they read now. Vanilla guards them with its
		// own lock, so a read can be 1 round off, which moves a task by 1
		// check.
		void ReadRound(Shown& a_shown)
		{
			auto& state = TheState();
			a_shown.read = Find();
			if (a_shown.read) {
				a_shown.pending = *reinterpret_cast<const volatile std::uint8_t*>(state.pending);
				a_shown.done = *reinterpret_cast<const volatile std::uint32_t*>(state.done);
				a_shown.asked = *reinterpret_cast<const volatile std::uint32_t*>(state.asked);
			}
		}

		bool NoneLeft(const Shown& a_shown)
		{
			return !a_shown.read || a_shown.pending == 0 || a_shown.done >= a_shown.asked;
		}

		float Seconds(Clock::duration a_time)
		{
			return std::chrono::duration<float>(a_time).count();
		}

		void RunNow(std::function<void(const Shown&)> a_task, const Shown& a_shown)
		{
			if (!Later([task = a_task, a_shown] { task(a_shown); })) {
				a_task(a_shown);
			}
		}

		// On F4SE's task queue, where every game read of the wait happens.
		void Check()
		{
			auto&                             state = TheState();
			std::function<void(const Shown&)> task;
			Shown                             shown;
			{
				const std::scoped_lock l{ state.lock };
				if (!state.wait) {
					return;
				}
				auto&      wait = *state.wait;
				const auto now = Clock::now();
				const bool loading = Open("LoadingMenu"sv);
				const bool paused = !Runs();
				// A loading screen sets the time of play back to 0.
				if (state.loads.exchange(0) != 0 || loading) {
					wait.played = {};
				} else if (!paused && !wait.held) {
					wait.played += std::min<Clock::duration>(now - wait.last, STEP_MOST);
				}
				wait.last = now;
				wait.held = paused || loading;
				if (loading || paused || wait.played < PLAY_UNTIL_SHOWN) {
					return;
				}
				shown.played = Seconds(wait.played);
				shown.fader = Open("FaderMenu"sv);
				ReadRound(shown);
				const bool clear = !shown.fader && NoneLeft(shown);
				if (!clear && wait.played < MOST_UNTIL_SHOWN) {
					return;
				}
				shown.why = clear ? Shown::Why::kShown : Shown::Why::kLimit;
				task = std::move(wait.task);
				state.wait.reset();
			}
			if (task) {
				task(shown);
			}
		}

		void Waking()
		{
			auto& state = TheState();
			for (;;) {
				{
					std::unique_lock l{ state.lock };
					state.wake.wait(l, [&] { return state.wait.has_value(); });
				}
				std::this_thread::sleep_for(CHECK_EVERY);
				(void)LaterOnce(state.queued, Check);
			}
		}

		// Counts every open and close of a loading screen, so a screen
		// shorter than 1 check is never missed.
		class LoadingCount final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_event.menuName == "LoadingMenu"sv) {
					TheState().loads.fetch_add(1);
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void WhenShown(std::function<void(const Shown&)> a_task)
	{
		WatchOnce<LoadingCount>(RE::UI::GetSingleton());
		auto&                             state = TheState();
		std::function<void(const Shown&)> pushed;
		Shown                             shown{ .why = Shown::Why::kPushed };
		static std::once_flag started;
		std::call_once(started, [&state] {
			try {
				std::thread{ Waking }.detach();
			} catch (const std::exception&) {
				REX::WARN("No thread for the wait until a place shows, so such a task runs at once.");
				state.noThread.store(true);
			}
		});
		if (state.noThread.load()) {
			Shown now{ .why = Shown::Why::kLimit };
			now.fader = Open("FaderMenu"sv);
			ReadRound(now);
			RunNow(std::move(a_task), now);
			return;
		}
		{
			const std::scoped_lock l{ state.lock };
			if (state.wait) {
				pushed = std::move(state.wait->task);
				shown.played = Seconds(state.wait->played);
			}
			state.loads.store(0);
			state.wait = Wait{ .task = std::move(a_task), .played = {}, .last = Clock::now(), .held = false };
		}
		if (pushed) {
			shown.fader = Open("FaderMenu"sv);
			ReadRound(shown);
			RunNow(std::move(pushed), shown);
		}
		state.wake.notify_one();
	}

	bool CancelShown()
	{
		auto&                  state = TheState();
		const std::scoped_lock l{ state.lock };
		const bool             waited = state.wait.has_value();
		state.wait.reset();
		return waited;
	}

	bool CheckShown()
	{
		for (const auto& id : { ROUND_PENDING, ROUND_DONE, ROUND_ASKED }) {
			if (!id.has()) {
				REX::WARN("This game version lacks Address Library ID {:d} of vanilla's texture round, so a wait for a place to show rests on the fade and {:.1f} s of play.",
					Runtime::OldGen() ? id.og() : id.ae(), Seconds(PLAY_UNTIL_SHOWN));
				return false;
			}
		}
		(void)Find();
		REX::DEBUG("Vanilla's texture round reads at {:X} (ID {:d}), {:X} (ID {:d}) and {:X} (ID {:d}).", ROUND_PENDING.offset(), ROUND_PENDING.get(),
			ROUND_DONE.offset(), ROUND_DONE.get(), ROUND_ASKED.offset(), ROUND_ASKED.get());
		return true;
	}
}
