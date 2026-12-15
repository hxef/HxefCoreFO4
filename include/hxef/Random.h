#pragma once

#include "hxef/Hash.h"

#include <cstdint>
#include <string_view>

// The roll helper: a number u from 0 up to but never 1, the same for the
// same key on OG and AE, in every build and every load order, and the count
// a stack of n becomes at an amount of A percent, floor(n x A / 100 + u). So
// at 50 a stack of 10 gives 5, a single item stays when u is 0.5 or more,
// and at 200 a single item becomes 2. The count never falls when A rises,
// since u stays.
//
// A key is the fixed 64 bit FNV-1a of Hash.h over bytes a tool can write out
// again: a tag of what is keyed, the seed as 8 bytes, then each form as its
// plugin file's name in lower case ASCII and its ID inside that file as 4
// bytes, and each number as 4 bytes, little end first, 1 byte 0x1F after
// each piece. Never a load order index, so the same ref gets the same u on
// every load, on a reload of an older save and in another load order.
namespace hxef::Random
{
	// u from a key: the key's top 53 bits as a fraction of 2 to the 53, so
	// every value is a double and none reaches 1.
	[[nodiscard]] constexpr double Fraction(std::uint64_t a_key) noexcept
	{
		return static_cast<double>(a_key >> 11) / 9007199254740992.0;
	}

	// The most a written count may be.
	inline constexpr std::uint32_t MOST = 65535;

	// floor(a_count x a_percent / 100 + u), with u the fraction of a_key,
	// at most MOST. In whole numbers, so no float rounding moves an edge:
	// the hundredths left after the whole part add 1 when u x 100 reaches
	// 100 less them.
	[[nodiscard]] constexpr std::uint32_t Count(std::uint32_t a_count, std::uint32_t a_percent, std::uint64_t a_key) noexcept
	{
		const auto scaled = static_cast<std::uint64_t>(a_count) * a_percent;
		const auto whole = scaled / 100;
		const auto left = scaled % 100;
		const auto top = a_key >> 11;  // u x 2 to the 53
		const auto carry = top * 100 >= (100 - left) << 53 ? 1 : 0;
		const auto count = whole + carry;
		return count > MOST ? MOST : static_cast<std::uint32_t>(count);
	}

	// A key built piece by piece:
	//
	//   const auto key = Random::Key{ "loose", seed }.Form("Some.esm", 0x000ABC).Value();
	class Key
	{
	public:
		constexpr Key(std::string_view a_tag, std::uint64_t a_seed) noexcept
		{
			Text(a_tag);
			Bytes(a_seed, 8);
		}

		// A form by its plugin file's name and its ID inside that file.
		constexpr Key& Form(std::string_view a_file, std::uint32_t a_local) noexcept
		{
			for (const auto letter : a_file) {
				const auto byte = static_cast<std::uint8_t>(letter);
				Byte(byte >= 'A' && byte <= 'Z' ? static_cast<std::uint8_t>(byte + ('a' - 'A')) : byte);
			}
			Byte(SEPARATOR);
			Bytes(a_local, 4);
			return *this;
		}

		// A whole number, such as a line's index in its record.
		constexpr Key& Number(std::uint32_t a_value) noexcept
		{
			Bytes(a_value, 4);
			return *this;
		}

		[[nodiscard]] constexpr std::uint64_t Value() const noexcept { return _hash; }

	private:
		static constexpr std::uint8_t SEPARATOR = 0x1F;

		constexpr void Byte(std::uint8_t a_byte) noexcept
		{
			_hash ^= a_byte;
			_hash *= Hash::FNV_PRIME;
		}

		constexpr void Text(std::string_view a_text) noexcept
		{
			for (const auto letter : a_text) {
				Byte(static_cast<std::uint8_t>(letter));
			}
			Byte(SEPARATOR);
		}

		constexpr void Bytes(std::uint64_t a_value, int a_size) noexcept
		{
			for (int i = 0; i < a_size; i++) {
				Byte(static_cast<std::uint8_t>(a_value >> (8 * i)));
			}
			Byte(SEPARATOR);
		}

