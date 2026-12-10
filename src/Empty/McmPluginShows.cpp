#include "hxef/Mcm.h"

// Mcm::PluginShows for a plugin that defines none: every id left to the
// library. Alone in its file, so the linker takes it only then, see
// ARCHITECTURE.md.
std::optional<bool> hxef::Mcm::PluginShows(std::string_view)
{
	return std::nullopt;
}
