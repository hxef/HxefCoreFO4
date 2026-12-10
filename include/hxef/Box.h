#pragma once

#include "hxef/Plugin.h"

#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

// A question in vanilla's message box, with as many buttons as it is given,
// the last one its cancel. Not named MessageBox, which windows.h makes a
// macro.
namespace hxef::Box
{
	// Lets Tab and Escape cancel the plugin's box, as its last button does.
	// The game takes Escape for its pause menu before a box hears it, and on
	// OG no box answers Tab. A place patched needs a part, so the plugin runs
	// this from a row with a part, one from TraceFrom on when no part of its
	// own fits, see hxef/Parts.h.
	void Install();

	// In the message box movie, on the first frame the plugin's box shows,
	// this moves its highlight from the first button to the a_start of Ask,
	// so a box can start on its cancel. Under a message box mod it also keeps
	// the plugin's box solid where the mod would draw it see-through, and
	// drops a press made before the box was drawn, such as the Enter let go
	// that pressed the button which asked. Every other box goes on as
	// before. Movies runs it.
	void OnMovieLoaded(Scaleform::GFx::Movie& a_movie, std::string_view a_file);

	// What a box calls back into. The game owns it once handed over and frees
	// it with its own allocator, so a class built on it uses the heap macro,
	// F4_HEAP_REDEFINE_NEW. While one lives, the box it belongs to counts as
	// the plugin's own.
	class Callback : public RE::IMessageBoxCallback
	{
	public:
		Callback();
		~Callback() override;

		Callback(const Callback&) = delete;
		Callback& operator=(const Callback&) = delete;

		// Fallout 4's call with the button pressed. The trace says which
		// button answered, then Answer gets it.
		void operator()(std::uint8_t a_button) final;

	private:
		virtual void Answer(std::uint8_t a_button) = 0;
	};

	// How wide the text of a row the plugin lays may be, in the row's pixels:
	// the room in vanilla's row field. A message box mod that sizes its rows
	// to their text grows its box with them, up to where its row field starts
	// to wrap, so the same room holds there. A row seen past its field gives
	// a narrower room, that field's, until the game quits. Rows are measured
	// only while Options::boxRowRoom is on.
	[[nodiscard]] double RowRoom();

	// The a_start of Ask that leaves no button highlighted.
	inline constexpr std::uint32_t NO_ROW = std::numeric_limits<std::uint32_t>::max();

	// Puts the question up and hands a_callback the number of the button
	// pressed, from 0. The last button is cancel, and the Cancel key, Tab or
	// B, and Escape press it too. When the box never opens, the callback gets
	// the cancel button and is freed here. The box pauses whatever is under
	// it, and its highlight starts on button a_start, the first by default,
	// see OnMovieLoaded. With NO_ROW it takes the highlight off, so Enter
	// presses nothing until Down or the mouse highlights a button. Up does
	// nothing then, as the movie has it. A message box mod can keep it on the
	// first. A box asked from the MCM page is drawn over it, and MCM works
	// again once it closes.
	void Ask(const char* a_title, const char* a_body, const std::vector<std::string>& a_buttons, Callback* a_callback,
		std::uint32_t a_start = 0);

	// Whether the plugin has a box up or waiting. Ask counts nothing, so a
	// button that asks checks this first, or a second press queues a second
	// box.
	[[nodiscard]] bool AnyAsked();

	// Vanilla's own button words, which the game translates.
	inline constexpr const char* OK_WORD = "$OK";
	inline constexpr const char* CANCEL_WORD = "$CANCEL";
	inline constexpr const char* RESET_WORD = "$RESET";
	inline constexpr const char* DELETE_WORD = "$DELETE";

	// Shows a_body in a box with OK only, which answers nothing.
	void Tell(const std::string& a_body);

	// When Confirm's yes runs: as the box closes, or as an F4SE task after
	// it, so a box the yes opens queues after this one. With no F4SE task
	// interface a task runs at once.
	enum class Yes
	{
		kAsBoxCloses,
		kAsTask,
	};

	// What a button of the plugin's MCM pages asks before it changes
	// settings.
	struct Question
	{
		// The button's name and what it asks about, or nothing, for its trace
		// lines: "MCM's Reset preset button asks about Hard".
		std::string_view button{};
		std::string_view about{};

		std::string body{};

		// The yes button's word, such as RESET_WORD. CANCEL follows it.
		std::string yes{};

		// The work the yes does, as the trace line of the changes written
		// before it names it, such as "reset", see Mcm::WriteOwed.
		std::string_view owed{};

		// The button the highlight starts on, 1 for CANCEL, see Ask.
		std::uint32_t start = 0;

		Yes when = Yes::kAsBoxCloses;
	};

	// Asks a_question with its yes and CANCEL, unless a box of the plugin's
	// is up or waiting already, which the trace says. On yes, and only while
	// the settings are not locked, as read when the yes runs, the page's
	// owed changes are written, then a_apply runs, and the page is drawn
	// again when it returns true. CANCEL, Tab and Escape change nothing.
	void Confirm(const Question& a_question, std::function<bool()> a_apply);
}
