#pragma once

#include "hxef/Settings.h"
#include "hxef/Text.h"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>

// Every part of the plugin another mod can take from it, by the name a player
// reads on the MCM page and in the main log, and the pieces of each part, the
// smallest thing a player could notice being off by itself. Each place the
// plugin patches belongs to 1 part: its row's own, see Feature::part, or the
// one its patch call names, see Patch/Patch.h. A piece is off when a place of
// it is off, or when a piece it needs is off. The main log and the MCM page
// name each piece that is off, "Manual and quick saves (quicksave key): off,
// left to A.dll."
//
// The library names only 0 of each enum, none. The plugin defines both enums
// in full in its own header, inside namespace hxef, with the same base type:
//
//     namespace hxef
//     {
//         enum class Part : std::uint8_t { kNone, kSaves, kAutosaves, kTrace, kTotal };
//     }
//
// Every part a mod can take comes first, from 1 on, then the parts no mod
// takes anything from, kTrace first, see TraceFrom. The plugin's Parts,
// PieceRows, PiecesAt and SettingLinks are its tables, in its own files.
namespace hxef
{
	enum class Part : std::uint8_t;
	enum class Piece : std::uint8_t;

	// No part, the default of a row that patches nothing, and no piece.
	inline constexpr Part  NO_PART{};
	inline constexpr Piece NO_PIECE{};

	// The most parts and pieces a plugin may have, for the sets the library
	// keeps of them. The plugin checks its kTotal against them.
	inline constexpr std::size_t MAX_PARTS = 64;
	inline constexpr std::size_t MAX_PIECES = 256;

	// -------------------------------------------------------------------
	// Parts
	// -------------------------------------------------------------------

	// One part, in the enum's order from 1 on. name is its name on the MCM
	// page and in the log, none from TraceFrom on. A part from TraceFrom on
	// but the first may say what its place's log line ends with, when it
	// does more than feed the trace logs, as a place that shows 2 messages of
	// its own: kept while the place is written, unwritten while it is not,
	// cut once a recheck cuts it. Empty takes the trace logs' sentence.
	struct PartRow
	{
		Part                     part;
		std::optional<Text::Key> name{};
		std::string_view         kept{};
		std::string_view         unwritten{};
		std::string_view         cut{};
	};

	// Defined by the plugin. 1 row per part from 1 to kTotal less 1, in the
	// enum's order, so a part's row is found by its place.
	[[nodiscard]] std::span<const PartRow> Parts();

	// The first part no mod takes anything from, the first row of Parts with
	// no name. Then how many parts there are with none counted,
	// Parts().size() + 1, for a walk over every part.
	[[nodiscard]] Part        TraceFrom();
	[[nodiscard]] std::size_t PartCount();

	// a_part's row, or nullptr for none.
	[[nodiscard]] const PartRow* RowOfPart(Part a_part);

	// Whether a_rows hold 1 row a part from 1 on, every named row before every
	// row with no name, and at least 1 row with no name, for a static_assert
	// on the plugin's table.
	[[nodiscard]] consteval bool PartsInOrder(std::span<const PartRow> a_rows)
	{
		bool traceFrom = false;
		for (std::size_t i = 0; i < a_rows.size(); i++) {
			if (static_cast<std::size_t>(a_rows[i].part) != i + 1) {
				return false;
			}
			if (!a_rows[i].name) {
				traceFrom = true;
			} else if (traceFrom) {
				return false;
			}
		}
		return traceFrom && a_rows.size() + 1 <= MAX_PARTS;
	}

	// -------------------------------------------------------------------
	// Pieces
	// -------------------------------------------------------------------

	// How the page names a piece.
	enum class Shown : std::uint8_t
	{
		kName,    // by its own name, after its part's: "Manual and quick saves (quicksave key)"
		kPart,    // by its part's name, as the only piece of the part a player sees
		kHidden,  // never in a part's line, only in a setting's sentence or as what another piece needs
	};

	// One piece, the part it belongs to and the pieces it needs. A part whose
	// pieces have names has 2 or more of them, any other part has exactly 1
	// piece shown by the part's name. alone marks a piece whose places each work
	// by themselves, so the plugin's change at one still works while another
	// mod has another. A piece of no part is a change no mod can take, which
	// is only ever what a setting always changes, see SettingLink.
	struct PieceRow
	{
		Piece                piece;
		Part                 part;
		Shown                shown;
		std::array<Piece, 3> needs{};  // NO_PIECE fills the rest. The first one that is off is named as the cause
		bool                 alone = false;
	};

	// Defined by the plugin. Every piece, NO_PIECE first, in the enum's order,
	// so a piece's row is found by its place.
	[[nodiscard]] std::span<const PieceRow> PieceRows();

