#pragma once

#include "hxef/Placed.h"

#include <RE/Fallout.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

// The forms quests name, read from the plugin files in the walk of Placed.h,
// so no quest data is read from memory: what an alias forces, creates or is
// given, what a condition of a quest, an alias, an objective, a topic, a
// dialogue line, a scene or a branch names, and what their scripts' properties
// hold. The plugin decides what a named form means to it.
//
// Which copy counts: a later file's record replaces the earlier one, a
// deleted record removes it, and a record flagged Partial Form adds to the
// copy before it, as vanilla merges a DLC's quest into the master's.
namespace hxef::Quests
{
	// Where a record names a form.
	enum class Field : std::uint8_t
	{
		kForced,     // ALFR: the ref an alias is filled with
		kCreated,    // ALCO: the form an alias makes
		kAliasItem,  // CNTO: an item an alias is given
		kCondition,  // a CTDA parameter, unless vanilla's condition table types it as a text, a whole number or a float
		kScript,     // an object a script property holds, of the record's own scripts, its fragment script or its aliases' scripts
	};

	// 1 form a record names, by its load order ID.
	struct Named
	{
		RE::TESFormID form = 0;
		Field         field = Field::kScript;

		bool operator==(const Named&) const = default;
	};

	// What 1 walk read. Filled on the walk's thread, read after it.
	struct Table
	{
		// The forms each record names, the copy of the last file that has it.
		std::unordered_map<RE::TESFormID, std::vector<Named>> byRecord;

		// Records met by type, every file's copy counted.
		std::size_t quests = 0;
		std::size_t topics = 0;
		std::size_t lines = 0;
		std::size_t scenes = 0;
		std::size_t branches = 0;

		std::size_t conditions = 0;  // CTDA chunks met
		std::size_t scripts = 0;     // VMAD chunks met
		std::size_t cut = 0;         // VMAD chunks not read to their end, what came before kept

		// Every form named, once per form and field, sorted by form.
		[[nodiscard]] std::vector<Named> All() const;
	};

	// The reader of QUST, DIAL, INFO, SCEN and DLBR records for a
	// Placed::Walk, filling a_into.
	[[nodiscard]] Placed::Reader Reader(std::shared_ptr<Table> a_into);
}
