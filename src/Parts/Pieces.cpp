#include "hxef/Parts.h"

#include <algorithm>
#include <span>

// Whether a list of pieces holds a whole part. What each piece needs, and the
// part it belongs to, is the plugin's PieceRows, and which place is which
// piece its PiecesAt.
namespace hxef
{
	bool Whole(Part a_part, std::span<const Piece> a_pieces)
	{
		return std::ranges::all_of(PieceRows(), [&](const PieceRow& a_row) {
			return !ShownIn(a_row.piece, a_part) || std::ranges::find(a_pieces, a_row.piece) != a_pieces.end();
		});
	}
}