		std::uint64_t _hash = Hash::FNV_START;
	};

	// The 3 keys of a loot plugin's roll, each from the seed of the
	// playthrough.

	// An item lying outside containers: the ref.
	[[nodiscard]] constexpr std::uint64_t LooseKey(std::uint64_t a_seed, std::string_view a_refFile, std::uint32_t a_ref) noexcept
	{
		return Key{ "loose", a_seed }.Form(a_refFile, a_ref).Value();
	}

	// A roll: the holder ref, the root list, the line's index in the record
	// and the result's index in the result array. Never the kind the roll
	// gave, which moves with vanilla's own draw.
	[[nodiscard]] constexpr std::uint64_t RollKey(std::uint64_t a_seed, std::string_view a_holderFile, std::uint32_t a_holder,
		std::string_view a_rootFile, std::uint32_t a_root, std::uint32_t a_line, std::uint32_t a_result) noexcept
	{
		return Key{ "roll", a_seed }.Form(a_holderFile, a_holder).Form(a_rootFile, a_root).Number(a_line).Number(a_result).Value();
	}

	// A stack an actor carries as it dies: the actor ref and the stack's
	// kind.
	[[nodiscard]] constexpr std::uint64_t DeathKey(std::uint64_t a_seed, std::string_view a_actorFile, std::uint32_t a_actor,
		std::string_view a_kindFile, std::uint32_t a_kind) noexcept
	{
		return Key{ "death", a_seed }.Form(a_actorFile, a_actor).Form(a_kindFile, a_kind).Value();
	}

	// The checks. The keys' values were written out by a python run of the
	// same bytes, so a tool can redo any key.
	namespace detail::check
	{
		constexpr std::uint64_t HALF = std::uint64_t{ 1 } << 63;  // u 0.5
		constexpr std::uint64_t TOP = ~std::uint64_t{ 0 };        // u just under 1

		static_assert(Fraction(0) == 0.0 && Fraction(HALF) == 0.5 && Fraction(TOP) < 1.0);
		static_assert(Count(10, 50, 0) == 5 && Count(10, 50, TOP) == 5);
		static_assert(Count(1, 50, HALF) == 1 && Count(1, 50, HALF - (std::uint64_t{ 1 } << 11)) == 0);
		static_assert(Count(1, 200, 0) == 2 && Count(1, 200, TOP) == 2);
		static_assert(Count(3, 33, 0) == 0 && Count(3, 33, TOP) == 1);   // 0.99 and u
		static_assert(Count(1, 0, TOP) == 0 && Count(7, 100, TOP) == 7);
		static_assert(Count(65535, 1000, 0) == MOST && Count(40000, 1000, TOP) == MOST);
		// The count never falls when the amount rises.
		static_assert(Count(9, 55, HALF) <= Count(9, 60, HALF) && Count(9, 60, HALF) <= Count(9, 65, HALF));
		// The file's name counts in lower case, so Some.esm and some.esm
		// give 1 key.
		static_assert(LooseKey(42, "Some.esm", 0x000ABC) == LooseKey(42, "some.esm", 0x000ABC));
		static_assert(LooseKey(42, "Some.esm", 0x000ABC) != LooseKey(43, "Some.esm", 0x000ABC));
		static_assert(RollKey(1, "A.esp", 2, "B.esp", 3, 0, 1) != RollKey(1, "A.esp", 2, "B.esp", 3, 1, 0));
		static_assert(LooseKey(42, "Some.esm", 0x000ABC) == 0x457264064A245E78);
		static_assert(RollKey(42, "Some.esm", 0x000ABC, "Other.esp", 0x000DEF, 1, 2) == 0xE02B23BB3DEB73CA);
		static_assert(DeathKey(42, "Some.esm", 0x000ABC, "Some.esm", 0x000DEF) == 0x36AA3B9C1B5893D3);
	}
}