	[[nodiscard]] inline const PieceRow& RowOfPiece(Piece a_piece)
	{
		return PieceRows()[static_cast<std::size_t>(a_piece)];
	}

	// Whether a_piece is a change no mod can take: a piece of no part.
	[[nodiscard]] inline bool Untakeable(Piece a_piece)
	{
		return a_piece != NO_PIECE && RowOfPiece(a_piece).part == NO_PART;
	}

	// Defined by the plugin, optional. The pieces a place is now, by the name
	// the place is patched with, "pause menu save". None for a place that only
	// feeds the trace logs, and none for a place whose loss alone changes
	// nothing a player sees.
	[[nodiscard]] std::span<const Piece> PiecesAt(std::string_view a_what);

	// One place by the name it is patched with, the pieces it is, and when
	// they count as off with it. A plugin's table of these answers its
	// PiecesAt through PiecesIn:
	//
	//     constexpr hxef::PlaceRow PLACES[]{ { "pause menu save", { kPauseMenu } } };
	//
	// A place that only feeds the trace logs has no row.
	struct PlaceRow
	{
		using Counts = bool (*)();

		std::string_view     what;
		std::array<Piece, 2> pieces{};  // NO_PIECE fills the rest
		Counts               counts{};  // the pieces count only while this answers true, nullptr for always
	};

	// The pieces of the place a_what in a_rows, none for a place with no row
	// or whose counts answers false now.
	[[nodiscard]] std::span<const Piece> PiecesIn(std::span<const PlaceRow> a_rows, std::string_view a_what);

	// Whether a_piece is a piece of a_part the page names.
	[[nodiscard]] inline bool ShownIn(Piece a_piece, Part a_part)
	{
		const auto& row = RowOfPiece(a_piece);
		return row.part == a_part && row.shown != Shown::kHidden;
	}

	// Whether a_pieces hold every piece of a_part the page names, so the part's
	// own name says it.
	[[nodiscard]] bool Whole(Part a_part, std::span<const Piece> a_pieces);

	// Whether a_rows hold 1 row a piece in the enum's order, NO_PIECE first.
	[[nodiscard]] consteval bool PiecesInOrder(std::span<const PieceRow> a_rows)
	{
		for (std::size_t i = 0; i < a_rows.size(); i++) {
			if (static_cast<std::size_t>(a_rows[i].piece) != i) {
				return false;
			}
		}
		return !a_rows.empty() && a_rows.size() <= MAX_PIECES;
	}

	// Whether every piece shown by a name of its own has 1 name in a_names,
	// the plugin's PieceNameRows, and no other piece has one.
	[[nodiscard]] consteval bool NamesOnce(std::span<const PieceRow> a_rows, std::span<const Text::PieceWords> a_names)
	{
		for (const auto& row : a_rows) {
			std::size_t count = 0;
			for (const auto& name : a_names) {
				count += name.piece == row.piece ? 1 : 0;
			}
			if (count != (row.shown == Shown::kName ? 1 : 0)) {
				return false;
			}
		}
		return true;
	}

	// Whether every place of a_rows has 1 row, each of its pieces belongs to
	// a part of a_pieces, the plugin's PieceRows, NO_PIECE only fills the end
	// and no piece comes twice, for a static_assert on the plugin's table.
	[[nodiscard]] consteval bool PlacesOnce(std::span<const PlaceRow> a_rows, std::span<const PieceRow> a_pieces)
	{
		for (std::size_t i = 0; i < a_rows.size(); i++) {
			const auto& pieces = a_rows[i].pieces;
			for (const auto piece : pieces) {
				const auto row = static_cast<std::size_t>(piece);
				if (piece != NO_PIECE && (row >= a_pieces.size() || a_pieces[row].part == NO_PART)) {
					return false;
				}
			}
			if ((pieces[0] == NO_PIECE && pieces[1] != NO_PIECE) || (pieces[1] != NO_PIECE && pieces[1] == pieces[0])) {
				return false;
			}
			for (std::size_t j = 0; j < i; j++) {
				if (a_rows[j].what == a_rows[i].what) {
					return false;
				}
			}
		}
		return true;
	}

	// Whether every piece needs only pieces above it, so 1 pass from the top
	// settles every piece, and NO_PIECE only fills the end of its list.
	[[nodiscard]] consteval bool NeedsAbove(std::span<const PieceRow> a_rows)
	{
		for (const auto& row : a_rows) {
			bool ended = false;
			for (const auto need : row.needs) {
				if (need == NO_PIECE) {
					ended = true;
				} else if (ended || static_cast<std::size_t>(need) >= static_cast<std::size_t>(row.piece)) {
					return false;
				}
			}
		}
		return true;
	}

