#include "hxef/Hud.h"

#include <chrono>
#include <mutex>
#include <string>
#include <string_view>

namespace hxef::Hud
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		// The last line shown with a hold, and when. Hooks on several threads
		// show lines.
		std::mutex        g_lock;
		std::string       g_last;
		Clock::time_point g_shownAt{};

		// True when the same line went out within a_hold, and how long ago.
		// Otherwise a_text is kept as the last line, shown now.
		bool HeldBack(const std::string& a_text, std::chrono::milliseconds a_hold, Clock::time_point a_now, Clock::duration& a_ago)
		{
			const std::scoped_lock l{ g_lock };
			if (a_text == g_last && a_now - g_shownAt < a_hold) {
				a_ago = a_now - g_shownAt;
				return true;
			}
			g_last = a_text;
			g_shownAt = a_now;
			return false;
		}
	}

	void Line(std::string_view a_text, Way a_way)
	{
		if (a_text.empty()) {
			return;
		}
		const std::string text{ a_text };
		if (a_way.hold > std::chrono::milliseconds::zero()) {
			const auto      now = Clock::now();
			Clock::duration ago{};
			if (HeldBack(text, a_way.hold, now, ago)) {
				REX::DEBUG("HUD line held back, the same line went out {:d} ms ago: {:s}",
					std::chrono::duration_cast<std::chrono::milliseconds>(ago).count(), text);
				return;
			}
			REX::DEBUG("HUD line sent: {:s}", text);
		}
		RE::SendHUDMessage::ShowHUDMessage(text.c_str(), a_way.sound, a_way.throttle, a_way.warning);
	}
}
