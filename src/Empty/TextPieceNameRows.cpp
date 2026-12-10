#include "hxef/Text.h"

// Text::PieceNameRows for a plugin that defines none: no piece name. Alone in
// its file, so the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Text::PieceWords> hxef::Text::PieceNameRows()
{
	return {};
}
