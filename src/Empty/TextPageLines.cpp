#include "hxef/Text.h"

// Text::PageLines for a plugin that defines none: no line. Alone in its file,
// so the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Text::PageLine> hxef::Text::PageLines()
{
	return {};
}
