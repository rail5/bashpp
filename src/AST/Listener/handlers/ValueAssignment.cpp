/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <AST/Listener/Listener.h>

#include <IR/entities/expressions/ValueAssignment.h>

#include <IR/entities/DataMember.h>
#include <IR/entities/Object.h>
#include <IR/entities/expressions/bpp/ObjectAssignment.h>

#include <error/InternalError.h>

namespace bpp::AST {

template <>
void Listener::enter(ValueAssignment* node) {
	auto va = std::make_unique<bpp::IR::ValueAssignment>();
	va->inherit(entity_stack.top());

	if (topmost_entity_is<bpp::IR::ObjectAssignment>()) {
		auto* current_object_assignment = entity_stack.top_as<bpp::IR::ObjectAssignment>();
		if (current_object_assignment->getLHS()) {
			va->setLvalueNonprimitive(current_object_assignment->getLHS()->isNonprimitive());
		}
	} else if (topmost_entity_is<bpp::IR::Object>()) {
		auto* current_object_instantiation = entity_stack.top_as<bpp::IR::Object>();
		va->setLvalueNonprimitive(current_object_instantiation->isNonprimitive());
	}

	const auto& op = node->OPERATOR();
	va->setAdding(op.getValue() == "+=");

	if (va->isLvalueNonprimitive()) {
		context_expectations_stack.push({false, true}); // rvalue must also be nonprimitive
	} else {
		context_expectations_stack.push({true, false}); // rvalue must be primitive
	}

	entity_stack.push(std::move(va));
}

template <>
void Listener::exit(ValueAssignment* node) {
	bpp_assert(topmost_entity_is<bpp::IR::ValueAssignment>(), "Topmost entity on stack is not a ValueAssignment");
	auto va = entity_stack.pop_as<bpp::IR::ValueAssignment>();
	context_expectations_stack.pop();

	bpp_assert(va->isLvalueNonprimitive() || !va->isRvalueNonprimitive(), "Compiler attempted to assign a non-primitive value to a primitive variable");

	if (topmost_entity_is<bpp::IR::DataMember>()) {
		auto* current_datamember = entity_stack.top_as<bpp::IR::DataMember>();
		if (va->isArrayAssignment()) current_datamember->setIsArray(true);
		current_datamember->setInitialValue(std::move(va));
		return;
	} else if (topmost_entity_is<bpp::IR::Object>()) {
		auto* current_object = entity_stack.top_as<bpp::IR::Object>();
		if (va->isArrayAssignment()) error(node, "Cannot assign an array to an object");
		current_object->setInitialValue(std::move(va));
		return;
	}

	if (topmost_entity_is<bpp::IR::ObjectAssignment>()) {
		auto* current_object_assignment = entity_stack.top_as<bpp::IR::ObjectAssignment>();
		current_object_assignment->setRHS(std::move(va));
		return;
	}

	// Default case: just send it up the chain
	bpp_assert(topmost_entity_is<bpp::IR::CodeEntity>(), "Topmost entity on stack is not a CodeEntity");
	auto* current_code_entity = entity_stack.top_as<bpp::IR::CodeEntity>();
	current_code_entity->add(std::move(va));
}

} // namespace bpp::AST
