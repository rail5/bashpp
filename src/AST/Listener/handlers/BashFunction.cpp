/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <AST/Listener/Listener.h>

#include <IR/entities/BashFunction.h>
#include <IR/entities/Program.h>

#include <error/InternalError.h>

namespace bpp::AST {

template <>
void Listener::enter(BashFunction* node) {
	if (!topmost_entity_is<bpp::IR::CodeEntity>()) error(node, "Function definition outside of a code entity");
	auto* current_code_entity = entity_stack.top_as<bpp::IR::CodeEntity>();

	const auto& function_name = node->NAME();

	if (function_name.getValue().contains("__")) {
		warn(
			function_name,
			bpp::ErrorHandling::WarningType::DubiousFunctionName,
			"Function name '" + function_name.getValue() + "' contains double underscores, which are reserved for internal use. Rename to avoid collisions with built-ins or generated symbols."
		);
	}

	auto function_entity = std::make_unique<bpp::IR::BashFunction>(function_name.getValue());
	function_entity->inherit(current_code_entity);

	if (source_index) {
		function_entity->setDefinitionPosition(
			{getCurrentSourceFile(),
			function_name.getLine(), function_name.getColumn()}
		);

		root_program->markContextEntity(
			{getCurrentSourceFile(),
			node->getLine(), node->getColumn(),
			node->getEndPosition().line, node->getEndPosition().column},
			function_entity.get()
		);
	}

	entity_stack.push(std::move(function_entity));
}

template <>
void Listener::exit(BashFunction* /*node*/) {
	bpp_assert(topmost_entity_is<bpp::IR::BashFunction>(), "Topmost entity on stack is not a BashFunction");
	auto function_entity = entity_stack.pop_as<bpp::IR::BashFunction>();

	bpp_assert(topmost_entity_is<bpp::IR::CodeEntity>(), "Topmost entity on stack is not a CodeEntity");
	auto* current_code_entity = entity_stack.top_as<bpp::IR::CodeEntity>();
	current_code_entity->add(std::move(function_entity));
}

} // namespace bpp::AST
