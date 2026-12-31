/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <cstdint>
#include <bitset>
#include <format>

#include <include/gxgetopt.h>
#include <version.h>

// Single source of truth for all warning options in Bash++
#define BPP_WARNING_LIST(X) \
	/* id,  warning name,                CLI string,         enabled by default, description */ \
	X(1010, CastToUnknownClass,          "cast-to-unknown-class",          true, "Target class of @dynamic_cast is not known at compile time") \
	X(1011, ImplicitToPrimitive,         "implicit-toprimitive",          false, ".toPrimitive is called implicitly by referencing a non-primitive object in a primitive context") \
	X(1012, CastFromImplicitToPrimitive, "cast-from-implicit-toprimitive", true, "Input to @dynamic_cast is an implicit call to .toPrimitive") \
	X(1013, CastToImplicitToPrimitive,   "cast-to-implicit-toprimitive",   true, "Target class of @dynamic_cast is an implicit call to .toPrimitive") \
	X(1014, TypeofImplicitToPrimitive,   "typeof-implicit-toprimitive",    true, "Input to @typeof is an implicit call to .toPrimitive") \
	X(1015, Bash53NativeSupershell,      "bash53-native-supershell",       true, "Use of Bash 5.3's native supershell syntax ${ command; } instead of Bash++'s @(command)") \
	X(1016, DubiousFunctionName,         "dubious-function-name",          true, "Function name may conflict with Bash++ built-in functions or generated symbols") \
	X(1017, DubiousVariableName,         "dubious-variable-name",          true, "Variable name may conflict with Bash++ built-in variables or generated symbols") \
	X(1018, Slicing,                     "slicing",                        true, "Copying a derived class object to a base class object loses derived class data members")


#define BPP_WARNING_GET_NAME(id, name, cli_string, enabled_by_default, description) \
	name,

#define BPP_WARNING_SET_DEFAULT(id, name, cli_string, enabled_by_default, description) \
	flags.set(static_cast<std::size_t>(WarningType::name), enabled_by_default);

#define BPP_WARNING_MAKE_GXGETOPT_OPTION(id, name, cli_string, enabled_by_default, description) \
	GXGetOpt::Option<id, cli_string, description>,

#define BPP_WARNING_MAKE_SWITCH_CASE_TOGGLE(id, name, cli_string, enabled_by_default, description) \
	case id: \
		flags.set(static_cast<std::size_t>(WarningType::name), !opt.isNegated()); \
		break;

#define BPP_WARNING_MAKE_SWITCH_CASE_TOGGLE_AS_ERROR(id, name, cli_string, enabled_by_default, description) \
	case id: \
		as_errors.set(static_cast<std::size_t>(WarningType::name), enable); \
		if (enable) flags.set(static_cast<std::size_t>(WarningType::name), true); \
		break;

#define BPP_WARNING_MAKE_SWITCH_CASE_GET_CLI_STRING(id, name, cli_string, enabled_by_default, description) \
	case WarningType::name: \
		return cli_string;

namespace bpp::ErrorHandling {

enum class WarningType : std::uint8_t {
	// List all warnings defined in BPP_WARNING_LIST as enum values
	BPP_WARNING_LIST(BPP_WARNING_GET_NAME)
	EnumCount, // Sentinel value to indicate the number of warnings defined
};

using WarningParser = GXGetOpt::OptionParser<
	GXGetOpt::ParserCFG<"-", "", true, "+", "no-">,
	GXGetOpt::HelpText<
		"Bash++ " bpp_compiler_version "\n"
		"Use -W<warning> to enable a warning, or -Wno-<warning> to disable a warning\n"
		"Available warnings:"
	>,
	BPP_WARNING_LIST(BPP_WARNING_MAKE_GXGETOPT_OPTION)
	GXGetOpt::HelpText<"Other options:">,
	GXGetOpt::Option<1001, "all", "Enable all warnings", GXGetOpt::NoArgument, "", GXGetOpt::NotNegatable>,
	GXGetOpt::Option<1002, "none", "Disable all warnings", GXGetOpt::NoArgument, "", GXGetOpt::NotNegatable>,
	GXGetOpt::Option<1003, "error", "Treat warnings as errors", GXGetOpt::OptionalArgument, "warning">
>;

class WarningOptions {
	private:
		static constexpr std::size_t warning_count = static_cast<std::size_t>(WarningType::EnumCount);
		std::bitset<warning_count> flags;
		std::bitset<warning_count> as_errors;

