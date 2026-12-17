#pragma once

#include "hxef/Hash.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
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
//
// A run that is not kept, such as 1 fast travel, takes a seed from Seed and makes
// its draws from that seed's keys, see Seed below.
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

	// -----------------------------------------------------------------------
	// Draws of a run that is not kept, such as 1 fast travel
	// -----------------------------------------------------------------------
	//
	// A run takes 1 seed from Seed and makes its draw n as a key of Key, with
	// n counted from 1, through Spread and Fraction:
	//
	//   const auto u = Random::Fraction(Random::Spread(Random::Key{ "encounter", seed }.Number(n).Value()));
	//
	// No stream and no state, so the same seed gives the same draws again.

	// 64 bits for a seed, from 1 engine per thread seeded from the system the
	// first time that thread asks, so no thread waits for another. Never the
	// same on 2 game starts.
	[[nodiscard]] std::uint64_t Seed();

	// A key mixed so that each of its bits moves every bit of the result: the
	// last 3 steps of SplitMix64, with no state. FNV-1a mixes the last bytes of
	// a key poorly, and a draw's number is the last piece of its key, so
	// without this the draws of 1 seed follow each other. The keys of the loot
	// rolls above never go through it.
	[[nodiscard]] constexpr std::uint64_t Spread(std::uint64_t a_key) noexcept
	{
		auto z = a_key;
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EB;
		return z ^ (z >> 31);
	}

	// A whole number from 0 to a_count - 1 from u. u is under 1 and a_count
	// under 2 to the 32, so the product always rounds below a_count. 0 for a
	// count of 0.
	[[nodiscard]] constexpr std::uint32_t Below(double a_u, std::uint32_t a_count) noexcept
	{
		return static_cast<std::uint32_t>(a_u * a_count);
	}

	// Whether a chance of a_percent hits for u: 0 never does, 100 always does.
	[[nodiscard]] constexpr bool Chance(double a_u, std::uint32_t a_percent) noexcept
	{
		return Below(a_u, 100) < a_percent;
	}

	// The entry whose running sum of weights, up to and with it, is the first
	// above a_r. So weights 6, 3 and 1 give entry 0 for r 0 to 5, 1 for 6 to 8
	// and 2 for 9. a_weights.size() when a_r is the sum or more.
	[[nodiscard]] constexpr std::size_t PickAt(std::span<const std::uint32_t> a_weights, std::uint64_t a_r) noexcept
	{
		std::uint64_t sum = 0;
		for (std::size_t i = 0; i < a_weights.size(); i++) {
			sum += a_weights[i];
			if (sum > a_r) {
				return i;
			}
		}
		return a_weights.size();
	}

	// An entry picked by its weight for u, PickAt at Below(u, sum).
	// a_weights.size() when every weight is 0 or the sum reaches 2 to the 32.
	[[nodiscard]] constexpr std::size_t Pick(std::span<const std::uint32_t> a_weights, double a_u) noexcept
	{
		std::uint64_t sum = 0;
		for (const auto weight : a_weights) {
			sum += weight;
		}
		if (sum == 0 || sum > std::numeric_limits<std::uint32_t>::max()) {
			return a_weights.size();
		}
		return PickAt(a_weights, Below(a_u, static_cast<std::uint32_t>(sum)));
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

		// The keys of draws 1 to 3 of the seed 0, after Spread.
		static_assert(Spread(Key{ "encounter", 0 }.Number(1).Value()) == 0x66C11F1E3768F1D2);
		static_assert(Spread(Key{ "encounter", 0 }.Number(2).Value()) == 0xBA35032F387E7996);
		static_assert(Spread(Key{ "encounter", 0 }.Number(3).Value()) == 0x94D93361D72B0B8B);
		static_assert(Below(Fraction(TOP), 100) == 99 && Below(0.0, 100) == 0);
		constexpr std::array<std::uint32_t, 3> WEIGHTS{ 6, 3, 1 };
		static_assert(PickAt(WEIGHTS, 5) == 0 && PickAt(WEIGHTS, 6) == 1 && PickAt(WEIGHTS, 8) == 1 && PickAt(WEIGHTS, 9) == 2);
	}
}
