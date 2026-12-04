/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <IR/bpp.h>
#include <IR/entities/DataMember.h>
#include <IR/entities/Class.h>

#include <IR/entities/expressions/bpp/Supershell.h>
#include <IR/entities/expressions/bpp/ObjectReference.h>

#include "SystemMethod.h"

#include <error/InternalError.h>

namespace bpp::IR::Builtins {

bpp::CodeGen::CodeSegment SystemMethod::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	state->current_method = this;
	state->function_and_method_stack.push_back(this);

	bpp::CodeGen::CodeSegment result;

	result.add_pre_code(getAddress() + "() {\n");

	for (const auto [index, param] : getParameters()) {
		result.absorb_all_to_pre(param->generateCode(state, index));
	}

	switch (type) {
		case Type::NEW:
			result.egalitarian_merge(generateNewCode(state, false, std::nullopt, std::nullopt));
			break;
		case Type::COPY:
			result.egalitarian_merge(generateCopyCode(state));
			break;
		case Type::DELETE:
			result.egalitarian_merge(generateDeleteCode(state));
			break;
		default:
			throw bpp::ErrorHandling::InternalError("Unknown SystemMethod type");
	}

	result.add_post_code("}\n");

	state->current_method = nullptr;
	state->function_and_method_stack.pop_back();
	return result;
}

bpp::CodeGen::CodeSegment SystemMethod::generateNewCode(
	bpp::CodeGen::CodeGenState* state,
	bool inline_new,
	std::optional<std::string> comptime_writeout,
	std::optional<std::string> comptime_reqaddr
) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp_assert(type == Type::NEW, "System method type is not NEW");

	const auto* cls = getContainingClass();
	bpp_assert(cls != nullptr, "Containing class is null");

	// Verify: if !inline_new, comptime_writeout and comptime_reqaddr must NOT be provided (they are runtime parameters)
	// Providing them explicitly elevates them to compile-time parameters, which is only allowed if we're inlining __new
	bpp_assert(inline_new || (!comptime_writeout.has_value() && !comptime_reqaddr.has_value()), "If not inlining __new, comptime_writeout and comptime_reqaddr must not be provided");

	// Verify: if inline_new, EXACTLY ONE OF comptime_writeout or comptime_reqaddr must be provided (not both, not neither)
	bpp_assert(!inline_new || (comptime_writeout.has_value() != comptime_reqaddr.has_value()), "If inlining __new, exactly one of comptime_writeout or comptime_reqaddr must be provided (not both, not neither)");

	bpp::CodeGen::CodeSegment result;

	// __new takes 2 arguments: __writeOut and __reqAddr
	// If __reqAddr is provided, this acts as "placement new" (i.e., the object is created at the requested address)
	//    otherwise, a new address is generated at runtime
	// If __writeOut != 0, the new object's address is written to the variable named by __writeOut

	//std::string obj_address = comptime_reqaddr;
	//if (obj_address.empty()) obj_address = "${__reqAddr}"; // Fetch runtime __reqAddr parameter if not provided at compile-time
	std::string obj_address;
	if (!inline_new) {
		// 1. We're inside the actual __new method
		// Fetch the __reqAddr runtime parameter
		obj_address = "__reqAddr";
	} else if (comptime_reqaddr) {
		// 2. We're inlining __new at the call-site, and a compile-time requested address has been provided
		// Use that address directly
		obj_address = *comptime_reqaddr;
	} else if (comptime_writeout) {
		// 3. We're inlining __new at the call-site, and a compile-time write-out variable has been provided
		// Generate a new address at runtime
		// The following temporary will store the address until it's finalized and ready to be written out
		obj_address = "__ref" + std::to_string(state->get_new_temporary());
		result.add_pre_code(std::format("local {}\n", obj_address));
		result.add_post_code(std::format("unset {}\n", obj_address));
	}

	auto runtime_generate_address = [&obj_address]() {
		const std::string deref = "${" + obj_address + "}";
		const std::string result = std::format(
			"while : ; do\n"
			"printf -v {} '%s' bpp__$RANDOM$RANDOM$RANDOM$RANDOM\n"
			"[[ ! -v {}____vPointer ]] && break\n"
			"done\n",
			obj_address, deref
		);
		obj_address = deref;
		return result;
	};

	if (!inline_new) {
		// Code placed inside actual __new method, invoked at runtime
		// Should attempt to fetch __reqAddr and generate if not provided
		result.add_pre_code("if [[ -z \"${__reqAddr}\" ]]; then\n");
		result.add_pre_code(runtime_generate_address());
		result.add_pre_code("fi\n");
	} else if (comptime_writeout) {
		// We know:
		// 1. Code is being inlined at the call-site
		// 2. A writeout has been requested
		// 3. A particular address has NOT been requested (otherwise, the writeout would be redundant)
		// Generate address at runtime and prepare to store it in the variable named by comptime_writeout
		result.add_pre_code(runtime_generate_address());
	}

	if (inline_new) result.add_pre_code("local " + obj_address + "____vPointer\n");
	result.add_pre_code("printf -v \"" + obj_address + "____vPointer\" '%s' \"bpp__" + cls->getName() + "____vTable\"\n");

	for (const auto& dm : cls->getAllDatamembers()) {
		if (dm->isPrimitive()) {
			bpp::CodeGen::CodeSegment default_value_code;
			if (dm->getInitialValue().has_value()) {
				default_value_code = dm->getInitialValue().value()->generateCode(state);
			} else {
				default_value_code.add_main_code("=");
			}

			result.add_main_code(default_value_code.move_pre_code());

			if (inline_new) result.add_main_code("local " + obj_address + dm->getAddress() + "\n");
			result.add_main_code("local -n __ref=" + obj_address + dm->getAddress());
			result.add_main_code("\n__ref");
			result.add_main_code(default_value_code.move_main_code());
			result.add_main_code("\n");
			result.add_main_code(default_value_code.move_post_code());

			continue;
		}

		// Non-primitive, non-pointer case
		const auto* dm_cls = dm->getType();
		bpp_assert(dm_cls != nullptr, "Nonprimitive data member has no type");

		const auto* dm_new_method = dm_cls->getMethod_UNSAFE("__new");
		bpp_assert(dm_new_method != nullptr, "Class " + dm_cls->getName() + " has no __new method");
		bpp_assert(dm_new_method->is<SystemMethod>(), "Class " + dm_cls->getName() + " has a non-SystemMethod __new method");
		const auto* dm_new_sys_method = static_cast<const SystemMethod*>(dm_new_method);

		if (inline_new) {
			// Recursively inline 'new' for the data member
			result.add_main_code(std::format("local {}\n", obj_address + dm->getAddress()));
			result.absorb_all_to_main(dm_new_sys_method->generateNewCode(
				state, true,
				obj_address + dm->getAddress(), std::nullopt
			));
		} else {
			// If not localizing, call __new and request a write-out to the dm's address
			result.add_main_code(
				std::format("{} {}\n",
					dm_new_sys_method->getAddress(),
					obj_address + dm->getAddress()
				)
			);
		}
	}

	if (!inline_new) {
		result.add_main_code("if [[ \"${__writeOut}\" != 0 ]]; then\n");
		result.add_main_code("printf -v \"${__writeOut}\" '%s' " + obj_address);
		result.add_main_code("\nfi\n");
	} else if (comptime_writeout) {
		result.add_main_code(std::format("printf -v \"{}\" '%s' {}\n", *comptime_writeout, obj_address));
	}

	// Call constructors for the class itself at the end of __new
	result.absorb_all_to_main(cls->callConstructors(state, obj_address));

	return result;
}

