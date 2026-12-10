#include "hxef/Text.h"

// Text::MenuSections for a plugin that defines none: no section title. Alone in
// its file, so the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Text::Section> hxef::Text::MenuSections()
{
	return {};
}
