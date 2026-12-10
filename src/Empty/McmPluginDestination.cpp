#include "hxef/Mcm.h"

// Mcm::PluginDestination for a plugin that defines none: every change in the
// custom ini. Alone in its file, so the linker takes it only then, see
// ARCHITECTURE.md.
std::optional<hxef::Mcm::Destination> hxef::Mcm::PluginDestination(std::string_view, std::string_view, std::string_view)
{
	return std::nullopt;
}
