#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <string_view>

// A task that waits until the place shows after a loading screen. Vanilla
// sharpens the textures of the place the player stands at before its loading
// screen closes. What streams in after that is sharpened only by a job of the
// running frame, and no frame job runs while a menu pauses the game. So a
// message box opened right after the close freezes whatever was still soft.
namespace hxef::Events
{
	// The time of play the place gets before the task runs, and the time
	// after which a fade still up or textures still asked no longer hold it.
	// Both count only time in which the game is not paused, from the last
	// close of a loading screen.
	inline constexpr std::chrono::milliseconds PLAY_UNTIL_SHOWN{ 2500 };
	inline constexpr std::chrono::milliseconds MOST_UNTIL_SHOWN{ 8000 };

	// What the task finds when it runs.
	struct Shown
	{
		enum class Why : std::uint8_t
		{
			kShown,   // every condition holds
			kLimit,   // MOST_UNTIL_SHOWN of play passed with the fade or textures left
			kPushed,  // another WhenShown took the wait, so it runs at once
		};
		Why           why = Why::kShown;
		float         played = 0.0F;  // seconds of play since the last close
		bool          fader = false;  // vanilla's FaderMenu was still open
		bool          read = false;   // vanilla's texture round could be read
		std::uint8_t  pending = 0;    // its pending byte, 0 when none runs
		std::uint32_t done = 0;       // the textures it has done
		std::uint32_t asked = 0;      // the textures it was asked for
	};

	// Runs a_task on F4SE's task queue once the place shows: no loading
	// screen open, the game not paused, PLAY_UNTIL_SHOWN of play since the
	// last loading screen closed (or since this call when none closed after
	// it), vanilla's fade gone and nothing left for its texture round. Any
	// thread. 1 wait per plugin: a 2nd call runs the waiting task at once with
	// Why::kPushed and then waits for its own.
	void WhenShown(std::function<void(const Shown&)> a_task);

	// Drops a waiting task unrun. True when one waited.
	bool CancelShown();

	// Whether a task of WhenShown waits, so that a caller can keep from
	// pushing it.
	[[nodiscard]] bool ShownWaits();

	// Whether vanilla's UI has the menu named a_menu open, such as
	// "LoadingMenu". False before the UI exists.
	[[nodiscard]] bool MenuOpen(std::string_view a_menu);

	// At the plugin's start: finds the 3 values of vanilla's texture round
	// and writes 1 debug line. False with a warning when the game version
	// lacks one, and then a wait rests on the fade and the time of play.
	bool CheckShown();
}
