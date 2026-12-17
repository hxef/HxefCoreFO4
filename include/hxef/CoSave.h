#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <type_traits>
#include <vector>

// The plugin's records in F4SE's co-save, the .f4se file beside each save.
// The plugin hands over its table of records once, and the library sets
// F4SE's 3 callbacks for it: at a save each record is asked for its bytes,
// before a load and at a new game each record drops what it holds, and at a
// load each record gets its own bytes back.
//
// F4SE runs a save as: its message before the save, the engine's save, which
// calls Save below, then its message after the save. A load runs as: the
// revert, the load (none for a save with no co-save), then the message after
// the load. Each runs on the thread that saves or loads, 1 step after the
// other. F4SE skips the data of a plugin that is gone, so an uninstall leaves
// every save as vanilla reads it.
//
// This is not hxef/Save.h, which reads what the game itself saves and when.
namespace hxef::CoSave
{
	// 1 record of the plugin's. type and the plugin's ID are 4 letters read
	// as 1 number, such as 'ADRN'. Any of the 3 calls may be null.
	struct Record
	{
		std::uint32_t type = 0;
		std::uint32_t version = 0;

		// At a save: appends the record's bytes to a_out, which comes in
		// empty. A record left with no bytes is not written, so a save that
		// has nothing to keep holds no trace of it.
		void (*save)(std::vector<std::byte>& a_out) = nullptr;

		// At a load: the version and the bytes of a record of this type the
		// co-save holds, once per such record. The record checks the version
		// and the size itself.
		// The record passes its form IDs through F4SE's ResolveFormID itself,
		// as the load order may differ from the save's.
		void (*load)(std::uint32_t a_version, std::span<const std::byte> a_data) = nullptr;

		// Before every load, and as the game goes back to a new game or the
		// main menu: drops what the last load gave.
		void (*revert)() = nullptr;
	};

	// The longest record a load reads, 16 MiB. A longer one is passed over
	// with 1 warning line, as a broken co-save would give.
	inline constexpr std::uint32_t MOST_BYTES = 16 * 1024 * 1024;

	// Hands a_records to F4SE under a_uniqueId. Once, from F4SE_PLUGIN_LOAD
	// after hxef::Run returned true, the only time F4SE takes it. The table is
	// copied. False when F4SE has no co-save, with no line, so the plugin
	// says in its own words what that costs. False with 1 error line when it
	// was called before or 2 records share a type.
	bool Register(std::uint32_t a_uniqueId, std::span<const Record> a_records);

	// Appends a_value's bytes to a_out, as the record writes them.
	template <class T>
		requires std::is_trivially_copyable_v<T>
	void Append(std::vector<std::byte>& a_out, const T& a_value)
	{
		const auto at = a_out.size();
		a_out.resize(at + sizeof(T));
		std::memcpy(a_out.data() + at, &a_value, sizeof(T));
	}

	// a_data read as 1 a_value, false with a_value untouched when the sizes
	// differ.
	template <class T>
		requires std::is_trivially_copyable_v<T>
	[[nodiscard]] bool ReadWhole(std::span<const std::byte> a_data, T& a_value)
	{
		if (a_data.size() != sizeof(T)) {
			return false;
		}
		std::memcpy(&a_value, a_data.data(), sizeof(T));
		return true;
	}
}
