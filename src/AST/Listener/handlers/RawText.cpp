/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <AST/Listener/Listener.h>

#include <IR/entities/CodeEntity.h>

namespace bpp::AST {

template <>
void Listener::enter(RawText* node) {
	if (!topmost_entity_is<bpp::IR::CodeEntity>()) {
		if (node->TEXT().getValue().find_first_not_of(" \t\n\r") == std::string::npos) return; // Harmless whitespace
		error(node, "Executable code outside of code entity");
	}

	auto* current_code_entity = entity_stack.top_as<bpp::IR::CodeEntity>();
	current_code_entity->add(node->TEXT().getValue());
}

template <>
void Listener::exit(RawText* node) {}

} // namespace bpp::AST
