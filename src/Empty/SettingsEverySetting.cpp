#include "hxef/Settings.h"

// Settings::EverySetting for a plugin that defines none: no setting. Alone in
// its file, so the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Settings::Setting> hxef::Settings::EverySetting()
{
	return {};
}