	// Whether every part below a_traceFrom has 1 piece shown by the part's
	// name, or 2 or more with names of their own, and no piece belongs to a
	// part from a_traceFrom on.
	[[nodiscard]] consteval bool PartsShown(std::span<const PieceRow> a_rows, Part a_traceFrom)
	{
		const auto trace = static_cast<std::size_t>(a_traceFrom);
		for (std::size_t i = 1; i < trace; i++) {
			std::size_t named = 0;
			std::size_t whole = 0;
			for (const auto& row : a_rows) {
				if (static_cast<std::size_t>(row.part) == i) {
					named += row.shown == Shown::kName ? 1 : 0;
					whole += row.shown == Shown::kPart ? 1 : 0;
				}
			}
			if (!(whole == 1 && named == 0) && !(whole == 0 && named >= 2)) {
				return false;
			}
		}
		for (const auto& row : a_rows) {
			if (static_cast<std::size_t>(row.part) >= trace) {
				return false;
			}
		}
		return true;
	}

	// -------------------------------------------------------------------
	// What each setting works through
	// -------------------------------------------------------------------

	// What a setting works through, by piece, for the MCM page and the Settings
	// line. With every core piece off it does nothing. A side piece takes a piece
	// of it away. An exception is something the plugin changes about it, or a
	// text that tells of it, which only gets its part's line. always is what it
	// changes that no mod can take. A feature switch leads its own block on the
	// page, and so does a number with nothing above it. Any other setting sits
	// in the block of the setting named by under, a switch or a number that
	// leads, and config.json lays the page out the same way.
	struct SettingLink
	{
		const Settings::Named* setting;
		const Settings::Named* under;  // nullptr for a setting that leads its own block
		std::span<const Piece> core{};
		std::span<const Piece> side{};
		std::span<const Piece> exceptions{};
		Piece                  always{};  // NO_PIECE for none
	};

	// Defined by the plugin, optional. Every setting that works through a part,
	// in the ini's order.
	[[nodiscard]] std::span<const SettingLink> SettingLinks();

	// a_setting's row, or nullptr for one that works through no part.
	[[nodiscard]] const SettingLink* LinkOf(const Settings::Named& a_setting);

	// The parts a_link works through, by its core, side and exception pieces.
	[[nodiscard]] std::bitset<MAX_PARTS> PartsOf(const SettingLink& a_link);

	// The parts of a_link's core pieces alone.
	[[nodiscard]] std::bitset<MAX_PARTS> CoreParts(const SettingLink& a_link);

	// Whether every setting of a_links changes something, and no list of one
	// names NO_PIECE, a piece twice or a piece a_pieces gives no part, for a
	// static_assert on the plugin's tables. a_pieces are the plugin's
	// PieceRows, which Untakeable reads only at run time.
	[[nodiscard]] consteval bool LinksOnce(std::span<const SettingLink> a_links, std::span<const PieceRow> a_pieces)
	{
		for (const auto& link : a_links) {
			if (link.core.empty() && link.always == NO_PIECE) {
				return false;
			}
			for (const auto list : { link.core, link.side, link.exceptions }) {
				for (const auto piece : list) {
					const auto row = static_cast<std::size_t>(piece);
					if (piece == NO_PIECE || row >= a_pieces.size() || a_pieces[row].part == NO_PART) {
						return false;
					}
					for (const auto other : { link.core, link.side, link.exceptions }) {
						std::size_t count = 0;
						for (const auto named : other) {
							count += named == piece ? 1 : 0;
						}
						if (count != (other.data() == list.data() ? 1 : 0)) {
							return false;
						}
					}
				}
			}
		}
		return true;
	}

	// Every piece of Lists, in their order, for a setting's list made of
	// others: constexpr auto EVERY_SAVE = hxef::Joined<MANUAL, AUTOSAVES>().
	template <const auto&... Lists>
	[[nodiscard]] consteval auto Joined()
	{
		std::array<Piece, (std::size(Lists) + ...)> joined{};
		std::size_t                                 i = 0;
		for (const auto list : { std::span<const Piece>{ Lists }... }) {
			for (const auto piece : list) {
				joined[i++] = piece;
			}
		}
		return joined;
	}

	// Whether every under of a_links is a setting that leads its own block.
	[[nodiscard]] consteval bool UnderLeads(std::span<const SettingLink> a_links)
	{
		for (const auto& link : a_links) {
			if (!link.under) {
				continue;
			}
			bool found = false;
			for (const auto& lead : a_links) {
				found = found || (!lead.under && lead.setting == link.under);
			}
			if (!found) {
				return false;
			}
		}
		return true;
	}
}
