#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

// A record's scripts as its plugin file writes them in VMAD, with every
// property's value and its type byte, read without the script VM and
// without a bind: what a placed copy or a record holds before any save
// loads, so a Bool is told from a form (Placed.h hands the chunk over).
//
// The layout, as xEdit 4.1.5f reads it: a uint16 version and object format,
// then the scripts behind a uint16 count. A script is its name behind a
// uint16 length, a flag byte and its properties behind a uint16 count. A
// property is a name, a type byte, a flag byte and the value. An object is
// 2 unused bytes, an int16 alias and the form ID in object format 2, the
// form ID first in format 1. A struct is its members behind a uint32 count,
// each a name, a type and a flag byte and the value. An array is its
// element's type plus 10 behind a uint32 count. Type 6, Variable, is read as
// a struct, as xEdit does. A quest adds its fragment script and its aliases'
// scripts after its own, a dialogue line, a scene, a package, a terminal and
// a perk their fragment script.
namespace hxef::Vmad
{
	// A property's type byte.
	enum class Type : std::uint8_t
	{
		kNone = 0,
		kObject = 1,
		kString = 2,
		kInt = 3,
		kFloat = 4,
		kBool = 5,
		kVariable = 6,
		kStruct = 7,
		kObjectArray = 11,
		kStringArray = 12,
		kIntArray = 13,
		kFloatArray = 14,
		kBoolArray = 15,
		kVariableArray = 16,
		kStructArray = 17,
	};

	// 1 object a property holds: the form ID as the file writes it, which
	// the reader maps, and the alias of a quest, -1 for none.
	struct Object
	{
		std::uint32_t form = 0;
		std::int16_t  alias = -1;

		constexpr bool operator==(const Object&) const = default;
	};

	// 1 property with its value. A number, a Bool or a text sits in its own
	// field. Every object it holds, also in an array or a struct, is in
	// objects. An array or a struct gives its count of elements or members.
	struct Property
	{
		std::string_view    name;
		Type                type = Type::kNone;
		std::int32_t        number = 0;
		float               real = 0.0F;
		bool                truth = false;
		std::string_view    text;
		std::uint32_t       count = 0;
		std::vector<Object> objects;
	};

	struct Script
	{
		std::string_view      name;
		std::vector<Property> properties;
	};

	// Where the scripts were found.
	enum class From : std::uint8_t
	{
		kRecord,    // the record's own scripts
		kFragment,  // a quest's, dialogue line's or scene's fragment script
		kAlias,     // a script on 1 of a quest's aliases
	};

	struct Found
	{
		Script        script;
		From          from = From::kRecord;
		std::int32_t  alias = -1;  // the alias's ID, for kAlias
	};

	// What a VMAD gave. whole is false when the bytes ran out or held a type
	// the layout has no such value for, and then scripts holds what came
	// before.
	struct Read
	{
		std::vector<Found> scripts;
		bool               whole = true;
	};

	// What else a record's VMAD holds after its own scripts.
	enum class Tail : std::uint8_t
	{
		kNone,      // any record but those below
		kQuest,     // QUST: the fragment script, the stage fragments, the aliases' scripts
		kFragment,  // INFO, SCEN, PACK: a flag byte, then the fragment script
		kTerminal,  // TERM, PERK: the fragment script, with no flag byte before it
	};

	namespace detail
	{
		class Bytes
		{
		public:
			constexpr explicit Bytes(std::string_view a_data) :
				_data(a_data)
			{}

			[[nodiscard]] constexpr bool Ok() const { return _ok; }
			[[nodiscard]] constexpr bool End() const { return _at >= _data.size(); }

			template <class T>
			constexpr T Take()
			{
				if (!_ok || _data.size() - _at < sizeof(T)) {
					_ok = false;
					return T{};
				}
				std::uint64_t value = 0;
				for (std::size_t i = 0; i < sizeof(T); i++) {
					value |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(_data[_at + i])) << (8 * i);
				}
				_at += sizeof(T);
				if constexpr (std::is_same_v<T, float>) {
					return std::bit_cast<float>(static_cast<std::uint32_t>(value));
				} else {
					return static_cast<T>(value);
				}
			}

			// A text behind its uint16 length.
			constexpr std::string_view Text()
			{
				const auto size = Take<std::uint16_t>();
				if (!_ok || _data.size() - _at < size) {
					_ok = false;
					return {};
				}
				const auto text = _data.substr(_at, size);
				_at += size;
				return text;
			}

			constexpr void Fail() { _ok = false; }

		private:
			std::string_view _data;
			std::size_t      _at = 0;
			bool             _ok = true;
		};

		constexpr Object TakeObject(Bytes& a_bytes, std::int16_t a_format)
		{
			Object object;
			if (a_format == 1) {
				object.form = a_bytes.Take<std::uint32_t>();
				object.alias = a_bytes.Take<std::int16_t>();
				(void)a_bytes.Take<std::uint16_t>();
			} else {
				(void)a_bytes.Take<std::uint16_t>();
				object.alias = a_bytes.Take<std::int16_t>();
				object.form = a_bytes.Take<std::uint32_t>();
			}
			return object;
		}