bpp::CodeGen::CodeSegment SystemMethod::generateCopyCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp_assert(type == Type::COPY, "SystemMethod is not COPY");

	const auto* cls = getContainingClass();
	bpp_assert(cls != nullptr, "Containing class is null");

	bpp::CodeGen::CodeSegment result;

	result.add_pre_code(R"(printf -v "${__this}____vPointer" '%s' "bpp__)" + cls->getName() + "____vTable\"\n");

	for (const auto& dm : cls->getAllDatamembers()) {
		if (dm->isPrimitive()) {
			result.add_main_code("local -n __src_ref=${__source}" + dm->getAddress() + "\n");
			result.add_main_code("local -n __dst_ref=${__this}" + dm->getAddress() + "\n");
			result.add_main_code("local __attrs=${__src_ref@a}\n"); // At runtime, get the TYPE of variable

			result.add_main_code("case \"$__attrs\" in\n"); // Runtime-determined procedure based on the type

			result.add_main_code("*A*)\n"); // Associative array case
			result.add_main_code("unset ${!__dst_ref}\ndeclare -g -A ${!__dst_ref}\n"); // Remove the existing variable, declare the new one with the "associative" attribute
			result.add_main_code("for __k in \"${!__src_ref[@]}\"; do\n");
			result.add_main_code("__dst_ref[\"$__k\"]=${__src_ref[\"$__k\"]}\n"); // Slow: copy elements one-by-one
			result.add_main_code("done\n;;\n");

			result.add_main_code("*a*)\n"); // Normal (indexed) array case
			result.add_main_code("__dst_ref=(${__src_ref[@]})\n;;\n");

			result.add_main_code("*)\n"); // Non-array case
			result.add_main_code("__dst_ref=${__src_ref}\n;;\n");

			result.add_main_code("esac\n");
		} else {
			// Recursively copy non-primitive data members
			const auto* dm_cls = dm->getType();
			bpp_assert(dm_cls != nullptr, "Nonprimitive data member has no type");
			const auto* dm_copy_method = dm_cls->getMethod_UNSAFE("__copy");
			bpp_assert(dm_copy_method != nullptr, "Class " + dm_cls->getName() + " has no __copy method");
			result.add_main_code(dm_copy_method->getAddress() + " ${__this}" + dm->getAddress() + " ${__source}" + dm->getAddress() + "\n");
		}
	}

	return result;
}

bpp::CodeGen::CodeSegment SystemMethod::generateDeleteCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp_assert(type == Type::DELETE, "SystemMethod is not DELETE");

	const auto* cls = getContainingClass();
	bpp_assert(cls != nullptr, "Containing class is null");

	bpp::CodeGen::CodeSegment result;

	result.absorb_all_to_main(cls->callDestructors(state, "${__this}"));

	for (const auto& dm : cls->getAllDatamembers()) {
		if (dm->isPrimitive()) {
			result.add_main_code("unset ${__this}" + dm->getAddress() + "\n");
		} else {
			// Recursively delete non-primitive data members
			const auto* dm_cls = dm->getType();
			bpp_assert(dm_cls != nullptr, "Nonprimitive data member has no type");
			const auto* dm_delete_method = dm_cls->getMethod_UNSAFE("__delete");
			bpp_assert(dm_delete_method != nullptr, "Class " + dm_cls->getName() + " has no __delete method");
			result.add_main_code(dm_delete_method->getAddress() + " ${__this}" + dm->getAddress() + "\n");
		}
	}

	result.add_main_code("unset ${__this}____vPointer\n");

	return result;
}

PRETTYPRINT_IMPLEMENTATION(SystemMethod, {
	std::string indent(indentation_level * PRETTYPRINT_INDENTATION_AMOUNT, ' ');
	os << indent << "(SystemMethod " << viewName() << ")\n";
	return os;
})

} // namespace bpp::IR::Builtins
