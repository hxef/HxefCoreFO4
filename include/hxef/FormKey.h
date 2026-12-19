#pragma once

#include <RE/Fallout.h>

#include <string>

// A form's lasting name: the plugin file that adds the record and the ID inside
// it, "Fallout4.esm|00000F", as a line of an .ini list names it
// (ListFiles::Spelled).
// It is the same in every load order and on OG and 1.11.240, so a log line that
// names forms this way can be compared with another game's log or with what a
// tool read from the plugin files, key by key.
namespace hxef::FormKey
{
	// a_id's lasting name. A form the game made, whose ID starts with FF and
	// lasts 1 save, is "made|FF001A2B", and an ID of no plugin in the load
	// order "?|<the 8 digits>". Before the game data has loaded every ID is
	// the latter.
	[[nodiscard]] std::string Of(RE::TESFormID a_id);

	// a_form's lasting name, by its ID. "none" for nullptr.
	[[nodiscard]] std::string Of(const RE::TESForm* a_form);
}
