#include "hxef/Settings.h"

// Settings::PluginFileName for a plugin that defines none: every file by
// FileName. Alone in its file, so the linker takes it only then, see
// ARCHITECTURE.md.
std::optional<std::string> hxef::Settings::PluginFileName(const std::filesystem::path&)
{
	return std::nullopt;
}
