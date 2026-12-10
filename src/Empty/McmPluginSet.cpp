#include "hxef/Mcm.h"

// Mcm::PluginSet for a plugin that defines none: every change left to the
// library. Alone in its file, so the linker takes it only then, see
// ARCHITECTURE.md.
std::optional<bool> hxef::Mcm::PluginSet(std::string_view, double&)
{
	return std::nullopt;
}
