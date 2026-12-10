#include "hxef/Papyrus.h"

namespace hxef::Papyrus
{
	RE::BSTSmartPointer<RE::BSScript::IVirtualMachine> Vm()
	{
		const auto* game = RE::GameVM::GetSingleton();
		return game ? game->GetVM() : nullptr;
	}

	std::optional<float> NumberOf(const RE::BSScript::Variable& a_value)
	{
		if (a_value.is<float>()) {
			return RE::BSScript::get<float>(a_value);
		}
		if (a_value.is<std::int32_t>()) {
			return static_cast<float>(RE::BSScript::get<std::int32_t>(a_value));
		}
		return std::nullopt;
	}

	std::optional<float> NumberOf(const RE::BSScript::Object& a_script, const char* a_name)
	{
		const auto* value = a_script.GetProperty(a_name);
		return value ? NumberOf(*value) : std::nullopt;
	}
}
