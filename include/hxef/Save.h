#pragma once

#include <RE/Fallout.h>

#include <cstdint>
#include <utility>

// What the game saves and when, read as vanilla reads it: a save being
// applied, a game that records no change now, a mark a thread raises for a
// call, and a change recorded before it is written, so a save never misses a
// change the plugin made.
namespace hxef::Save
{
	// Sets a thread local while alive and puts back what it held, however the
	// call ends, so an inner call cannot clear an outer one's. A mark of any
	// kind, not only of saves, such as a console or restock mark. A mark left
	// up would change what every later call on that thread does for the rest of
	// the session.
	template <class T>
	class Scoped
	{
	public:
		Scoped(T& a_slot, T a_value) :
			_slot(a_slot), _was(std::exchange(a_slot, a_value))
		{}
		~Scoped() { _slot = _was; }

		Scoped(const Scoped&) = delete;
		Scoped(Scoped&&) = delete;
		Scoped& operator=(const Scoped&) = delete;
		Scoped& operator=(Scoped&&) = delete;

	private:
		T&      _slot;
		const T _was;
	};

	// Whether a save is being applied: vanilla's loading flag, up for a whole
	// load, or this thread's bit, up while a form the save holds is read in
	// play. What arrives then is what the save holds. Read live, 2 plain
	// reads.
	[[nodiscard]] bool Loading();

	// Whether the game records no change now, by its own flag or this
	// thread's bit, as while a new game sets up its world. A change written
	// then is not saved. With no save and load object the game records
	// nothing, so that counts too.
	[[nodiscard]] bool NotRecording();

	// Records a_changes on a_form first, and runs a_write only when the game
	// took the record, so a change is never kept for this session alone.
	// Whether it wrote.
	template <class Write>
	bool RecordThenWrite(RE::TESForm& a_form, std::uint32_t a_changes, Write&& a_write)
	{
		if (!a_form.AddChange(a_changes)) {
			return false;
		}
		std::forward<Write>(a_write)();
		return true;
	}

	// Records a_changes on a_form even while the game or this thread records
	// nothing, as vanilla does for the stock it gives a leveled container, so
	// a stock written then is kept. Vanilla skips it until the game first
	// idles, and so does this. False then, and for a temporary form, such as
	// the barter menu's copy of a container.
	bool RecordForced(RE::TESForm& a_form, std::uint32_t a_changes);
}