		constexpr void TakeValue(Bytes& a_bytes, std::int16_t a_format, std::uint8_t a_type, Property& a_into, bool a_top);

		// A struct's members, each a name, a type, a flag byte and its value.
		// Every object of them goes into a_into.
		constexpr void TakeStruct(Bytes& a_bytes, std::int16_t a_format, Property& a_into, bool a_top)
		{
			const auto members = a_bytes.Take<std::uint32_t>();
			if (a_top) {
				a_into.count = members;
			}
			for (std::uint32_t i = 0; i < members && a_bytes.Ok(); i++) {
				(void)a_bytes.Text();
				const auto type = a_bytes.Take<std::uint8_t>();
				(void)a_bytes.Take<std::uint8_t>();
				TakeValue(a_bytes, a_format, type, a_into, false);
			}
		}

		// 1 value of a_type. Only the property's own value, a_top, fills its
		// number, Bool or text, every object goes into a_into.objects.
		constexpr void TakeValue(Bytes& a_bytes, std::int16_t a_format, std::uint8_t a_type, Property& a_into, bool a_top)
		{
			switch (a_type) {
			case 0:
				break;
			case 1:
				a_into.objects.push_back(TakeObject(a_bytes, a_format));
				break;
			case 2:
				{
					const auto text = a_bytes.Text();
					if (a_top) {
						a_into.text = text;
					}
					break;
				}
			case 3:
				{
					const auto number = a_bytes.Take<std::int32_t>();
					if (a_top) {
						a_into.number = number;
					}
					break;
				}
			case 4:
				{
					const auto real = a_bytes.Take<float>();
					if (a_top) {
						a_into.real = real;
					}
					break;
				}
			case 5:
				{
					const auto truth = a_bytes.Take<std::uint8_t>() != 0;
					if (a_top) {
						a_into.truth = truth;
					}
					break;
				}
			case 6:
			case 7:
				TakeStruct(a_bytes, a_format, a_into, a_top);
				break;
			case 11:
			case 12:
			case 13:
			case 14:
			case 15:
			case 16:
			case 17:
				{
					const auto elements = a_bytes.Take<std::uint32_t>();
					if (a_top) {
						a_into.count = elements;
					}
					for (std::uint32_t i = 0; i < elements && a_bytes.Ok(); i++) {
						TakeValue(a_bytes, a_format, static_cast<std::uint8_t>(a_type - 10), a_into, false);
					}
					break;
				}
			default:
				a_bytes.Fail();
				break;
			}
		}

		// A script's flag byte and properties, after its name.
		constexpr Script TakeScriptRest(Bytes& a_bytes, std::int16_t a_format, std::string_view a_name)
		{
			Script script{ a_name, {} };
			(void)a_bytes.Take<std::uint8_t>();
			const auto count = a_bytes.Take<std::uint16_t>();
			for (std::uint16_t i = 0; i < count && a_bytes.Ok(); i++) {
				Property property;
				property.name = a_bytes.Text();
				const auto type = a_bytes.Take<std::uint8_t>();
				property.type = static_cast<Type>(type);
				(void)a_bytes.Take<std::uint8_t>();
				TakeValue(a_bytes, a_format, type, property, true);
				if (a_bytes.Ok()) {
					script.properties.push_back(std::move(property));
				}
			}
			return script;
		}

		// a_count scripts behind their names.
		constexpr void TakeScripts(Bytes& a_bytes, std::int16_t a_format, std::uint16_t a_count, From a_from, std::int32_t a_alias, Read& a_into)
		{
			for (std::uint16_t i = 0; i < a_count && a_bytes.Ok(); i++) {
				const auto name = a_bytes.Text();
				auto       script = TakeScriptRest(a_bytes, a_format, name);
				if (a_bytes.Ok()) {
					a_into.scripts.push_back({ std::move(script), a_from, a_alias });
				}
			}
		}

