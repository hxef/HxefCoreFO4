#include "hxef/Text.h"

// Text::PiecePhrases for a plugin that defines none: no phrase. Alone in its
// file, so the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Text::PieceWords> hxef::Text::PiecePhrases()
{
	return {};
}
