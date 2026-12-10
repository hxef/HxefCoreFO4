#include "hxef/Mcm.h"

// Mcm::PluginValue for a plugin that defines none: every id left to the
// library. Alone in its file, so the linker takes it only then, see
// ARCHITECTURE.md.
std::optional<double> hxef::Mcm::PluginValue(std::string_view)
{
	return std::nullopt;
}