		// The fragment script, its flag byte and properties only when it has
		// a name.
		constexpr void TakeFragmentScript(Bytes& a_bytes, std::int16_t a_format, Read& a_into)
		{
			const auto name = a_bytes.Text();
			if (!a_bytes.Ok() || name.empty()) {
				return;
			}
			auto script = TakeScriptRest(a_bytes, a_format, name);
			if (a_bytes.Ok()) {
				a_into.scripts.push_back({ std::move(script), From::kFragment, -1 });
			}
		}
	}

	// Every script of a VMAD chunk, a_tail saying what follows the record's
	// own scripts.
	[[nodiscard]] constexpr Read Scripts(std::string_view a_vmad, Tail a_tail = Tail::kNone)
	{
		Read          read;
		detail::Bytes bytes{ a_vmad };
		(void)bytes.Take<std::int16_t>();
		const auto format = bytes.Take<std::int16_t>();
		detail::TakeScripts(bytes, format, bytes.Take<std::uint16_t>(), From::kRecord, -1, read);
		if (bytes.Ok() && a_tail != Tail::kNone && !bytes.End()) {
			(void)bytes.Take<std::int8_t>();
			if (a_tail == Tail::kQuest) {
				const auto fragments = bytes.Take<std::uint16_t>();
				detail::TakeFragmentScript(bytes, format, read);
				// Each stage fragment: stage, a short, the log entry, a byte,
				// the script's name and the function's.
				for (std::uint16_t i = 0; i < fragments && bytes.Ok(); i++) {
					(void)bytes.Take<std::uint16_t>();
					(void)bytes.Take<std::int16_t>();
					(void)bytes.Take<std::int32_t>();
					(void)bytes.Take<std::int8_t>();
					(void)bytes.Text();
					(void)bytes.Text();
				}
				// Each alias: an object naming it, a version, an object
				// format and its scripts.
				const auto aliases = bytes.Take<std::uint16_t>();
				for (std::uint16_t i = 0; i < aliases && bytes.Ok(); i++) {
					const auto alias = detail::TakeObject(bytes, format);
					(void)bytes.Take<std::int16_t>();
					const auto aliasFormat = bytes.Take<std::int16_t>();
					detail::TakeScripts(bytes, aliasFormat, bytes.Take<std::uint16_t>(), From::kAlias, alias.alias, read);
				}
			} else if (a_tail == Tail::kTerminal) {
				detail::TakeFragmentScript(bytes, format, read);
			} else {
				// The flag byte, then the fragment script.
				(void)bytes.Take<std::uint8_t>();
				detail::TakeFragmentScript(bytes, format, read);
			}
		}
		read.whole = bytes.Ok();
		return read;
	}

	// The checks, on VMAD bytes written by hand while compiling: 1 script
	// with an object, a Bool, an int array and a struct holding an object,
	// in object format 2.
	namespace detail::check
	{
		using namespace std::literals;

		inline constexpr auto ONE =
			"\x06\x00\x02\x00\x01\x00"            // version 6, format 2, 1 script
			"\x04\x00Test\x00\x04\x00"           // "Test", flags, 4 properties
			"\x01\x00P\x01\x01"                  // "P" object
			"\x00\x00\xFF\xFF\x04\x03\x02\x01"   // unused, alias -1, form 01020304
			"\x01\x00" "B\x05\x01\x01"          // "B" Bool true
			"\x01\x00N\x0D\x01\x02\x00\x00\x00"  // "N" int array of 2
			"\x07\x00\x00\x00\x09\x00\x00\x00"   //   7, 9
			"\x01\x00S\x07\x01\x01\x00\x00\x00"  // "S" struct of 1 member
			"\x01\x00M\x01\x01"                  //   "M" object
			"\x00\x00\x02\x00\x11\x22\x33\x00"sv;  //   alias 2, form 00332211

		constexpr bool Holds()
		{
			const auto read = Scripts(ONE);
			if (!read.whole || read.scripts.size() != 1) {
				return false;
			}
			const auto& script = read.scripts[0].script;
			const auto& p = script.properties;
			return script.name == "Test" && p.size() == 4 && p[0].type == Type::kObject && p[0].objects == std::vector<Object>{ { 0x01020304, -1 } } &&
			       p[1].type == Type::kBool && p[1].truth && p[1].objects.empty() && p[2].type == Type::kIntArray && p[2].count == 2 &&
			       p[2].objects.empty() && p[3].type == Type::kStruct && p[3].count == 1 && p[3].objects == std::vector<Object>{ { 0x00332211, 2 } };
		}

		// A chunk cut short keeps what came before and says it is not whole.
		constexpr bool Cut()
		{
			const auto read = Scripts(ONE.substr(0, ONE.size() - 3));
			return !read.whole && read.scripts.empty();
		}

		// A terminal's or a perk's VMAD: no script of its own, a version
		// byte, then the fragment script with 1 object.
		inline constexpr auto TERMINAL =
			"\x06\x00\x02\x00\x00\x00"           // version 6, format 2, 0 scripts
			"\x02"                               // the fragment part's version
			"\x04\x00Term\x00\x01\x00"           // "Term", flags, 1 property
			"\x01\x00P\x01\x01"                  // "P" object
			"\x00\x00\xFF\xFF\x04\x03\x02\x01"sv;  // unused, alias -1, form 01020304

		constexpr bool Terminal()
		{
			const auto read = Scripts(TERMINAL, Tail::kTerminal);
			return read.whole && read.scripts.size() == 1 && read.scripts[0].from == From::kFragment && read.scripts[0].script.name == "Term" &&
			       read.scripts[0].script.properties.size() == 1 &&
			       read.scripts[0].script.properties[0].objects == std::vector<Object>{ { 0x01020304, -1 } };
		}

		static_assert(Holds());
		static_assert(Cut());
		static_assert(Terminal());
	}
}
