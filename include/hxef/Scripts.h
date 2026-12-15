#pragma once

#include <RE/Fallout.h>

#include <cstdint>
#include <optional>

// Reads and calls on vanilla's Papyrus scripts: the script VM, the script a
// form is bound to, a property or variable as a number, and a call with 1
// argument. Every read gives nothing where the script has no such thing, as
// a mod's script under a vanilla name may not. Named Scripts, not Papyrus,
// since a plugin may have a namespace Papyrus of its own for its script API.
namespace hxef::Scripts
{
	// The script VM, nothing without it.
	[[nodiscard]] RE::BSTSmartPointer<RE::BSScript::IVirtualMachine> Vm();

	// The object of the script a_script that a_form is bound to, as HC_Manager
	// to Hardcore:HC_ManagerScript, or none, as before the script has loaded
	// with the save. a_allowConst is the VM's own lookup flag, which the
	// caller keeps.
	template <class T>
	[[nodiscard]] RE::BSTSmartPointer<RE::BSScript::Object> BoundScript(RE::BSScript::IVirtualMachine& a_vm, const T& a_form,
		const char* a_script, bool a_allowConst)
	{
		const auto& policy = a_vm.GetObjectHandlePolicy();
		const auto  handle = policy.GetHandleForObject(RE::BSScript::GetVMTypeID<T>(), &a_form);
		RE::BSTSmartPointer<RE::BSScript::Object> object;
		if (handle == policy.EmptyHandle() || !a_vm.FindBoundObject(handle, a_script, a_allowConst, object, false)) {
			return {};
		}
		return object;
	}

	// An int or a float as a float, nothing for any other value.
	[[nodiscard]] std::optional<float> NumberOf(const RE::BSScript::Variable& a_value);

	// The property a_name of a_script as a float, an int counted as one.
	[[nodiscard]] std::optional<float> NumberOf(const RE::BSScript::Object& a_script, const char* a_name);

	// The property a_name of a_script as a T, float or std::int32_t, nothing
	// when it holds no T. A float read refuses an int, and an int read a float.
	template <class T>
	[[nodiscard]] std::optional<T> Property(const RE::BSScript::Object& a_script, const char* a_name)
	{
		const auto* value = a_script.GetProperty(a_name);
		if (!value || !value->is<T>()) {
			return std::nullopt;
		}
		return RE::BSScript::get<T>(*value);
	}

	// Has the VM call a_function of a_script with a_argument at its next
	// update, with no answer awaited. False when the VM refuses the call.
	template <class T>
	bool CallWith(RE::BSScript::IVirtualMachine& a_vm, const RE::BSTSmartPointer<RE::BSScript::Object>& a_script, const char* a_function,
		T a_argument)
	{
		const RE::BSScript::DispatchArguments arguments{ [a_argument](RE::BSScrapArray<RE::BSScript::Variable>& a_args) {
			a_args = RE::BSScrapArray<RE::BSScript::Variable>{ 1 };
			a_args[0] = a_argument;
			return true;
		} };
		return a_vm.DispatchMethodCall(a_script, a_function, arguments.get(), RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>{});
	}
}
