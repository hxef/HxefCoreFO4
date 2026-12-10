#pragma once

#include "hxef/Plugin.h"

#include <spdlog/common.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <string>
#include <utility>

// The main log, <name>.log, and the trace logs keep the logs of the game
// starts before, as many as iLogFiles says: 2 files keep <name>.log and
// <name>.1.log. As a log opens, the file of the start before moves to
// <name>.1.log, <name>.trace.1.log and so on, so a restart after a crash still
// has the lines that led to it. A log that grows past its size also moves
// along, so in a long start <name>.1.log can hold that start's own first
// lines. As the main log opens, the numbered files past the count are
// removed, for every log, so a lower count leaves no old files behind.
//
// The files are opened here by a file sink of the library's own, which moves
// them along the way the rotating file sink of spdlog, the library CommonLibF4
// logs through, would. spdlog's file sinks take the path in the Windows code
// page, so a Documents folder with letters outside it, such as Cyrillic on a
// Western Windows, would get no log. This sink opens the file by the path as
// Windows gives it, which holds any letter, and every path a log prints reads
// as Shown below says.
//
// The main log opens here and not through F4SE::Init. Its rotation option
// builds the sink without catching, and the sink throws when an old file
// cannot move, for example while another program holds it open. Inside
// F4SE::Init, which is noexcept, that would end the game at startup. Here a
// file that cannot move loses only the start before: the log starts empty,
// with a WARN, and the older numbered files stay. A file that cannot be
// written, such as a read only one, moves to <name>.old.log and an empty one
// starts.
namespace hxef::Log
{
	// 1 megabyte, for the sizes in Options.
	inline constexpr std::size_t MB = 1024 * 1024;

	// Opens <name>.log in Documents\My Games\<save folder>\F4SE\<name>, a
	// folder of its own beside the other plugins' logs, at Options::logSize,
	// and makes it the log every REX line goes to. The trace logs open beside
	// it. Run calls it right after F4SE::Init, which names the save folder.
	void OpenMain() noexcept;

	// The file sink for 1 log, keeping the starts before. It falls back as
	// the top of this file says, with a WARN, and throws when the last
	// fallback fails too, for example while another program holds the file
	// open. A log of the plugin's own beside the main log goes in
	// Options::otherLogs, so its numbered files past the count are removed
	// too.
	[[nodiscard]] spdlog::sink_ptr OpenFile(const std::filesystem::path& a_path, std::size_t a_maxSize);

	// Where the main log is being written, asked of the logger OpenMain made,
	// or empty while there is none.
	[[nodiscard]] std::filesystem::path MainFile();

	// The main log's file name, "CSFT.log", for a line that names it.
	[[nodiscard]] std::string MainName();

	// a_path as the logs print it, from My Games on, so a log a player posts
	// never names their Windows user. In UTF-8, as every log line is written.
	// Never throws, unlike path::string, which throws on a letter outside the
	// Windows code page.
	[[nodiscard]] std::string Shown(const std::filesystem::path& a_path);

	// The milliseconds since a_start, for a line that says how long a piece
	// of work took. Each caller prints it as it likes.
	[[nodiscard]] inline double MsSince(std::chrono::steady_clock::time_point a_start)
	{
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a_start).count();
	}

	// A warning written only the first time a_said is handed over, so a fault
	// met at every frame or every load is said once. Any thread.
	template <class... T>
	void WarnOnce(std::atomic<bool>& a_said, std::format_string<T...> a_fmt, T&&... a_args)
	{
		if (!a_said.exchange(true)) {
			REX::WARN("{:s}", std::format(a_fmt, std::forward<T>(a_args)...));
		}
	}
}
