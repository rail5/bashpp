/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <cstdint>
#include <bitset>
#include <format>
#include <string_view>

#include <include/gxgetopt.h>
#include <version.h>

// Single source of truth for all optimization options in Bash++
#define BPP_OPTIMIZATION_LIST(X) \
	/* id,  optimization name,                 CLI string,              optimization level, description */ \
	X(1010, RemoveUnusedMethods,               "rm-unused-methods",                      1, "Do not write definitions for unused methods") \
	X(1011, RemoveUnusedParameters,            "rm-unused-parameters",                   1, "Remove unused parameters from methods") \
	X(1012, RemoveUnusedDataMembers,           "rm-unused-datamembers",                  1, "Remove unused data members from classes") \
	X(1013, RemoveUnusedClasses,               "rm-unused-classes",                      1, "Remove unused classes") \
	X(1014, RemoveRedundantDynamicCasts,       "rm-redundant-dynamic-casts",             1, "Replace redundant dynamic casts with their compile-time known results") \
	X(1015, SkipTrivialDeletionsInLocalScopes, "skip-trivial-deletions-in-local-scopes", 1, "Skip deleting objects with trivial destructors when they are in local scopes") \
	X(1016, SkipThisPtrValidation,             "skip-thisptr-validation",                2, "Skip validation of @this pointer in methods when it is not needed") \

#define BPP_OPTIMIZATION_GET_NAME(id, name, cli_string, level, description) \
	name,

#define BPP_DISABLE_OPTIMIZATION(id, name, cli_string, level, description) \
	flags.set(static_cast<std::size_t>(OptimizationType::name), false);

#define BPP_OPTIMIZATION_SET_LEVEL1(id, name, cli_string, level, description) \
	if constexpr ((level) == 1) flags.set(static_cast<std::size_t>(OptimizationType::name), true);

#define BPP_OPTIMIZATION_SET_LEVEL2(id, name, cli_string, level, description) \
	if constexpr ((level) == 2) flags.set(static_cast<std::size_t>(OptimizationType::name), true);

#define BPP_OPTIMIZATION_MAKE_GXGETOPT_OPTION(id, name, cli_string, level, description) \
	GXGetOpt::Option<id, cli_string, description>,

#define BPP_OPTIMIZATION_MAKE_SWITCH_CASE_TOGGLE(id, name, cli_string, level, description) \
	case id: \
		flags.set(static_cast<std::size_t>(OptimizationType::name), !opt.isNegated()); \
		break;

namespace bpp::IR {

using OptimizationParser = GXGetOpt::OptionParser<
	GXGetOpt::ParserCFG<"-", "", true, "+", "no-">,
	GXGetOpt::HelpText<
		"Bash++ " bpp_compiler_version "\n"
		"Use -O<level> to set optimization level (0-2, default: 1)\n"
		"Use -f<flag> to enable an optimization flag, or -fno-<flag> to disable a flag\n"
		"Available optimization flags:"
	>,
	BPP_OPTIMIZATION_LIST(BPP_OPTIMIZATION_MAKE_GXGETOPT_OPTION)
	GXGetOpt::Option<1001, "all", "Enable all optimizations", GXGetOpt::NoArgument, "", GXGetOpt::NotNegatable>,
	GXGetOpt::Option<1002, "none", "Disable all optimizations", GXGetOpt::NoArgument, "", GXGetOpt::NotNegatable>
>;

enum class OptimizationType : std::uint8_t {
	// List all optimizations defined in BPP_OPTIMIZATION_LIST as enum values
	BPP_OPTIMIZATION_LIST(BPP_OPTIMIZATION_GET_NAME)
	EnumCount, // Sentinel value to indicate the number of optimizations defined
};

class OptimizationOptions {
	private:
		static constexpr std::size_t optimization_count = static_cast<std::size_t>(OptimizationType::EnumCount);
		std::bitset<optimization_count> flags;

		OptimizationParser optimization_flag_parser;
	public:
		constexpr OptimizationOptions() {
			set_optimization_level(1);
		}

		bool is_enabled(OptimizationType optimization) const { return flags.test(static_cast<std::size_t>(optimization)); }

		static constexpr std::string_view get_optimizer_help_string() { return OptimizationParser::getHelpString(); }

		constexpr void set_optimization_level(std::uint8_t level) {
			switch (level) {
				default:
					[[fallthrough]];
				case 2:
					BPP_OPTIMIZATION_LIST(BPP_OPTIMIZATION_SET_LEVEL2)
					[[fallthrough]];
				case 1:
					BPP_OPTIMIZATION_LIST(BPP_OPTIMIZATION_SET_LEVEL1)
					break;
				case 0:
					BPP_OPTIMIZATION_LIST(BPP_DISABLE_OPTIMIZATION)
					break;
			}
		}

		void parse(std::string_view optimization_flag) {
			optimization_flag_parser.setInputSource({&optimization_flag, 1});
			auto opt = optimization_flag_parser.next();
			switch (opt.getShortOption()) {
				case 1001: // -fall
					flags.set(); // Enable all optimizations
					break;
				case 1002: // -fnone
					flags.reset(); // Disable all optimizations
					break;
				BPP_OPTIMIZATION_LIST(BPP_OPTIMIZATION_MAKE_SWITCH_CASE_TOGGLE)
				default:
				case GXGetOpt::Sentinel::UnrecognizedOption:
				case GXGetOpt::Sentinel::DisallowedNegation:
					throw std::invalid_argument(std::format("Unknown optimization flag: '{}{}'", opt.getParsedPrefixString(), opt.getParsedOptionString()));
			}
		}
};

} // namespace bpp::IR

#undef BPP_OPTIMIZATION_GET_NAME
#undef BPP_DISABLE_OPTIMIZATION
#undef BPP_OPTIMIZATION_MAKE_GXGETOPT_OPTION
#undef BPP_OPTIMIZATION_MAKE_SWITCH_CASE_TOGGLE
#undef BPP_OPTIMIZATION_SET_LEVEL1
#undef BPP_OPTIMIZATION_SET_LEVEL2
#undef BPP_OPTIMIZATION_LIST
