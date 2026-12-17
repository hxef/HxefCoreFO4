#include "hxef/Quests.h"

#include "hxef/Vmad.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>

namespace hxef::Quests
{
	namespace
	{
		using Placed::Type;

		constexpr auto QUST = Type("QUST");
		constexpr auto DIAL = Type("DIAL");
		constexpr auto INFO = Type("INFO");
		constexpr auto SCEN = Type("SCEN");
		constexpr auto DLBR = Type("DLBR");

		// The chunks of a quest's alias: its start (a ref, a location or a
		// collection alias), its end, and the 3 that name a form.
		constexpr auto ALST = Type("ALST");
		constexpr auto ALLS = Type("ALLS");
		constexpr auto ALCS = Type("ALCS");
		constexpr auto ALED = Type("ALED");
		constexpr auto ALFR = Type("ALFR");
		constexpr auto ALCO = Type("ALCO");
		constexpr auto CNTO = Type("CNTO");
		constexpr auto CTDA = Type("CTDA");
		constexpr auto VMAD = Type("VMAD");

		// CTDA: the function's index at +0x08 as a uint16, the 2 parameters
		// at +0x0C and +0x10, 32 bytes in all.
		constexpr std::size_t FUNCTION_AT = 0x08;
		constexpr std::size_t PARAMETER_AT[]{ 0x0C, 0x10 };

		// The parameter types that hold no form, by vanilla's own table of
		// SCRIPT_PARAM_TYPE (AE 0x142F04540, OG 0x1437110E0), which the game
		// reads as it turns a condition's IDs into forms after the data load
		// (AE 0x14076AAE0, OG 0x14072D4A0): 8 bytes per type, "holds a form"
		// at +5, byte for byte the same on OG and AE. Every other type holds
		// a form, and so does a type past the table's 0x58, the safe side.
		constexpr std::uint8_t NO_FORM_TYPES[]{ 0x00, 0x01, 0x02, 0x08, 0x0A, 0x12, 0x16, 0x17, 0x1C, 0x20, 0x29, 0x2D, 0x2E, 0x2F, 0x36,
			0x3A, 0x3F, 0x42, 0x44, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4C, 0x51, 0x52, 0x53, 0x55, 0x57 };
		constexpr std::size_t  PARAMETER_TYPES = 0x58;
		constexpr auto         NO_FORM = [] {
			std::array<bool, PARAMETER_TYPES> table{};
			for (const auto type : NO_FORM_TYPES) {
				table[type] = true;
			}
			return table;
		}();
		static_assert(std::size(NO_FORM_TYPES) == 30);

		// GetVATSValue's 2nd parameter names a form only for these values of
		// its 1st, as the game's own check of it reads them.
		constexpr std::uint16_t GET_VATS_VALUE = 407;
		constexpr std::uint32_t VATS_FORM_VALUES[]{ 0, 1, 2, 3, 9, 10 };

		// Whether parameter a_which of condition function a_function can hold
		// a form, a_first being the 1st parameter's value. A condition's
		// function indexes vanilla's script function table, whose record names
		// its parameters' types. A function the table lacks counts as one, the
		// safe side, and a parameter past the function's count as none.
		bool TakesForm(std::uint16_t a_function, std::size_t a_which, std::uint32_t a_first)
		{
			if (a_function == GET_VATS_VALUE && a_which == 1) {
				return std::ranges::find(VATS_FORM_VALUES, a_first) != std::end(VATS_FORM_VALUES);
			}
			const auto functions = RE::SCRIPT_FUNCTION::GetScriptFunctions();
			if (a_function >= functions.size()) {
				return true;
			}
			const auto& function = functions[a_function];
			if (!function.parameters || a_which >= function.paramCount) {
				return false;
			}
			const auto type = static_cast<std::size_t>(function.parameters[a_which].paramType.underlying());
			return type >= PARAMETER_TYPES || !NO_FORM[type];
		}

