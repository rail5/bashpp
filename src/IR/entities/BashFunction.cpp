/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "BashFunction.h"

#include <IR/entities/Object.h>
#include <IR/entities/Program.h>

#include <error/InternalError.h>

namespace bpp::IR {

void BashFunction::inherit(const Entity* parent) {
	// Inherit object visibility from the Program, not directly from the parent.
	Entity::inherit(parent->getContainingProgram());
	// Nevertheless, mark the parent entity as the parent of this function.
	reparent(parent);
	setContainingClass(parent->getContainingClass());
}

bpp::CodeGen::CodeSegment BashFunction::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp::CodeGen::CodeSegment code;

	state->function_and_method_stack.push_back(this);

	code.add_pre_code(getAddress() + "() {\n");
	code.absorb_all_to_pre(createScopeFrame(state, false));
	code.egalitarian_merge(CodeEntity::generateCode(state));
	code.absorb_all_to_main(destroyScopeFrame(state));
	code.add_post_code("}\n");

	state->function_and_method_stack.pop_back();

	return code;
}

PRETTYPRINT_IMPLEMENTATION(BashFunction, {
	std::string indent(indentation_level * PRETTYPRINT_INDENTATION_AMOUNT, ' ');
	os << indent << "(BashFunction: " << viewName() << "\n";
	CodeEntity::prettyPrint(os, indentation_level + 1);
	os << indent << ")\n";
	return os;
})

} // namespace bpp::IR
