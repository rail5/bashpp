/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "BashPipeline.h"

#include <IR/entities/Object.h>
#include <IR/entities/BashFunction.h>

#include <error/InternalError.h>

namespace bpp::IR {

bpp::CodeGen::CodeSegment BashPipeline::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp::CodeGen::CodeSegment result;

	auto stringTypeCodegen = StringType::generateCode(state);
	const bool has_pre_code = !stringTypeCodegen.get_pre_code().empty();
	const bool has_post_code = !stringTypeCodegen.get_post_code().empty();
	if (has_pre_code || has_post_code) {
		/*
		 * If the pipeline has either pre- or post-code (code which executes before or after the main code),
		 * Then we need to wrap the pipeline in a curly-brace block so that the shell recognizes it as a single command.
		 *
		 * E.g.:
		 *
		 *   Source: command1 && echo @obj.member | @object.method && command3
		 *
		 *   Becomes: command1 && [PRE-CODE] ; echo [MAIN-CODE1] | [MAIN-CODE2] ; [POST-CODE] && command3
		 *
		 * Because of the fact that the pre- and post-code (for the inner pipeline) are in fact separate commands,
		 * This spoils the command sequence joined with logical connectives (the && operators in the above case)
		 *
		 * However, when we wrap the pipeline in a curly-brace block:
		 *
		 *  command1 && { [PRE-CODE] ; echo [MAIN-CODE1] | [MAIN-CODE2] ; [POST-CODE] ; } && command3
		 *
		 * The curly-brace block is recognized as a single element in the command sequence, and the logical connectives work as expected.
		 */
		result.add_pre_code("{\n");
		result.egalitarian_merge(std::move(stringTypeCodegen));

		if (has_post_code) {
			/*
			 * Specifically, if the pipeline has post-code, we need to repeat the exit status of the main code *after* the post-code executes,
			 * so that the exit status of the pipeline remains the exit status of the main code, rather than the exit status of the post-code.
			 *
			 * E.g., if the user wants to run `if @obj.method; then ...`,
			 * then they want to check whether @obj.method succeeded, *not* whether whatever post-code (necessary to clean up after @obj.method) succeeded.
			 */
			state->requires_repeat_function = true;

			result.prepend_post_code(
				std::format("\n{}__ret=$?\n", state->should_declare_local() ? "local " : "")
			);

			result.add_post_code("\nbpp____repeat $__ret\n"); // Repeat it
		}

		result.add_post_code("\n}");
	} else {
		// If the pipeline has no pre- or post-code, we don't need to do anything special.
		result = std::move(stringTypeCodegen);
	}

	switch (getExitPointType()) {
		case ExitPointType::NO_EXIT: break; // This pipeline does not cause an exit, no special procedure needed
		case ExitPointType::FUNCTION_EXIT:
			{
				if (!state->requires_global_object_stack) break; // If no global object stack, then no objects to destroy
				const Entity* containing_function = state->latest_function_or_method();
				if (!containing_function) break; // 'return' is invalid here, destroy nothing

				std::size_t number_of_frames_to_destroy = 0;
				const Entity* ctx = this;
				while (ctx != nullptr) {
					if (state->has_scope_frame(ctx)) ++number_of_frames_to_destroy;
					if (ctx == containing_function) break;
					ctx = ctx->getParentEntity();
				}
				bpp_assert(ctx == containing_function, "Containing function not found in parent chain of pipeline");

				if (number_of_frames_to_destroy == 0) break;

				result.add_pre_code("\nfor (( __i=0; __i<" + std::to_string(number_of_frames_to_destroy) + "; ++__i )); do\n");
				result.add_pre_code("bpp____destroy_objectStack ${__scopeFrames[-1]}\n");
				result.add_pre_code("unset __scopeFrames[-1]\n");
				result.add_pre_code("done\n");
				break;
			}
		case ExitPointType::PROGRAM_EXIT:
			// Omitting the argument means "destroy everything"
			if (!state->requires_global_object_stack) break;
			result.add_pre_code("\nbpp____destroy_objectStack\n");
			break;
	}

	return result;
}

} // namespace bpp::IR
