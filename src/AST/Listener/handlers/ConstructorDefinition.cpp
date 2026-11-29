/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <AST/Listener/Listener.h>

#include <IR/entities/SystemMethod.h>
#include <IR/entities/Class.h>
#include <IR/entities/Program.h>

#include <error/InternalError.h>

namespace bpp::AST {

template <>
void Listener::enter(ConstructorDefinition* node) {
	if (!topmost_entity_is<bpp::IR::Class>()) error(node, "Constructor definition outside of class body");
	auto* current_class = entity_stack.top_as<bpp::IR::Class>();

	auto new_constructor = std::make_unique<bpp::IR::Method>("__constructor");
	new_constructor->setScope(bpp::IR::VisibilityScope::PUBLIC);
	new_constructor->inherit(current_class);

	if (source_index) new_constructor->setDefinitionPosition(
		{getCurrentSourceFile(),
		node->getLine(), node->getColumn()}
	);

	// Optimization: There is no need to verify the `this` pointer of a constructor, since it's guaranteed to be valid.
	auto unverified_thisptr = std::make_unique<bpp::IR::UnverifiedThisPtr>(current_class);
	unverified_thisptr->inherit(new_constructor.get());
	if (!new_constructor->addParameter(std::move(unverified_thisptr))) {
		throw bpp::ErrorHandling::InternalError("Failed to add 'this' parameter to user-defined constructor");
	}

	entity_stack.push(std::move(new_constructor));
}

template <>
void Listener::exit(ConstructorDefinition* node) {
	bpp_assert(topmost_entity_is<bpp::IR::Method>(), "Topmost entity on stack is not a Method");
	auto new_constructor = entity_stack.pop_as<bpp::IR::Method>();

	bpp_assert(topmost_entity_is<bpp::IR::Class>(), "Topmost entity on stack is not a Class");
	auto* current_class = entity_stack.top_as<bpp::IR::Class>();

	auto res = current_class->addMethod(std::move(new_constructor));
	if (!res) error(node, "Constructor already defined in class '" + current_class->getName() + "'");

	if (source_index) root_program->markContextEntity(
		{getCurrentSourceFile(),
		node->getLine(), node->getColumn(),
		node->getEndPosition().line, node->getEndPosition().column},
		*res
	);
}

} // namespace bpp::AST
