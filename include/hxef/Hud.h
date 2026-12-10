#pragma once

#include <chrono>
#include <string_view>

// The line at the HUD's top left, the way vanilla says its own short news,
// such as "You cannot save right now".
namespace hxef::Hud
{
	// How a line shows. The first 3 are vanilla's own: the sound it plays, or
	// none, its throttle, which drops the same line sent again within about
	// 4 seconds, and its warning flag. With a hold, the same line again
	// within that long shows nothing, so a key held down does not stack it,
	// and the main log says at debug what went out and what was held back.
	struct Way
	{
		const char*               sound = nullptr;
		bool                      throttle = true;
		bool                      warning = true;
		std::chrono::milliseconds hold{};
	};

	// Shows a_text as a_way says. Nothing for an empty text. Any thread.
	void Line(std::string_view a_text, Way a_way = {});
}