		WarningParser warning_option_parser;
	public:
		constexpr WarningOptions() {
			// Set default values for all warnings
			BPP_WARNING_LIST(BPP_WARNING_SET_DEFAULT)
		}

		bool is_enabled(WarningType warning) const { return flags.test(static_cast<std::size_t>(warning)); }
		bool is_error(WarningType warning) const { return as_errors.test(static_cast<std::size_t>(warning)); }

		static constexpr std::string_view get_cli_string_by_option(WarningType warning) {
			switch (warning) {
				BPP_WARNING_LIST(BPP_WARNING_MAKE_SWITCH_CASE_GET_CLI_STRING)
				default:
					return "";
			}
		}

		static constexpr std::string_view get_warnings_help_string() { return WarningParser::getHelpString(); }

		void treat_as_error(std::string_view warning_cli_string, bool enable) {
			warning_option_parser.setInputSource({&warning_cli_string, 1});
			auto opt = warning_option_parser.next<false>(); // disable negation for this parse, -Werror=no-<warning> would make no sense
			switch (opt.getShortOption()) {
				case 1001: // -Werror=all
					if (!enable) throw std::invalid_argument("Cannot use -Wno-error=all to disable all warnings as errors; use -Werror=none instead");
					as_errors.set(); // Enable all warnings as errors
					flags.set(); // Enable all warnings
					break;
				case 1002: // -Werror=none
					if (!enable) throw std::invalid_argument("Cannot use -Wno-error=none to enable all warnings as errors; use -Werror=all instead");
					as_errors.reset(); // Disable all warnings as errors
					break;
				BPP_WARNING_LIST(BPP_WARNING_MAKE_SWITCH_CASE_TOGGLE_AS_ERROR)
				default:
				case GXGetOpt::Sentinel::UnrecognizedOption:
					throw std::invalid_argument("Unknown warning flag: " + std::string(opt.getParsedOptionString()));
			}
		}

		void parse(std::string_view warning_option) {
			warning_option_parser.setInputSource({&warning_option, 1});
			auto opt = warning_option_parser.next();
			switch (opt.getShortOption()) {
				case 1001: // -Wall
					flags.set(); // Enable all warnings
					break;
				case 1002: // -Wnone
					flags.reset(); // Disable all warnings
					break;
				case 1003: // -Werror
					treat_as_error(opt.getArgument().value_or("all"), !opt.isNegated());
					break;
				BPP_WARNING_LIST(BPP_WARNING_MAKE_SWITCH_CASE_TOGGLE)
				default:
				case GXGetOpt::Sentinel::UnrecognizedOption:
				case GXGetOpt::Sentinel::DisallowedNegation:
					throw std::invalid_argument(std::format("Unknown warning flag: '{}{}'", opt.getParsedPrefixString(), opt.getParsedOptionString()));
				}
		}
};


} // namespace bpp::ErrorHandling

#undef BPP_WARNING_GET_NAME
#undef BPP_WARNING_SET_DEFAULT
#undef BPP_WARNING_MAKE_GXGETOPT_OPTION
#undef BPP_WARNING_MAKE_SWITCH_CASE_TOGGLE
#undef BPP_WARNING_MAKE_SWITCH_CASE_TOGGLE_AS_ERROR
#undef BPP_WARNING_MAKE_SWITCH_CASE_GET_CLI_STRING

#undef BPP_WARNING_LIST
