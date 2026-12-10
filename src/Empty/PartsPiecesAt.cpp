#include "hxef/Parts.h"

// PiecesAt for a plugin that defines none: no piece. Alone in its file, so the
// linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Piece> hxef::PiecesAt(std::string_view)
{
	return {};
}
