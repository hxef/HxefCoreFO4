#pragma once

#include <RE/Fallout.h>
#include <F4SE/F4SE.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

// Forms: finding one, its ID and its extra data, and naming it in a log line.
// Plugin.h includes this file.
namespace hxef
{
	// The data handler, which the plugin reads the load order through. Set by
	// the library once game data has loaded. It outlives a full reset. The
	// player does not, so the player is asked for with
	// PlayerCharacter::GetSingleton every time.
	extern RE::TESDataHandler* g_dataHandler;

	// The form a_id of the plugin file a_file, such as Fallout4.esm, as a T,
	// or nullptr before game data has loaded or when the file has no such
	// form. A T other than TESForm takes only a form of exactly its type,
	// TESForm takes a form of any type. The caller warns in its own words,
	// since only it knows what a missing form costs, or calls
	// Forms::FormOrWarn.
	template <class T>
	[[nodiscard]] T* FormIn(RE::TESFormID a_id, std::string_view a_file)
	{
		if (!g_dataHandler) {
			return nullptr;
		}
		if constexpr (std::is_same_v<T, RE::TESForm>) {
			return g_dataHandler->LookupForm(a_id, a_file);
		} else {
			return g_dataHandler->LookupForm<T>(a_id, a_file);
		}
	}
}

namespace hxef::Forms
{
	// FormIn, with a warning in the main log when the form is missing:
	// "HC_Manager 00080E is missing from Fallout4.esm, so <a_cost>.", named by
	// a_editorId, a_cost without the full stop.
	template <class T>
	[[nodiscard]] T* FormOrWarn(RE::TESFormID a_id, std::string_view a_file, std::string_view a_editorId, std::string_view a_cost)
	{
		auto* form = FormIn<T>(a_id, a_file);
		if (!form) {
			REX::WARN("{:s} {:06X} is missing from {:s}, so {:s}.", a_editorId, a_id, a_file, a_cost);
		}
		return form;
	}

	// a_form's ID, 0 for none, for a log line.
	[[nodiscard]] inline RE::TESFormID IdOf(const RE::TESForm* a_form)
	{
		return a_form ? a_form->GetFormID() : 0;
	}

	// a_ref's extra data of type T, as its ExtraMapMarker, or nullptr for a
	// ref with no extra data list or none of that type.
	template <class T>
	[[nodiscard]] T* Extra(const RE::TESObjectREFR& a_ref)
	{
		return a_ref.extraList ? a_ref.extraList->GetByType<T>() : nullptr;
	}

	// The form vanilla's default object a_editorId names, as a T, such as
	// "WorkbenchScrappableKeyword" for a keyword. nullptr when there is no
	// such default object or it names no T.
	template <class T>
	[[nodiscard]] T* DefaultForm(const char* a_editorId)
	{
		auto* store = RE::TESForm::GetFormByEditorID<RE::BGSDefaultObject>(a_editorId);
		return store ? store->GetForm<T>() : nullptr;
	}

	// How Named writes a form with no name.
	enum class Nameless : std::uint8_t
	{
		kQuestion,  // "? [0001EED7]"
		kBare,      // "[0001EED7]"
		kEmpty,     // " [0001EED7]", the empty name written as it is, as "{:s} [{:08X}]" writes it
	};

	// Which name Named gives a reference.
	enum class RefName : std::uint8_t
	{
		kShown,  // an actor by the name the player sees, which a renamed or leveled actor need not share with its base
		kBase,   // a reference by its base's name
		kOwn,    // the form's own name, which a reference other than an actor seldom has
	};

	// A form in a log line, "Vault 111 Jumpsuit [0001EED7]", the name looked
	// up now. "nobody" for none.
	[[nodiscard]] std::string Named(const RE::TESForm* a_form, Nameless a_nameless = Nameless::kQuestion, RefName a_ref = RefName::kShown);
}
