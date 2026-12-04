/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "ObjectInstantiation.h"

#include <IR/entities/Class.h>
#include <IR/entities/Method.h>
#include <IR/entities/SystemMethod.h>
#include <IR/entities/Object.h>
#include <IR/entities/expressions/bpp/Supershell.h>

#include <error/InternalError.h>

namespace bpp::IR {

bpp::CodeGen::CodeSegment ObjectInstantiation::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp_assert(type != nullptr, "Type pointer is null");

	const auto* object = getStackLikeObject();

	if (object && !object->isPointer()) {
		// Stack-like @TYPE ID instantiation
		return stackLikeInstantiation(state);
	} else {
		// Heap-like call to @new TYPE
		return heapLikeInstantiation(state);
	}
}

bpp::CodeGen::CodeSegment ObjectInstantiation::heapLikeInstantiation(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp_assert(type != nullptr, "Type pointer is null");

	bpp::CodeGen::CodeSegment result;

	auto* new_method = type->getMethod_UNSAFE("__new");

	// Call __new, and request a writeout to a temporary variable, which will be the result of this expression.
	const std::string tmp = "__new" + std::to_string(state->get_new_temporary());
	result.add_main_code(std::format("declare {}=0\n", tmp));
	result.add_main_code(std::format("{} {}\n", new_method->getAddress(), tmp));

	result.collapse_to_pre_code();

	result.add_main_code("${" + tmp + "}");

	if (!state->should_declare_local()) result.add_post_code("\nunset " + tmp + "\n");

	return result;
}

bpp::CodeGen::CodeSegment ObjectInstantiation::stackLikeInstantiation(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp_assert(type != nullptr, "Type pointer is null");
	bpp_assert(stackLikeObject != nullptr, "Object pointer is null");

	bpp::CodeGen::CodeSegment result;

	auto* new_method = type->getMethod_UNSAFE("__new");
	bpp_assert(new_method != nullptr, "Class " + type->getName() + " has no __new method");

	bpp_assert(!stackLikeObject->isPrimitive(), "Object is primitive");
	auto requested_address = getCompleteAddressForObject(stackLikeObject, state);

	if (state->should_localize_object_instantiation()) {
		bpp_assert(new_method->is<Builtins::SystemMethod>(), "Class " + type->getName() + " has a non-SystemMethod __new method");
		const auto* new_sys_method = static_cast<const Builtins::SystemMethod*>(new_method);
		result.egalitarian_merge(new_sys_method->generateNewCode(
			state, true, std::nullopt,
			getCompleteAddressForObject(stackLikeObject, state)));
	} else {
		result.add_main_code(new_method->getAddress() + " 0 " + requested_address + "\n");
	}

	result.add_main_code("bpp____push_objectStack \"" + requested_address + "\"\n");
	state->requires_global_object_stack = true;
	state->requires_vtable_lookup_function = true;

	result.add_main_code("__scopeFrames[-1]=$((${__scopeFrames[-1]} + 1))\n");
	return result;
}

PRETTYPRINT_IMPLEMENTATION(ObjectInstantiation, {
	bpp_assert(type != nullptr, "Type pointer is null");
	std::string indent(indentation_level * PRETTYPRINT_INDENTATION_AMOUNT, ' ');
	os << indent << "(ObjectInstantiation ";
	const auto* object = getStackLikeObject();
	if (object && !object->isPointer()) {
		bpp_assert(!object->isPrimitive(), "Object is primitive");
		// Stack-like @TYPE ID instantiation
		os << '@' << type->getName() << ' ' << object->getName();
	} else {
		// Heap-like call to @new TYPE
		os << "@new " << type->getName();
	}
	os << ")\n";
	return os;
});

} // namespace bpp::IR
