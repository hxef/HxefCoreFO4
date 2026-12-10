#include "hxef/Parts.h"

// SettingLinks for a plugin that defines none: no setting works through a part.
// Alone in its file, so the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::SettingLink> hxef::SettingLinks()
{
	return {};
}
