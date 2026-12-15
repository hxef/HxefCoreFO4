#pragma once

#include "hxef/Plugin.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

// The trace logs, for lines that arrive in floods: one per call of a hook the
// game makes over and over. The main log keeps what was patched and what went
// wrong. The rest goes to the files of Options::traceFiles, each
// <name>.<file> beside the main log, such as CSFT.trace.log, see Log.h.
// bTraceLogs switches them on together, see Settings.h. Anything that can
// happen more than once in a session goes here, not in the main log. A line
// goes to the file that lists its tag, else to the first file. A file asked
// for by its place in the list goes through Named below.
//
// A file reads as blocks. A header line with a tag in capitals opens one, SAVE
// or TRAVEL, with the clock time and the thread. The lines below carry a
// lowercase tag and the milliseconds since the header:
//
//     18:53:01.663  SAVE    quicksave key                      thread 2348
//             +0ms  rule    refused, a crippled limb
//
// A line with no block open becomes a header of its own. A line names its
// thread only when it differs from the header's. Each Mark opens a block in
// every file at once: the plugin starting, the main menu, a save loading and
// loaded, a new game, a full reset and every file loaded.
namespace hxef::Trace
{
	// Opens the files beside the main log when bTraceLogs is on. Run calls it
	// after Log::OpenMain, which opens the main log.
	void Open();

	// Lets lines through to the files, or stops them. The files open the
	// first time and stay open, since another thread may be part way into a
	// line. Open calls it with bTraceLogs as the game starts.
	void Switch(bool a_on);

	// False while the trace logs are switched off or the plugin has none.
	// Every function below asks first, so a trace call costs almost nothing
	// while they are.
	bool IsOpen();

	// Whether a_tag writes anything, false for a tag of Options::quietTags.
	// Take a tag out of that list while working on its code.
	[[nodiscard]] bool Wanted(std::string_view a_tag);

	namespace detail
	{
		// Which file of Options::traceFiles a tag's lines go to: the one that
		// lists it, else the first.
		[[nodiscard]] std::size_t ByTag(std::string_view a_tag);

		void Begin(std::size_t a_file, std::string_view a_tag, std::string_view a_text);
		void Mark(std::string_view a_tag, std::string_view a_text);
		void Group(std::size_t a_file, std::string_view a_tag, std::string_view a_text);
		void Line(std::size_t a_file, std::string_view a_tag, std::string_view a_text);
		void Once(std::size_t a_file, std::string_view a_tag, std::string_view a_text);
		void First(std::size_t a_file, std::string_view a_tag, std::string_view a_text);
		void Count(std::size_t a_file, std::string_view a_tag, std::string_view a_what);

		[[nodiscard]] std::uint32_t Blocks(std::size_t a_file);

		// The hold of Named, for this thread.
		void Hold(std::size_t a_file);
		void Release(std::size_t a_lines);
	}

	// Opens a new block. Header tags are written in capitals, SAVE or TRAVEL.
	template <class... T>
	void Begin(std::string_view a_tag, std::format_string<T...> a_fmt, T&&... a_args)
	{
		if (IsOpen()) {
			detail::Begin(detail::ByTag(a_tag), a_tag, std::format(a_fmt, std::forward<T>(a_args)...));
		}
	}

	// Opens a block unless one with this tag is still open, so a run of lines
	// that belong together shares one header.
	inline void Group(std::string_view a_tag, std::string_view a_text)
	{
		if (IsOpen()) {
			detail::Group(detail::ByTag(a_tag), a_tag, a_text);
		}
	}

	// One line into the open block. Line tags are lowercase, rule or need. A
	// quiet tag writes nothing.
	template <class... T>
	void Line(std::string_view a_tag, std::format_string<T...> a_fmt, T&&... a_args)
	{
		if (IsOpen() && Wanted(a_tag)) {
			detail::Line(detail::ByTag(a_tag), a_tag, std::format(a_fmt, std::forward<T>(a_args)...));
		}
	}

	// Line for code the game runs over and over on the same thing, a list
	// sorted or a menu drawn again and again. Written once, then again after a
	// pause.
	template <class... T>
	void Once(std::string_view a_tag, std::format_string<T...> a_fmt, T&&... a_args)
	{
		if (IsOpen() && Wanted(a_tag)) {
			detail::Once(detail::ByTag(a_tag), a_tag, std::format(a_fmt, std::forward<T>(a_args)...));
		}
	}

	// Line for what the game works out the same way all session. Written the
	// first time its words come up since the last Mark, so it comes again only
	// once something in it changes.
	template <class... T>
	void First(std::string_view a_tag, std::format_string<T...> a_fmt, T&&... a_args)
	{
		if (IsOpen() && Wanted(a_tag)) {
			detail::First(detail::ByTag(a_tag), a_tag, std::format(a_fmt, std::forward<T>(a_args)...));
		}
	}

	// Counts one of a kind of thing the open block has too many of to list,
	// so it goes after a Group or a Begin. The block ends with one line giving
	// every count, written as the next block opens.
	inline void Count(std::string_view a_tag, std::string_view a_what)
	{
		if (IsOpen() && Wanted(a_tag)) {
			detail::Count(detail::ByTag(a_tag), a_tag, a_what);
		}
	}

	// Opens a block in every file at once. Every line First wrote may come
	// again after it.
	template <class... T>
	void Mark(std::string_view a_tag, std::format_string<T...> a_fmt, T&&... a_args)
	{
		if (IsOpen()) {
			detail::Mark(a_tag, std::format(a_fmt, std::forward<T>(a_args)...));
		}
	}

	// The lines of 1 file asked for by its place in Options::traceFiles,
	// whatever the tag, as a plugin asks for its NPC file. Quiet says the quiet
	// tags apply to it. The plugin names it, such as
	// using Npc = hxef::Trace::Named<2, true>.
	template <std::size_t File, bool Quiet>
	struct Named
	{
		template <class... T>
		static void Begin(std::string_view a_tag, std::format_string<T...> a_fmt, T&&... a_args)
		{
			if (IsOpen()) {
				detail::Begin(File, a_tag, std::format(a_fmt, std::forward<T>(a_args)...));
			}
		}

		template <class... T>
		static void Line(std::string_view a_tag, std::format_string<T...> a_fmt, T&&... a_args)
		{
			if (IsOpen() && (!Quiet || Wanted(a_tag))) {
				detail::Line(File, a_tag, std::format(a_fmt, std::forward<T>(a_args)...));
			}
		}

		// How many blocks this file has opened. 2 lines with the same count
		// are in the same block.
		[[nodiscard]] static std::uint32_t Blocks() { return detail::Blocks(File); }

		// From Hold to Release this thread's Begin and Line for this file
		// wait in a list of the thread's own. Release writes the first
		// a_lines in order, SIZE_MAX for all, and drops the rest. For the
		// tries of a call that runs again until 1 counts, so the file shows
		// only that try. Nothing waits while no thread holds. A thread holds
		// 1 file at a time, so a second Hold drops what the first kept. Lines
		// that reach the held file by their tag wait too, and Once, First,
		// Group, Count and Mark never wait.
		static void Hold() { detail::Hold(File); }
		static void Release(std::size_t a_lines) { detail::Release(a_lines); }
	};
}
