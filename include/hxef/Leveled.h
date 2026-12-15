#pragma once

#include <RE/Fallout.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

// Leveled item lists read down to what they give, as the plugins and DLL mods
// made them: a list inside a list is followed, and an entry a script's AddForm
// put in, which a save brings back, is left out. A list that holds itself, or
// a chain deeper than DEEPEST, is a branch that cannot finish. The walk leaves
// that branch out, says so, and never hangs the loading screen.
//
// 2 ways to read them:
//   Walk   every entry that is no list, with the lists that lead to it, each
//          list once a walk. For a question about 1 root, such as which of its
//          lists a rule must leave alone.
//   Fold   what each list gives, worked out once a list and kept, so a reading
//          over thousands of roots reads each list once in all. For a measure
//          over the whole load order, such as what a weapon list is worth.
// Both read the load order as it stands, so they belong to a feature's Load.
namespace hxef::Leveled
{
	// How deep a walk follows lists inside lists. No real chain comes near it.
	inline constexpr std::size_t DEEPEST = 64;

	// How a walk or a fold ended.
	enum class Walked : std::uint8_t
	{
		kWhole,  // every list under the root was read to its end
		kCut,    // a list holds itself on the way, or a chain passes DEEPEST, and that branch was left out
	};

	// The lists that lead to an entry: the root first, the list that holds the
	// entry last.
	using Path = std::span<const RE::TESLevItem* const>;

	namespace detail
	{
		// The walk, over any kind of list, so the checks in src/Game/Leveled.cpp
		// can run it on a small made up load order while compiling.
		// a_entries(list, each) hands every entry of list to each(entry,
		// nested), nested being the list the entry is, or nullptr.
		template <class List, class Entries, class Visit, class Enter>
		class Walker
		{
		public:
			constexpr Walker(const Entries& a_entries, Visit& a_visit, Enter& a_enter) :
				_entries(a_entries),
				_visit(a_visit),
				_enter(a_enter)
			{}

			constexpr Walked Run(const List& a_root)
			{
				Step(a_root);
				return _cut ? Walked::kCut : Walked::kWhole;
			}

		private:
			constexpr void Step(const List& a_list)
			{
				_path.push_back(&a_list);
				_done.push_back(&a_list);
				_entries(a_list, [this](const auto& a_entry, const List* a_nested) {
					const std::span<const List* const> path{ _path };
					if (!a_nested) {
						_visit(a_entry, path);
						return;
					}
					// A list already on the path is a loop, and a chain past
					// DEEPEST is no real list: both are cut. A list read
					// before by another path is not read again.
					if (std::ranges::find(_path, a_nested) != _path.end() || _path.size() >= DEEPEST) {
						_cut = true;
						return;
					}
					if (std::ranges::find(_done, a_nested) == _done.end() && _enter(*a_nested, path)) {
						Step(*a_nested);
					}
				});
				_path.pop_back();
			}

			const Entries& _entries;
			Visit& _visit;
			Enter& _enter;
			std::vector<const List*> _path;
			// Every list read so far. A walk reads tens of lists, so a vector
			// is quicker than a hash set and runs while compiling.
			std::vector<const List*> _done;
			bool _cut = false;
		};

		// The fold, over any kind of list and any store of answers, for the
		// same checks. a_steps holds leaf(T&, entry), nested(T&, const T&,
		// entry), close(T&, list) and enter(list), see Fold. a_memo holds
		// Find(list) for a kept answer and its cut mark, and Keep(list, T,
		// cut).
		template <class List, class T, class Entries, class Steps, class Memo>
		class Folder
		{
		public:
			struct Result
			{
				const T& value;
				Walked walked;
			};

			constexpr Folder(const Entries& a_entries, const Steps& a_steps, Memo& a_memo, const T& a_none) :
				_entries(a_entries),
				_steps(a_steps),
				_memo(a_memo),
				_none(a_none)
			{}

			constexpr Result Of(const List& a_list)
			{
				// Every list is kept after its first fold, whole or cut, which
				// keeps the fold linear. Not keeping a cut answer would fold a
				// bad list again for every path into it, and a chain where each
				// list names the next twice would take 2 to the power of its
				// length.
				if (const auto* kept = _memo.Find(&a_list)) {
					return { kept->first, kept->second ? Walked::kCut : Walked::kWhole };
				}
				// A list that holds itself, and a chain too deep to be real,
				// cannot finish. Neither is kept, since neither is folded yet.
				if (_open.size() >= DEEPEST || std::ranges::find(_open, &a_list) != _open.end()) {
					return { _none, Walked::kCut };
				}
				_open.push_back(&a_list);
				T value{};
				bool cut = false;
				_entries(a_list, [&](const auto& a_entry, const List* a_nested) {
					if (!a_nested) {
						_steps.leaf(value, a_entry);
						return;
					}
					if (!Wanted(*a_nested)) {
						return;
					}
					const auto inner = Of(*a_nested);
					_steps.nested(value, inner.value, a_entry);
					cut = cut || inner.walked == Walked::kCut;
				});
				if (Given(_steps.close)) {
					_steps.close(value, a_list);
				}
				_open.pop_back();
				const auto& kept = _memo.Keep(&a_list, std::move(value), cut);
				return { kept, cut ? Walked::kCut : Walked::kWhole };
			}

		private:
			// An empty std::function is a step left out. Any other callable is
			// a step given.
			template <class F>
			static constexpr bool Given(const F& a_step)
			{
				if constexpr (requires { a_step.target_type(); }) {
					return static_cast<bool>(a_step);
				} else {
					return true;
				}
			}

