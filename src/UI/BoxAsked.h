#pragma once

#include "hxef/Box.h"

#include <cstdint>
#include <optional>
#include <string_view>

// The list of the plugin's boxes, which Box.cpp keeps and BoxMovie.cpp reads,
// and the end of the main log's lines about the box's 2 keys, which
// Patch/Owners.cpp reads. Private to the library.
namespace hxef::Box
{
	// A callback the plugin handed the game, and the number its box goes by in
	// the trace log, from 1.
	struct Asked
	{
		const RE::IMessageBoxCallback* callback = nullptr;
		std::uint64_t                  number = 0;
		// The number of its last button, its cancel.
		std::uint8_t last = 0;
		// The button its highlight is still to be put on, NO_ROW to take it
		// off, 0 once it is there or for the first, and how many buttons the
		// box has.
		std::uint32_t start = 0;
		std::uint32_t buttons = 0;
		// Whether the box has been drawn, so a press can answer it.
		bool drawn = false;
	};

	// In Box.cpp: the box a_callback belongs to, or nothing for a vanilla box
	// or another mod's, setting the button it starts on, 0 once it is there,
	// and noting that it was drawn.
	[[nodiscard]] std::optional<Asked> Find(const RE::IMessageBoxCallback* a_callback);
	void                               StartAt(const RE::IMessageBoxCallback* a_callback, std::uint32_t a_start, std::uint32_t a_buttons);
	void                               Drawn(const RE::IMessageBoxCallback* a_callback);

	// In Box.cpp: what a main log line about a_what, a place Install
	// patches, ends with when its part's row gives no words of its own, see
	// PartRow: the keys work while a_written, else they may not. Empty for any
	// other place.
	[[nodiscard]] std::string_view KeysTail(std::string_view a_what, bool a_written);
}
