/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <AST/Listener/Listener.h>

#include <IR/entities/CodeEntity.h>
#include <IR/entities/Object.h>
#include <IR/entities/DataMember.h>
#include <IR/entities/Method.h>
#include <IR/entities/expressions/bpp/ObjectReference.h>
#include <IR/entities/expressions/bpp/ObjectAssignment.h>
#include <IR/entities/expressions/bpp/Supershell.h>
#include <IR/entities/expressions/bpp/DeleteStatement.h>
#include <IR/entities/expressions/bpp/DynamicCast.h>
#include <IR/entities/expressions/bpp/TypeofExpression.h>

#include <error/InternalError.h>

#include <span>

namespace bpp::AST {

template <>
void Listener::enter(ObjectReference* node) {
	bpp_assert(topmost_entity_is<bpp::IR::CodeEntity>(), "ObjectReference node must be inside a code entity");
	auto* current_code_entity = entity_stack.top_as<bpp::IR::CodeEntity>();

	/*
	 * There are 12 possible combinations of flags here:
	 *      LVALUE  SELF_REF    POINTER_DEREF   OBJ_ADDRESS   Meaning                                   Example
	 * 1.   0       0           0               0             Object reference as rvalue                echo @obj.member
	 * 2.   0       0           0               1             Object address as rvalue                  echo &@obj.member
	 * 3.   0       0           1               0             Pointer dereference as rvalue             echo *@obj.member
	 * 4.   0       1           0               0             Self reference as rvalue                  echo @this.member
	 * 5.   0       1           0               1             Self reference as rvalue (address of)     echo &@this.member
	 * 6.   0       1           1               0             Self reference as rvalue (pointer deref)  echo *@this.member
	 * 7.   1       0           0               0             Object reference as lvalue                @obj.member arg1 arg2
	 * 8.   1       0           0               1             Object address as lvalue                  &@obj.member arg1 arg2
	 * 9.   1       0           1               0             Pointer dereference as lvalue             *@obj.member arg1 arg2
	 * 10.  1       1           0               0             Self reference as lvalue                  @this.member arg1 arg2
	 * 11.  1       1           0               1             Self reference as lvalue (address of)     &@this.member arg1 arg2
	 * 12.  1       1           1               0             Self reference as lvalue (pointer deref)  *@this.member arg1 arg2
	 *
	 * POINTER_DEREF and OBJ_ADDRESS are mutually exclusive, so combinations where both are 1 are invalid
	 *
	 */

	bpp_assert(!(node->isPointerDereference() && node->isAddressOf()), "Detected simultaneous pointer dereference and object address");

	auto resolution = bpp::IR::resolve_entity(
		current_code_entity,
		std::span{node->IDENTIFIERS()},
		getCurrentSourceFile(),
		source_index
	);

	if (!resolution) {
		const auto& res_error = resolution.error();
		if (res_error.token.has_value()) {
			error(res_error.token.value(), res_error.message);
		} else {
			error(node, res_error.message);
		}
	}

	auto reference_entity = std::move(resolution.value());
	reference_entity->inherit(current_code_entity);
	reference_entity->setLvalue(node->isLvalue());
	reference_entity->setAddressOf(node->isAddressOf());
	reference_entity->setPointerDereference(node->isPointerDereference());
	reference_entity->setHasHashkey(node->hasHashkey());

	if (reference_entity->isNonprimitive() && !context_expectations_stack.canTakeObject()) {
		// Non-primitive referenced where a primitive is expected: implicit call to .toPrimitive
		reference_entity->addMethodCall_UNSAFE("toPrimitive");

		// Warning cases:
		warn(node, bpp::ErrorHandling::WarningType::ImplicitToPrimitive,
			std::format("Implicit call to {}", reference_entity->getReferenceChain().prettyPrint())
		);

		if (entity_stack.top_is<bpp::IR::DynamicCast>()) {
			warn(node, bpp::ErrorHandling::WarningType::CastFromImplicitToPrimitive,
				std::format(
					"Dynamic casting the output of {} may not be what you want.\n"
					"Did you mean to take the address of the object?", reference_entity->getReferenceChain().prettyPrint())
			);
		} else if (entity_stack.top_is<bpp::IR::DynamicCastTarget>()) {
			warn(node, bpp::ErrorHandling::WarningType::CastToImplicitToPrimitive,
				std::format("This will attempt to interpret the output of {} as a class name at runtime.",
					 reference_entity->getReferenceChain().prettyPrint())
			);
		} else if (entity_stack.top_is<bpp::IR::TypeofExpression>()) {
			warn(node, bpp::ErrorHandling::WarningType::TypeofImplicitToPrimitive,
				std::format(
					"Checking the \"type\" of the output of {} may not be what you want.\n"
						"Did you mean to take the address of the object?", reference_entity->getReferenceChain().prettyPrint())
			);
		}
	}

	entity_stack.push(std::move(reference_entity));
}

template <>
void Listener::exit(ObjectReference* node) {
	bpp_assert(topmost_entity_is<bpp::IR::ObjectReference>(), "Topmost entity on stack is not an ObjectReference");
	auto reference_entity = entity_stack.pop_as<bpp::IR::ObjectReference>();

	bpp_assert(topmost_entity_is<bpp::IR::CodeEntity>(), "ObjectReference node must be inside a code entity");
	auto* current_code_entity = entity_stack.top_as<bpp::IR::CodeEntity>();

	if (current_code_entity->is<bpp::IR::ObjectAssignment>()) {
		auto* object_assignment = static_cast<bpp::IR::ObjectAssignment*>(current_code_entity);
		object_assignment->setLHS(std::move(reference_entity));
		return;
	}

	if (current_code_entity->is<bpp::IR::ValueAssignment>()) {
		auto* value_assignment = static_cast<bpp::IR::ValueAssignment*>(current_code_entity);
		if (value_assignment->isLvalueNonprimitive() && reference_entity->isNonprimitive()) {
			value_assignment->setRvalueReference(std::move(reference_entity));
			return;
		}
	}

	if (current_code_entity->is<bpp::IR::DeleteStatement>()) {
		auto* delete_statement = static_cast<bpp::IR::DeleteStatement*>(current_code_entity);
		if (!reference_entity->isPointer()) error(node, "@delete can only be used on pointers");
		delete_statement->setObjectToDelete(std::move(reference_entity));
		return;
	}

	current_code_entity->add(std::move(reference_entity));
}

} // namespace bpp::AST