			constexpr bool Wanted(const List& a_list) const
			{
				return !Given(_steps.enter) || _steps.enter(a_list);
			}

			const Entries& _entries;
			const Steps& _steps;
			Memo& _memo;
			const T& _none;
			std::vector<const List*> _open;
		};

		// The entries of a game list as the walk and the fold read them.
		struct GameEntries
		{
			template <class Each>
			void operator()(const RE::TESLevItem& a_list, Each&& a_each) const
			{
				const auto count = static_cast<std::size_t>(a_list.baseListCount);
				for (std::size_t i = 0; a_list.leveledLists && i < count; i++) {
					const auto& entry = a_list.leveledLists[i];
					if (!entry.form || a_list.IsScriptAdded(&entry)) {
						continue;
					}
					const auto* nested = entry.form->GetFormType() == RE::ENUM_FORM_ID::kLVLI ?
					                         static_cast<const RE::TESLevItem*>(entry.form) :
					                         nullptr;
					a_each(entry, nested);
				}
			}
		};
	}

	// Walks a_root. a_visit(entry, path) gets every entry that is no list,
	// a_enter(list, path) is asked before a list inside a list is followed,
	// for a caller that leaves some lists out, such as the gated ones. A list
	// is read once a walk, by the first path that reaches it, so a question
	// about every path to an entry asks Fold instead.
	template <class Visit, class Enter>
	Walked Walk(const RE::TESLevItem& a_root, Visit&& a_visit, Enter&& a_enter)
	{
		const detail::GameEntries entries;
		return detail::Walker<RE::TESLevItem, detail::GameEntries, Visit, Enter>{ entries, a_visit, a_enter }.Run(a_root);
	}

	// Walks a_root into every list under it.
	template <class Visit>
	Walked Walk(const RE::TESLevItem& a_root, Visit&& a_visit)
	{
		auto every = [](const RE::TESLevItem&, Path) { return true; };
		return Walk(a_root, std::forward<Visit>(a_visit), every);
	}

	// What every list gives, as a T, folded once a list and kept for the
	// fold's life. Make 1 Fold for 1 reading of the load order and let it go
	// before the forms do.
	//
	//   Leveled::Fold<float> worth{ { .leaf = AddWorth, .nested = AddNested } };
	//   const auto [value, walked] = worth.Of(*list);
	template <class T>
	class Fold
	{
	public:
		struct Steps
		{
			// Adds 1 entry that is no list to the list's T.
			std::function<void(T&, const RE::LEVELED_OBJECT&)> leaf;

			// Adds what a list inside the list gives. A list named twice is
			// added twice, as vanilla can roll it twice.
			std::function<void(T&, const T&, const RE::LEVELED_OBJECT&)> nested;

			// Finishes a list's T once every entry is in, such as an average
			// that depends on whether the list gives all its entries at once,
			// see UseAll. Optional.
			std::function<void(T&, const RE::TESLevItem&)> close{};

			// Whether a list inside a list is followed at all. A list left out
			// adds nothing. Optional, every list is followed without it.
			std::function<bool(const RE::TESLevItem&)> enter{};
		};

		// What a list gives, and whether every list under it was read to the
		// end. A loop or a chain past DEEPEST adds nothing, and every list
		// above it reads as cut. The value lives as long as the Fold.
		struct Result
		{
			const T& value;
			Walked walked;
		};

		explicit Fold(Steps a_steps) :
			_steps(std::move(a_steps))
		{}

		[[nodiscard]] Result Of(const RE::TESLevItem& a_list)
		{
			const auto result = detail::Folder<RE::TESLevItem, T, detail::GameEntries, Steps, Memo>{ _entries, _steps, _memo, _none }.Of(a_list);
			return { result.value, result.walked };
		}

	private:
		// Every list folded so far, with its cut mark. An unordered_map keeps
		// a kept answer in place while others are added.
		struct Memo
		{
			std::unordered_map<const RE::TESLevItem*, std::pair<T, bool>> kept;

			const std::pair<T, bool>* Find(const RE::TESLevItem* a_list) const
			{
				const auto found = kept.find(a_list);
				return found != kept.end() ? &found->second : nullptr;
			}

			const T& Keep(const RE::TESLevItem* a_list, T&& a_value, bool a_cut)
			{
				return kept.insert_or_assign(a_list, std::pair{ std::move(a_value), a_cut }).first->second.first;
			}
		};

		detail::GameEntries _entries;
		Steps _steps;
		Memo _memo;
		T _none{};
	};

	// Whether a_list gives every entry at or below the level at once, as a
	// faction's whole suit, read from the list's flags. Any other list picks 1.
	[[nodiscard]] inline bool UseAll(const RE::TESLevItem& a_list) noexcept
	{
		return a_list.llFlags.all(RE::TESLeveledList::Flag::kUseAll);
	}

	// The global a_list's chance none follows, or nullptr for a list with a
	// number of its own. Read at +0x08 of the list on OG and 1.11.240 alike.
	[[nodiscard]] const RE::TESGlobal* ChanceGlobal(const RE::TESLevItem& a_list);

	// Whether a_list's chance none follows a global, which a quest or a script
	// can change, so a rule that changes what the list gives must leave it
	// alone. A global flagged Constant counts too: a caller that must tell it
	// apart reads the global's form flags.
	[[nodiscard]] bool Gated(const RE::TESLevItem& a_list);

	// Whether a_list carries filter keywords (its LLKC, at +0x10 of the list
	// on both games), which give an entry only to a weapon or armor that
	// carries the keyword.
	[[nodiscard]] bool Filtered(const RE::TESLevItem& a_list);
}