		void Conditions(const Placed::Record& a_record, const Placed::Chunk& a_chunk, std::vector<Named>& a_into)
		{
			if (a_chunk.data.size() < PARAMETER_AT[1] + sizeof(std::uint32_t)) {
				return;
			}
			std::uint16_t function = 0;
			std::uint32_t first = 0;
			std::memcpy(&function, a_chunk.data.data() + FUNCTION_AT, sizeof(function));
			std::memcpy(&first, a_chunk.data.data() + PARAMETER_AT[0], sizeof(first));
			for (std::size_t which = 0; which < std::size(PARAMETER_AT); which++) {
				if (!TakesForm(function, which, first)) {
					continue;
				}
				if (const auto form = a_record.MappedAt(a_chunk, PARAMETER_AT[which]); form != 0) {
					a_into.push_back({ form, Field::kCondition });
				}
			}
		}

		void Scripts(const Placed::Record& a_record, const Placed::Chunk& a_chunk, Table& a_table, std::vector<Named>& a_into)
		{
			const auto type = a_record.Type();
			const auto tail = type == QUST ? Vmad::Tail::kQuest : type == INFO || type == SCEN ? Vmad::Tail::kFragment : Vmad::Tail::kNone;
			const auto read = Vmad::Scripts(a_chunk.data, tail);
			a_table.scripts++;
			a_table.cut += read.whole ? 0 : 1;
			for (const auto& found : read.scripts) {
				for (const auto& property : found.script.properties) {
					for (const auto& object : property.objects) {
						if (const auto form = a_record.Mapped(object.form); form != 0) {
							a_into.push_back({ form, Field::kScript });
						}
					}
				}
			}
		}

		void Read(Placed::Record& a_record, Table& a_table)
		{
			const auto type = a_record.Type();
			a_table.quests += type == QUST ? 1 : 0;
			a_table.topics += type == DIAL ? 1 : 0;
			a_table.lines += type == INFO ? 1 : 0;
			a_table.scenes += type == SCEN ? 1 : 0;
			a_table.branches += type == DLBR ? 1 : 0;
			if (a_record.Deleted()) {
				a_table.byRecord.erase(a_record.Id());
				return;
			}

			std::vector<Named> named;
			bool               inAlias = false;
			for (const auto& chunk : a_record.Chunks()) {
				if (chunk.type == ALST || chunk.type == ALLS || chunk.type == ALCS) {
					inAlias = true;
				} else if (chunk.type == ALED) {
					inAlias = false;
				} else if (chunk.type == ALFR && inAlias) {
					named.push_back({ a_record.MappedAt(chunk), Field::kForced });
				} else if (chunk.type == ALCO && inAlias) {
					named.push_back({ a_record.MappedAt(chunk), Field::kCreated });
				} else if (chunk.type == CNTO && inAlias) {
					named.push_back({ a_record.MappedAt(chunk), Field::kAliasItem });
				} else if (chunk.type == CTDA) {
					a_table.conditions++;
					Conditions(a_record, chunk, named);
				} else if (chunk.type == VMAD) {
					Scripts(a_record, chunk, a_table, named);
				}
			}
			std::erase_if(named, [](const Named& a_named) { return a_named.form == 0; });

			auto& kept = a_table.byRecord[a_record.Id()];
			if (!a_record.Partial()) {
				kept.clear();
			}
			kept.insert(kept.end(), named.begin(), named.end());
		}
	}

	std::vector<Named> Table::All() const
	{
		std::vector<Named> all;
		for (const auto& [record, named] : byRecord) {
			all.insert(all.end(), named.begin(), named.end());
		}
		std::ranges::sort(all, [](const Named& a_left, const Named& a_right) {
			return a_left.form != a_right.form ? a_left.form < a_right.form : a_left.field < a_right.field;
		});
		const auto [first, last] = std::ranges::unique(all);
		all.erase(first, last);
		return all;
	}

	Placed::Reader Reader(std::shared_ptr<Table> a_into)
	{
		return { { QUST, DIAL, INFO, SCEN, DLBR }, [table = std::move(a_into)](Placed::Record& a_record) { Read(a_record, *table); } };
	}
}
