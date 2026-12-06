/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "BashBreakOrContinueCommand.h"

#include <error/InternalError.h>

namespace bpp::IR {

bpp::CodeGen::CodeSegment BashBreakOrContinueCommand::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State is null");
	bpp::CodeGen::CodeSegment result;

	// Firstly: if this can't possibly be an exit point, just emit the command as-is, without any special handling
	if (!is_exit_path || state->nested_loop_depth == 0) {
		result.add_main_code(is_break ? "break " : "continue ");
		result.egalitarian_merge(StringType::generateCode(state));
		return result;
	}

	// Otherwise, we need to do a few things:
	// 1. Fetch the result of the argument expression FIRST (how many loops are we breaking/continuing out of?)
	//    or default to 1 if no argument is provided
	// 2. Constrain the argument to the number of enclosing loops (state->nested_loop_depth)
	//    Bash manual says: if the argument is greater than the number of enclosing loops, it's capped at the number of enclosing loops
	// 3. Unwind the object stack to the appropriate depth (destroying local objects as we go)
	// 4. Actually break/continue out of the appropriate number of loops

	// 1. Fetch the argument expression (or default to '1')
	auto res = StringType::generateCode(state);
	if (res.empty()) res.add_main_code("1");

	// 2. Check: is the argument dynamic, or is it a numeric literal?
	//    If the argument is dynamic, then we need to add some runtime work:
	//    contraining the argument to the number of lexically enclosing loops,
	//    and using that evaluated expression to know how many scope frames to destroy.
	//    If the argument is a numeric literal (99% of cases), we can skip all that.
	std::string expression;
	const bool is_numeric_literal = [&res, &expression]() {
		for (const auto& s : res.get_main_code()) expression += s;
		return expression.find_first_not_of("0123456789") == std::string::npos;
	}();

	if (!is_numeric_literal) {
		// Dynamically fetch the argument at runtime
		bpp::CodeGen::CodeSegment arg;
		if (state->should_declare_local()) arg.add_main_code("local ");
		arg.add_main_code("__loopDepth=");
		arg.egalitarian_merge(std::move(res));
		arg.add_main_code("\n");

		result.absorb_all_to_pre(std::move(arg));

		// 2.1-dynamic. Constrain the argument to the number of lexically enclosing loops
		result.add_pre_code(
			std::format(
				"__loopDepth=$((__loopDepth < {} ? __loopDepth : {}))\n",
				state->nested_loop_depth, state->nested_loop_depth
			)
		);
		if (state->should_declare_local()) result.add_pre_code("local ");
		result.add_pre_code("__bcArg=${__loopDepth}\n");
		expression = "${__bcArg}";
	} else {
		std::uint64_t arg = std::stoull(expression);
		// 2.1-static. Constrain the argument to the number of lexically enclosing loops
		arg = std::min(arg, state->nested_loop_depth);

		if (state->requires_global_object_stack) {
			if (state->should_declare_local()) result.add_pre_code("local ");
			result.add_pre_code(std::format("__loopDepth={}\n", arg));
		}
	}

	// 3. Unwind the object stack to the appropriate depth
	if (state->requires_global_object_stack) {
		result.add_pre_code(
			"while [[ ${#__loopFrames[@]} -gt 0 ]] && [[ ${__loopDepth} -gt 0 ]]; do\n"
			"while [[ ${#__scopeFrames[@]} -ge ${__loopFrames[-1]} ]]; do\n"
			"bpp____destroy_objectStack ${__scopeFrames[-1]}\n"
			"unset __scopeFrames[-1]\n"
			"done\n"
			"unset __loopFrames[-1]\n"
			"__loopDepth=$((__loopDepth - 1))\n"
			"done\n"
		);
	}

	// 4. Actually break/continue out of the appropriate number of loops
	result.add_main_code(
		std::format(
			"{} {}\n",
			is_break ? "break" : "continue",
			expression
		)
	);

	return result;
}

} // namespace bpp::IR
