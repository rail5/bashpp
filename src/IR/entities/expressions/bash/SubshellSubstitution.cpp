/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <IR/bpp.h>
#include "SubshellSubstitution.h"

#include <IR/entities/expressions/bash/BashPipeline.h>

#include <error/InternalError.h>

namespace bpp::IR {

bpp::CodeGen::CodeSegment SubshellSubstitution::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	state->nested_subshell_depth++;
	bpp::CodeGen::CodeSegment result;
	result.add_main_code("$(");
	if (is_cat_replacement) {
		// egliatarian_merge places the pre-code before the main code, and the post-code after the main code
		bpp_assert(children.size() == 1, "Cat-replacement subshell substitution does not have exactly 1 child");
		const auto& v = children[0];
		bpp_assert(std::holds_alternative<std::unique_ptr<Entity>>(v), "Cat-replacement subshell substitution child is not an entity");
		auto* command_sequence_entity = std::get<std::unique_ptr<Entity>>(v).get();
		bpp_assert(command_sequence_entity->is<CodeEntity>(), "Cat-replacement subshell substitution child is not a CodeEntity");
		auto* c = static_cast<CodeEntity*>(command_sequence_entity);
		bpp_assert(c->getChildren().size() == 1, "Cat-replacement subshell substitution child CodeEntity does not have exactly 1 child");
		const auto& v2 = c->getChildren()[0];
		bpp_assert(std::holds_alternative<std::unique_ptr<Entity>>(v2), "Cat-replacement subshell substitution child CodeEntity child is not an entity");
		auto* command_entity = std::get<std::unique_ptr<Entity>>(v2).get();
		bpp_assert(command_entity->is<BashPipeline>(), "Cat-replacement subshell substitution child CodeEntity child is not a BashPipeline");
		result.egalitarian_merge(command_entity->generateCode(state));
	} else {
		// otherwise, place all of it inside the main code

		// Unset the global object stack within the subshell,
		// ensuring the subshell can only destroy objects that were created within the subshell itself.
		result.add_main_code("unset __scopeFrames\n");
		result.add_main_code("unset __objectStack\n");
		result.add_main_code("unset __loopFrames\n");
		result.add_main_code("declare -a __scopeFrames\n");
		result.absorb_all_to_main(StringTypeLocalScope::generateCode(state));
	}
	result.add_main_code(")");
	state->nested_subshell_depth--;
	return result;
}

PRETTYPRINT_IMPLEMENTATION(SubshellSubstitution, {
	std::string indent(indentation_level * PRETTYPRINT_INDENTATION_AMOUNT, ' ');
	os << indent << "(SubshellSubstitution";
	if (is_cat_replacement) os << " [cat replacement]";
	os << "\n";
	StringTypeLocalScope::prettyPrint(os, indentation_level + 1);
	os << indent << ")\n";
	return os;
})

} // namespace bpp::IR
