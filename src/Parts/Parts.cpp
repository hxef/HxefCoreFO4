#include "hxef/Parts.h"

#include <algorithm>
#include <bitset>
#include <cstddef>
#include <span>
#include <string_view>

// What each setting works through. The MCM page reads it to say which
// settings do nothing, or which of their pieces are off, while another mod
// has a part, and the Settings line marks them the same way, so no setting
// needs code of its own for it.
//
// config.json lays out its blocks by under. A number moved in the plugin's
// SettingLinks moves there too.
namespace hxef
{
	std::span<const Piece> PiecesIn(std::span<const PlaceRow> a_rows, std::string_view a_what)
	{
		const auto it = std::ranges::find(a_rows, a_what, &PlaceRow::what);
		if (it == a_rows.end() || (it->counts && !it->counts())) {
			return {};
		}
		const auto count = std::ranges::find(it->pieces, NO_PIECE) - it->pieces.begin();
		return { it->pieces.data(), static_cast<std::size_t>(count) };
	}

	const SettingLink* LinkOf(const Settings::Named& a_setting)
	{
		const auto links = SettingLinks();
		const auto it = std::ranges::find(links, &a_setting, &SettingLink::setting);
		return it != links.end() ? &*it : nullptr;
	}

	std::bitset<MAX_PARTS> PartsOf(const SettingLink& a_link)
	{
		std::bitset<MAX_PARTS> parts;
		for (const auto list : { a_link.core, a_link.side, a_link.exceptions }) {
			for (const auto piece : list) {
				parts.set(static_cast<std::size_t>(RowOfPiece(piece).part));
			}
		}
		parts.reset(static_cast<std::size_t>(NO_PART));
		return parts;
	}

	std::bitset<MAX_PARTS> CoreParts(const SettingLink& a_link)
	{
		std::bitset<MAX_PARTS> parts;
		for (const auto piece : a_link.core) {
			parts.set(static_cast<std::size_t>(RowOfPiece(piece).part));
		}
		return parts;
	}

	// The plugin's Parts holds at least 1 row with no name, see PartsInOrder,
	// so the end is only a guard.
	Part TraceFrom()
	{
		const auto parts = Parts();
		const auto it = std::ranges::find_if(parts, [](const PartRow& a_row) { return !a_row.name; });
		return it != parts.end() ? it->part : static_cast<Part>(parts.size() + 1);
	}

	std::size_t PartCount()
	{
		return Parts().size() + 1;
	}

	// Row 0 of Parts is part 1, since part 0 is none.
	const PartRow* RowOfPart(Part a_part)
	{
		const auto parts = Parts();
		const auto i = static_cast<std::size_t>(a_part);
		return i >= 1 && i <= parts.size() ? &parts[i - 1] : nullptr;
	}
}
