#pragma once

#include <cstdint>
#include <string_view>

// A fixed hash, the same on OG and AE, in every build and in every language:
// the 64 bit FNV-1a over a text's bytes as they are, so a UTF-8 text in its
// own case, with no locale call, or over whole numbers 1 at a time. Never
// std::hash, whose value may change with a rebuild. For what must give the
// same number every time, such as a loot seed typed as a word or the key of a
// ref.
namespace hxef::Hash
{
	// FNV-1a's start and its prime, for 64 bits.
	inline constexpr std::uint64_t FNV_START = 0xCBF29CE484222325;
	inline constexpr std::uint64_t FNV_PRIME = 0x100000001B3;

	// a_bytes hashed on from a_hash, so a key of several texts is hashed
	// 1 text after the other: Fnv1a(b, Fnv1a(a)).
	[[nodiscard]] constexpr std::uint64_t Fnv1a(std::string_view a_bytes, std::uint64_t a_hash = FNV_START) noexcept
	{
		for (const auto byte : a_bytes) {
			a_hash ^= static_cast<std::uint8_t>(byte);
			a_hash *= FNV_PRIME;
		}
		return a_hash;
	}

	// a_value mixed in whole on from a_hash, 1 step of FNV-1a over a number
	// in place of 1 byte, so a key of several numbers, such as an item's
	// count and condition, is hashed 1 number after the other with no byte
	// order to choose: Mix(b, Mix(a)). A float goes in as its bits,
	// std::bit_cast<std::uint32_t>. For a key read in 1 game session, never
	// for one kept in a file, since it is no byte hash a reader can redo.
	[[nodiscard]] constexpr std::uint64_t Mix(std::uint64_t a_value, std::uint64_t a_hash = FNV_START) noexcept
	{
		return (a_hash ^ a_value) * FNV_PRIME;
	}

	// The check values of FNV-1a's own description and of hexef, whose low
	// 32 bits are 1161995073.
	static_assert(Fnv1a("") == FNV_START);
	static_assert(Fnv1a("a") == 0xAF63DC4C8601EC8C);
	static_assert(Fnv1a("hexef") == 4296175961088631617);
	static_assert(static_cast<std::uint32_t>(Fnv1a("hexef")) == 1161995073);
	static_assert(Fnv1a("ef", Fnv1a("hex")) == Fnv1a("hexef"));

	// Mix of a number below 256 is the byte step, so FNV-1a's check values
	// hold, 1 zero byte among them, and a number past 1 byte mixes in whole.
	static_assert(Mix(0x61) == Fnv1a("a"));
	static_assert(Mix('f', Mix('e', Mix('x', Mix('e', Mix('h'))))) == Fnv1a("hexef"));
	static_assert(Mix(0) == Fnv1a(std::string_view{ "\0", 1 }) && Mix(0) == 0xAF63BD4C8601B7DF);
	static_assert(Mix(0x100) != Mix(0x00, Mix(0x01)));
}
