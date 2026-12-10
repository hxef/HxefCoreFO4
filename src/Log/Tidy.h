#pragma once

#include <cstddef>
#include <filesystem>
#include <format>
#include <string>

// Removing the numbered files past the count each log keeps, as the main log
// opens. Private to this folder.
namespace hxef::Log
{
	// <name>.log, <name>.1.log and so on, by the number of starts back.
	[[nodiscard]] inline std::filesystem::path Numbered(const std::filesystem::path& a_path, std::size_t a_back)
	{
		if (a_back == 0) {
			return a_path;
		}
		auto numbered = a_path;
		numbered.replace_extension(std::format(L".{:d}", a_back) + a_path.extension().native());
		return numbered;
	}

	// Removes the numbered files past the a_kept earlier starts each log
	// keeps, such as <name>.3.log to <name>.10.log and <name>.trace.3.log to
	// <name>.trace.10.log at 2 kept. Only the main log a_main, the other logs
	// of Options::otherLogs and the trace logs beside it, nothing else in its
	// folder. How many it removed, with
	// the first file it could not in a_failed.
	std::size_t Tidy(const std::filesystem::path& a_main, std::size_t a_kept, std::string& a_failed);
}
