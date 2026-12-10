#include "hxef/Text.h"

// Text::SideLines for a plugin that defines none: no sentence. Alone in its
// file, so the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Text::SideLine> hxef::Text::SideLines()
{
	return {};
}
