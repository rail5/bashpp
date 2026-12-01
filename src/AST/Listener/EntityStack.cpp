/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "EntityStack.h"

namespace bpp::IR {

std::unique_ptr<Entity> EntityStack::pop() {
	auto entity = std::move(stack.back());
	stack.pop_back();
	if (!local_scope_indices_stack.empty() && local_scope_indices_stack.back() == stack.size()) {
		local_scope_indices_stack.pop_back();
	}
	return entity;
}

LocalScope* EntityStack::innermost_local_scope() const {
	if (local_scope_indices_stack.empty()) return nullptr;
	return static_cast<LocalScope*>(stack[local_scope_indices_stack.back()].get());
}

Entity* EntityStack::top() const {
	return stack.back().get();
}

} // namespace bpp::IR
