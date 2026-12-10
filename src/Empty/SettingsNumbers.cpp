#include "hxef/Settings.h"

#include <variant>
#include <vector>

// Settings::Numbers for a plugin that defines none: the numbers of
// EverySetting, in its order, none when it is empty. Alone in its file, so the
// linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Settings::Number> hxef::Settings::Numbers()
{
	static const auto numbers = [] {
		std::vector<Number> all;
		for (const auto& setting : EverySetting()) {
			if (auto* const* whole = std::get_if<Live<std::int32_t>*>(&setting)) {
				all.emplace_back(*whole);
			} else if (auto* const* real = std::get_if<Live<float>*>(&setting)) {
				all.emplace_back(*real);
			}
		}
		return all;
	}();
	return numbers;
}
