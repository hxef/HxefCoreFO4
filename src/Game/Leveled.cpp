#include "hxef/Leveled.h"

#include <array>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace hxef::Leveled
{
	// chanceGlobal +0x08 and keywordChances +0x10 are the same on OG, read
	// in OG's record Load of each leveled list type.
	const RE::TESGlobal* ChanceGlobal(const RE::TESLevItem& a_list)
	{
		return a_list.chanceGlobal;
	}

	bool Gated(const RE::TESLevItem& a_list)
	{
		return a_list.chanceGlobal != nullptr;
	}

	bool Filtered(const RE::TESLevItem& a_list)
	{
		return a_list.keywordChances && !a_list.keywordChances->empty();
	}

	// The checks, on a small made up load order while compiling: each node is
	// a list with up to 3 entries, a leaf below 100 and a list at 100 and above
	// (node 100 + i). They prove a list read once a walk, a loop and a chain
	// past DEEPEST cut, a list left out, and a fold that reads each list once
	// and adds a list named twice twice.
	namespace detail::check
	{
		struct Node
		{
			int entries[3];
		};

		// 0: root, leaf 1, list 1, list 2. 1: list 3, leaf 2. 2: list 3.
		// 3: leaf 4. 4: a loop, list 4, leaf 5. 5: list 6, leaf 9.
		// 6: leaf 7. 7 to 77: a chain 7 > 8 > ... > 77, leaf 3 at its end.
		constexpr auto NODES = [] {
			std::array<Node, 78> nodes{};
			nodes[0] = { { 1, 101, 102 } };
			nodes[1] = { { 103, 2, 0 } };
			nodes[2] = { { 103, 0, 0 } };
			nodes[3] = { { 4, 0, 0 } };
			nodes[4] = { { 104, 5, 0 } };
			nodes[5] = { { 106, 9, 0 } };
			nodes[6] = { { 7, 0, 0 } };
			for (int i = 7; i < 77; i++) {
				nodes[i] = { { 100 + i + 1, 0, 0 } };
			}
			nodes[77] = { { 3, 0, 0 } };
			return nodes;
		}();

		struct Entries
		{
			template <class Each>
			constexpr void operator()(const Node& a_node, Each&& a_each) const
			{
				for (const auto entry : a_node.entries) {
					if (entry >= 100) {
						a_each(entry, &NODES[static_cast<std::size_t>(entry - 100)]);
					} else if (entry > 0) {
						a_each(entry, nullptr);
					}
				}
			}
		};

		// The leaves a walk from a_root visits, added up as 1 number with a
		// digit each, and how it ended. a_skip is a node the walk leaves out.
		constexpr std::pair<int, Leveled::Walked> WalkOf(std::size_t a_root, int a_skip = -1)
		{
			int seen = 0;
			auto visit = [&](int a_leaf, std::span<const Node* const>) { seen = seen * 10 + a_leaf; };
			auto enter = [&](const Node& a_node, std::span<const Node* const>) {
				return a_skip < 0 || &a_node != &NODES[static_cast<std::size_t>(a_skip)];
			};
			const Entries entries;
			const auto walked = Walker<Node, Entries, decltype(visit), decltype(enter)>{ entries, visit, enter }.Run(NODES[a_root]);
			return { seen, walked };
		}

		// The sum of the leaves, every list added each time it is named, and
		// how many leaves the fold read.
		constexpr std::pair<int, int> FoldOf(std::size_t a_root, Leveled::Walked a_expect)
		{
			int reads = 0;
			auto leaf = [&](int& a_sum, int a_leaf) {
				a_sum += a_leaf;
				reads++;
			};
			auto nested = [](int& a_sum, const int& a_inner, int) { a_sum += a_inner; };
			auto close = [](int&, const Node&) {};
			auto enter = [](const Node&) { return true; };
			struct Steps
			{
				decltype(leaf)& leaf;
				decltype(nested)& nested;
				decltype(close)& close;
				decltype(enter)& enter;
			} steps{ leaf, nested, close, enter };
			struct Memo
			{
				std::vector<std::pair<const Node*, std::pair<int, bool>>> rows;

				constexpr const std::pair<int, bool>* Find(const Node* a_node) const
				{
					const auto found = std::ranges::find(rows, a_node, &decltype(rows)::value_type::first);
					return found != rows.end() ? &found->second : nullptr;
				}

				constexpr const int& Keep(const Node* a_node, int&& a_value, bool a_cut)
				{
					return rows.emplace_back(a_node, std::pair{ a_value, a_cut }).second.first;
				}
			} memo;
			const Entries entries;
			const int none = 0;
			const auto result = Folder<Node, int, Entries, Steps, Memo>{ entries, steps, memo, none }.Of(NODES[a_root]);
			return { result.walked == a_expect ? result.value : -1, reads };
		}

		// List 3 is named by list 1 and list 2 and read once: 1, 4, 2.
		static_assert(WalkOf(0) == std::pair{ 142, Leveled::Walked::kWhole });
		// A list that holds itself is cut and its own leaf still counts.
		static_assert(WalkOf(4) == std::pair{ 5, Leveled::Walked::kCut });
		// A chain past DEEPEST is cut before its leaf.
		static_assert(WalkOf(7) == std::pair{ 0, Leveled::Walked::kCut });
		// A list left out gives nothing, the rest counts: list 6 skipped, 9.
		static_assert(WalkOf(5, 6) == std::pair{ 9, Leveled::Walked::kWhole });
		// Folded, list 3 counts twice (1 + 4 + 2 + 4) and is read once.
		static_assert(FoldOf(0, Leveled::Walked::kWhole) == std::pair{ 11, 3 });
		static_assert(FoldOf(4, Leveled::Walked::kCut) == std::pair{ 5, 1 });
		static_assert(FoldOf(7, Leveled::Walked::kCut) == std::pair{ 0, 0 });
	}
}
