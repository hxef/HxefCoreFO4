#include "Log/Tidy.h"

#include "hxef/Log.h"
#include "hxef/Plugin.h"

#include <system_error>
#include <utility>
#include <vector>

namespace hxef::Log
{
	namespace
	{
		// The highest number Tidy looks for, <name>.10.log.
		constexpr std::size_t HIGHEST_NUMBER = 10;

		// The main log, the plugin's other logs and every trace log it lists,
		// named beside the main log the way the trace logs open, see
		// TraceLog.cpp.
		std::vector<std::filesystem::path> Keeping(const std::filesystem::path& a_main)
		{
			std::vector<std::filesystem::path> files{ a_main };
			for (const auto other : Given().otherLogs) {
				auto file = a_main;
				file.replace_extension(std::filesystem::path{ other });
				files.push_back(std::move(file));
			}
			for (const auto& trace : Given().traceFiles) {
				auto file = a_main;
				file.replace_extension(std::filesystem::path{ trace.file });
				files.push_back(std::move(file));
			}
			return files;
		}
	}

	std::size_t Tidy(const std::filesystem::path& a_main, std::size_t a_kept, std::string& a_failed)
	{
		std::size_t removed = 0;
		for (const auto& file : Keeping(a_main)) {
			for (auto back = a_kept + 1; back <= HIGHEST_NUMBER; ++back) {
				const auto numbered = Numbered(file, back);
				std::error_code error;
				if (std::filesystem::remove(numbered, error)) {
					++removed;
				} else if (error && a_failed.empty()) {
					a_failed = std::format("{:s}: {:s}", Shown(numbered), error.message());
				}
			}
		}
		return removed;
	}
}
