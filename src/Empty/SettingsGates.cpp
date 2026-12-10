#include "hxef/Settings.h"

// Settings::Gates for a plugin that defines none: no gate. Alone in its file,
// so the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Settings::Gate> hxef::Settings::Gates()
{
	return {};
}
