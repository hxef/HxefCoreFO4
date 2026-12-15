#include "hxef/Quests.h"

#include "hxef/Vmad.h"

#include <algorithm>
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

		// The parameter types of vanilla's condition table that hold no form:
		// a text, a whole number and a float.
		constexpr std::int32_t NO_FORM_TYPES[]{ 0, 1, 2 };

		// Whether parameter a_which of condition function a_function can hold
		// a form. A condition's function indexes vanilla's script function
		// table, whose record names its parameters' types. A function or
		// parameter the table lacks counts as one, the safe side.
		bool TakesForm(std::uint16_t a_function, std::size_t a_which)
		{
			const auto functions = RE::SCRIPT_FUNCTION::GetScriptFunctions();
			if (a_function >= functions.size()) {
				return true;
			}
			const auto& function = functions[a_function];
			if (!function.parameters || a_which >= function.paramCount) {
				return false;
			}
			const auto type = function.parameters[a_which].paramType.underlying();
			return std::ranges::find(NO_FORM_TYPES, type) == std::end(NO_FORM_TYPES);
		}

		void Conditions(const Placed::Record& a_record, const Placed::Chunk& a_chunk, std::vector<Named>& a_into)
		{
			if (a_chunk.data.size() < PARAMETER_AT[1] + sizeof(std::uint32_t)) {
				return;
			}
			std::uint16_t function = 0;
			std::memcpy(&function, a_chunk.data.data() + FUNCTION_AT, sizeof(function));
			for (std::size_t which = 0; which < std::size(PARAMETER_AT); which++) {
				if (!TakesForm(function, which)) {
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
