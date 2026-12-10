#include "hxef/Text.h"

// Text::MenuRows for a plugin that defines none: no option. Alone in its file,
// so the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Text::MenuRow> hxef::Text::MenuRows()
{
	return {};
}
