#include "hxef/Forms.h"

#include <format>

namespace hxef::Forms
{
	namespace
	{
		// a_form's name by a_ref, empty for none.
		std::string_view NameOf(const RE::TESForm& a_form, RefName a_ref)
		{
			if (a_ref == RefName::kShown && a_form.IsActor()) {
				const char* shown = const_cast<RE::Actor&>(static_cast<const RE::Actor&>(a_form)).GetDisplayFullName();
				if (shown) {
					return shown;
				}
			}
			if (a_ref == RefName::kBase) {
				const auto* ref = a_form.As<RE::TESObjectREFR>();
				const auto* base = ref ? ref->GetObjectReference() : &a_form;
				return base ? RE::TESFullName::GetFullName(*base) : std::string_view{};
			}
			return RE::TESFullName::GetFullName(a_form);
		}
	}

	std::string Named(const RE::TESForm* a_form, Nameless a_nameless, RefName a_ref)
	{
		if (!a_form) {
			return "nobody";
		}
		const auto name = NameOf(*a_form, a_ref);
		if (!name.empty()) {
			return std::format("{:s} [{:08X}]", name, a_form->GetFormID());
		}
		return std::format("{:s}[{:08X}]", a_nameless == Nameless::kQuestion ? "? "sv : a_nameless == Nameless::kEmpty ? " "sv : ""sv, a_form->GetFormID());
	}
}
