#pragma once

#include "hxef/Parts.h"
#include "hxef/Patch/Patch.h"

#include <cstddef>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The grey rows of the plugin's pages and how tall one may be. Private to
// this folder.
namespace hxef::Mcm
{
	// MCM draws a noTint text entry white, so this colour shows as is.
	// The tag quotes it with " as MCM's own html does.
	inline constexpr std::string_view GREY = "#808080";

	// a_escaped, html already, as the text of a grey row. Nothing stays
	// nothing, so an empty row stays empty.
	[[nodiscard]] inline std::string Grey(std::string_view a_escaped)
	{
		return a_escaped.empty() ? std::string{} : std::format("<font color=\"{:s}\">{:s}</font>", GREY, a_escaped);
	}

	// In Notes.cpp: what the hidden switches of the page's grey rows and of
	// Hides() say, and what those grey rows read. a_id is iSaves:Free,
	// iSaves:Note, iSaveHealth:Note, parts:Note or an id of Hides for Shows,
	// and iSaves.note, iSaveHealth.note, parts.note or parts.help for Note.
	// Nothing for any other id.
	[[nodiscard]] std::optional<bool>        Shows(std::string_view a_id);
	[[nodiscard]] std::optional<std::string> Note(std::string_view a_id);

	// A piece a grey line names as left to an owner.
	struct Left
	{
		Piece        piece;
		Patch::Owner owner;

		bool operator==(const Left&) const = default;
	};

	// A block's note and what its part lines name, of the lines it shows.
	struct Block
	{
		std::vector<std::string> lines;
		std::vector<Left>        left;
	};

	// A block's note, in Notes.cpp, the list on the plugin's main page, and
	// whether parts are off with no mod having any of them, only this game
	// version, in TopList.cpp.
	[[nodiscard]] Block                    BlockOf(const SettingLink& a_lead);
	[[nodiscard]] std::vector<std::string> TopLines();
	[[nodiscard]] bool                     OnlyGameVersion();

	// In Fit.cpp. LinesOf, the lines a_line takes on the page in the player's
	// language, and Capped, a_lines cut to fit. a_shorter builds line a_line
	// again in a_room lines or fewer, or nothing where it has no such form.
	using Shorter = std::function<std::optional<std::string>(std::size_t a_line, std::size_t a_room)>;

	struct Kept
	{
		std::vector<std::string> lines;
		std::size_t              whole = 0;  // how many of the first lines are kept as they were
	};

	[[nodiscard]] std::size_t LinesOf(std::string_view a_line);
	[[nodiscard]] Kept        Capped(std::vector<std::string> a_lines, const Shorter& a_shorter = {});
}
