#include "hxef/Settings.h"

// Settings::SettingsLine for a plugin that defines none: the line of
// EverySetting. Alone in its file, so the linker takes it only then, see
// ARCHITECTURE.md.
std::string hxef::Settings::SettingsLine()
{
	return LineFrom(EverySetting());
}
