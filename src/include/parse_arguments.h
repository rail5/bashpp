/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <iostream>
#include <string>
#include <cstring>
#include <vector>
#include <optional>
#include <filesystem>
#include <memory>
#include <unistd.h>

#include <error/WarningOptions.h>
#include <IR/OptimizationOptions.h>
#include <include/BashVersion.h>
#include <include/OutputStream.h>
#include <include/gxgetopt.h>

#include <version.h>
#include <updated_year.h>

constexpr const char* copyright = "Copyright (C) 2024-"
	bpp_compiler_updated_year
	" Andrew S. Rightenburg\n\n"
	"This program is free software; you can redistribute it and/or modify\n"
	"it under the terms of the GNU General Public License as published by\n"
	"the Free Software Foundation; either version 3 of the License, or\n"
	"(at your option) any later version.\n\n"
	"This program is distributed in the hope that it will be useful,\n"
	"but WITHOUT ANY WARRANTY; without even the implied warranty of\n"
	"MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the\n"
	"GNU General Public License for more details.\n\n"
	"You should have received a copy of the GNU General Public License\n"
	"along with this program. If not, see http://www.gnu.org/licenses/.\n";

constexpr const char* help_intro = 
	"Usage: bpp [options] [file] ...\n"
	"If no file is specified, read from stdin\n"
	"All arguments after the file are passed to the compiled program\n"
	"Options:\n";

using OptionParser = GXGetOpt::OptionParser<
	GXGetOpt::ParserCFG<>,
	GXGetOpt::Option<'o', "output", "Specify output file (default: run on exit)", GXGetOpt::RequiredArgument, "file">,
	GXGetOpt::Option<'b', "target-bash", "Compile to Bash version (default: 5.2)", GXGetOpt::RequiredArgument, "version">,
	GXGetOpt::Option<'I', "include", "Add directory to include path", GXGetOpt::RequiredArgument, "directory">,
	GXGetOpt::Option<'L', "library", "Compile as a library for dynamic linking (do not destroy global object stack, certain optimizations disabled)", GXGetOpt::NoArgument>,
	GXGetOpt::Option<'W', "warn", "Enable/disable specific warnings\nSee --help=warnings for a list of available warnings", GXGetOpt::RequiredArgument, "warning">,
	GXGetOpt::Option<'O', "optimize", "Set optimization level (0-2, default: 1)", GXGetOpt::RequiredArgument, "level">,
	GXGetOpt::Option<'f', "flag", "Enable/disable specific optimization flags\nSee --help=optimizer for a list of available flags", GXGetOpt::RequiredArgument, "flag">,
#ifndef NDEBUG
	GXGetOpt::Option<'t', "tokens", "Display tokens from lexer (do not compile program)", GXGetOpt::NoArgument>,
	GXGetOpt::Option<'p', "parse-tree", "Display parse tree (do not compile program)", GXGetOpt::NoArgument>,
	GXGetOpt::Option<'e', "entity-tree", "Display entity tree (do not compile program)", GXGetOpt::NoArgument>,
#endif
	GXGetOpt::Option<'v', "version", "Display version information and exit", GXGetOpt::NoArgument>,
	GXGetOpt::Option<'h', "help", "Display help message and exit\nAvailable topics: warnings, optimizer", GXGetOpt::OptionalArgument, "topic">
>;

/**
 * @class Arguments
 * @brief Represents the parsed command-line arguments given to the compiler
 *
 * This struct holds the parsed command-line arguments for the Bash++ compiler.
 * It includes options for input/output files, target Bash version, include paths,
 * warning suppression, and flags for displaying tokens or parse trees.
 * 
 */
class Arguments {
	private:
		std::span<const char* const>         m_program_arguments;
		std::optional<std::filesystem::path> m_input_file;
		std::optional<std::filesystem::path> m_output_file;
		BashVersion                          m_target_bash_version = {5, 2}; // Default to Bash 5.2
		std::vector<std::filesystem::path>   m_include_paths;
		bpp::ErrorHandling::WarningOptions   m_warning_options;
		bpp::IR::OptimizationOptions         m_optimization_options;
		bool                                 f_library_mode = false; // Whether we're compiling a dynamic library or standalone program
	#ifndef NDEBUG
		bool f_display_tokens = false;
		bool f_display_parse_tree = false;
		bool f_display_entity_tree = false;
	#endif
		bool f_run_on_exit = true;
		bool f_exit_early = false; // Exit early if the request is just -h/--help or -v/--version

	public:
		/**
		 * @brief Sets the program arguments to be passed to the compiled program
		 *
		 * The program arguments are all of the arguments provided after the input file.
		 *   e.g.: `bpp -a -b -c source.bpp -x -y -z`
		 *   In this case, `-x -y -z` are the program arguments (passed to the compiled program)
		 *
		 * The argv pointers are expected to be borrowed from the original argv passed to main
		 * 
		 * @param argc The count of program arguments
		 * @param argv The array of program argument strings (borrowed from main's argv)
		 */
		void set_program_arguments(int argc, const char* const* argv) {
			this->m_program_arguments = std::span<const char* const>{argv, static_cast<std::size_t>(argc)};
		}
		const std::span<const char* const>& program_arguments() const {
			return this->m_program_arguments;
		}

		/**
		 * @brief Sets the input file for the compiler
		 *
		 * If no input file is set, the compiler will read from stdin.
		 * The method verifies that the provided input file exists and is a regular file.
		 * 
		 * @param input_file The path to the input file to compile
		 * @throws std::runtime_error if the input file does not exist or is not a regular file
		 */
		void set_input_file(std::string_view input_file) {
			if (input_file == "-") return; // If '-' is given, read from stdin (default behavior if no input file is specified)
			// Verify that the file exists and is a regular file
			if (!std::filesystem::exists(input_file)) {
				throw std::runtime_error("Source file '" + std::string(input_file) + "' does not exist");
			}
			if (!std::filesystem::is_regular_file(input_file)) {
				throw std::runtime_error("Source file '" + std::string(input_file) + "' is not a regular file");
			}
			this->m_input_file = std::filesystem::canonical(input_file);
		}
		const std::optional<std::filesystem::path>& input_file() const {
			return this->m_input_file;
		}

		/**
		* @brief Parses a given output_file argument and updates the Arguments object accordingly.
		*
		* If '-' is given, compiled code will be written to stdout.
		* Otherwise, the output file path is resolved and verified for write permissions.
		* Exceptions are thrown if the output file is invalid or not writable.
		* 
		* @param output_file_arg The output file argument string to parse
		* @throws std::runtime_error if the output file argument is invalid or not writable
		*/
		void set_output_file(std::string_view output_file_arg) {
			if (output_file_arg == "-") return; // If '-' is given, compiled code will be written to stdout

			std::filesystem::path output_file;
			if (std::filesystem::path(output_file_arg).is_relative()) {
				output_file = std::filesystem::current_path() / output_file_arg;
			} else {
				output_file = output_file_arg;
			}

			// Check if we have permission to write to the specified output file
			// If the file exists, verify write access; if it doesn't, verify write access on its parent directory
			try {
				if (std::filesystem::exists(output_file)) {
					if (access(output_file.c_str(), W_OK) != 0) {
						throw std::runtime_error("No write permission for output file '" + output_file.string() + "'");
					}
				} else {
					std::filesystem::path parent_path = std::filesystem::path(output_file).parent_path();
					if (!std::filesystem::exists(parent_path) || !std::filesystem::is_directory(parent_path)) {
						throw std::runtime_error("Parent directory of output file '" + output_file.string() + "' does not exist or is not a directory");
					}
					if (access(parent_path.c_str(), W_OK) != 0) {
						throw std::runtime_error("No write permission for parent directory of output file '" + output_file.string() + "'");
					}
				}
			} catch (const std::exception& e) {
				throw std::runtime_error(std::string("Could not verify write permission for output file '") + output_file.string() + "': " + e.what());
			}

			this->m_output_file = output_file;
		}
		const std::optional<std::filesystem::path>& output_file() const {
			return this->m_output_file;
		}

		/**
		 * @brief Parses a given target Bash version argument and updates the Arguments object accordingly.
		 *
		 * The version argument should be in the format "<major>.<minor>", e.g. "5.2".
		 * The method validates the format and updates the target_bash_version member.
		 * 
		 * @param version_arg The target Bash version argument string to parse
		 * @throws std::runtime_error if the version argument is in an invalid format
		 */
		void set_target_bash_version(std::string_view version_arg) {
			this->m_target_bash_version = BashVersion(version_arg);
		}
		const BashVersion& target_bash_version() const {
			return this->m_target_bash_version;
		}

		/**
		 * @brief Adds a directory to the include paths
		 *
		 * The include paths are directories that the compiler will search for included files.
		 * The last include path is always /usr/lib/bpp/stdlib/, which contains the standard library for Bash++.
		 * Additional include paths are searched in the order they are given, and all include paths are searched
		 *  before the standard library path, allowing users to override standard library files if needed.
		 * 
		 * @param path The directory path to add to the include paths
		 * @throws std::runtime_error if the provided path is not a directory
		 */
		void add_include_path(std::string_view path) {
			if (!std::filesystem::is_directory(path)) {
				throw std::runtime_error("Include path '" + std::string(path) + "' is not a directory");
			}
			this->m_include_paths.emplace_back(path);
		}
		const std::vector<std::filesystem::path>& include_paths() const {
			return this->m_include_paths;
		}

		void set_library_mode(bool library_mode) {
			this->f_library_mode = library_mode;
		}
		bool library_mode() const {
			return this->f_library_mode;
		}

		void add_warning_option(std::string_view warning_option) {
			m_warning_options.parse(warning_option);
		}
		const bpp::ErrorHandling::WarningOptions& warning_options() const {
			return this->m_warning_options;
		}

		void add_optimization_flag(std::string_view optimization_flag) {
			m_optimization_options.parse(optimization_flag);
		}
		void set_optimization_level(std::string_view optimization_level) {
			std::uint32_t level = 1;
			try {
				level = std::stoi(std::string(optimization_level));
			} catch (const std::exception& e) {
				throw std::runtime_error("Invalid optimization level: '" + std::string(optimization_level) + "'");
			}
			// Optimization level should fit within 8 bits
			if (level > 255) {
				throw std::runtime_error("Invalid optimization level: '" + std::string(optimization_level) + "' (must be between 0 and 255)");
			}
			m_optimization_options.set_optimization_level(static_cast<std::uint8_t>(level));
		}
		const bpp::IR::OptimizationOptions& optimization_options() const {
			return this->m_optimization_options;
		}

	#ifndef NDEBUG
		void set_display_tokens(bool display) {
			this->f_display_tokens = display;
		}
		bool display_tokens() const {
			return this->f_display_tokens;
		}

		void set_display_parse_tree(bool display) {
			this->f_display_parse_tree = display;
		}
		bool display_parse_tree() const {
			return this->f_display_parse_tree;
		}

		void set_display_entity_tree(bool display) {
			this->f_display_entity_tree = display;
		}
		bool display_entity_tree() const {
			return this->f_display_entity_tree;
		}
	#endif

		void set_exit_early(bool exit) {
			this->f_exit_early = exit;
		}
		bool exit_early() const {
			return this->f_exit_early;
		}

		void set_run_on_exit(bool run_on_exit) {
			this->f_run_on_exit = run_on_exit;
		}
		bool run_on_exit() const {
			return this->f_run_on_exit;
		}

		bool output_to_stdout() const {
			return !this->m_output_file.has_value() && !this->f_run_on_exit;
		}

		bool output_to_file() const {
			return this->m_output_file.has_value();
		}

		bool input_from_stdin() const {
			return !this->m_input_file.has_value();
		}
};

inline Arguments parse_arguments(int argc, char** argv) {
	Arguments args;
	OptionParser parser;

	parser.setInputSource(argc, argv);
	while (auto opt = parser.next()) {
		if (opt.getShortOption() == GXGetOpt::Sentinel::NonOptionArgument) {
			args.set_input_file(opt.getArgument().value());
			auto [new_argc, new_argv] = parser.getRemainingArgs<std::pair<int, const char* const*>>();
			args.set_program_arguments(new_argc, new_argv);
			break; // Stop parsing options after the first non-option argument (the input file)
		}
		switch (opt.getShortOption()) {
			default:
				std::cerr << "Bash++: Warning: Unhandled option '" << opt.getParsedOptionString() << "'" << std::endl;
				break;
			case GXGetOpt::Sentinel::UnrecognizedOption:
				throw std::invalid_argument(std::format("Unknown option '{}{}'", opt.getParsedPrefixString(), opt.getParsedOptionString()));
			case GXGetOpt::Sentinel::MissingRequiredArgument:
				throw std::invalid_argument(std::format("Option '{}{}' requires an argument", opt.getParsedPrefixString(), opt.getParsedOptionString()));
			case 'b':
				args.set_target_bash_version(opt.getArgument().value());
				break;
			case 'f':
				args.add_optimization_flag(opt.getArgument().value());
				break;
			case 'h':
			{
				std::cout << "Bash++ " << bpp_compiler_version << std::endl;
				auto topic = opt.getArgument().value_or("all");
				if (topic == "warnings") {
					std::cout << "Use -W<warning> to enable a warning, or -Wno-<warning> to disable a warning\n"
						<< "Available warnings:\n"
						<< bpp::ErrorHandling::WarningOptions::get_warnings_help_string();
				} else if (topic == "optimizer") {
					std::cout << "Use -O<level> to set optimization level (0-2, default: 1)\n"
						<< "Use -f<flag> to enable an optimization flag, or -fno-<flag> to disable a flag\n"
						<< "Available optimization flags:\n"
						<< bpp::IR::OptimizationOptions::get_optimizer_help_string();
				} else {
					std::cout << help_intro << OptionParser::getHelpString();
				}
				args.set_exit_early(true);
				return args;
				break;
			}
			case 'I':
				args.add_include_path(opt.getArgument().value());
				break;
			case 'L':
				args.set_library_mode(true);
				break;
			case 'o':
				args.set_run_on_exit(false);
				args.set_output_file(opt.getArgument().value());
				break;
			case 'O':
				args.set_optimization_level(opt.getArgument().value());
				break;
			case 'v':
				std::cout << "Bash++ " << bpp_compiler_version << std::endl << copyright;
				args.set_exit_early(true);
				return args;
				break;
			case 'W':
				args.add_warning_option(opt.getArgument().value());
				break;
		#ifndef NDEBUG
			case 't':
				args.set_display_tokens(true);
				break;
			case 'p':
				args.set_display_parse_tree(true);
				break;
			case 'e':
				args.set_display_entity_tree(true);
				break;
		#endif
		}
	}

	return args;
}

inline std::unique_ptr<bpp::CodeGen::OutputStream> determine_output_stream(Arguments* args) {
	auto output_stream = std::make_unique<bpp::CodeGen::OutputStream>(); // Defaults to stdout

	// Case 1: User wants to write compiled code to stdout
	if (args->output_to_stdout()) return output_stream;

	// Case 2: User wants to save compiled code to a file
	if (args->output_to_file()) {
		output_stream = std::make_unique<bpp::CodeGen::OutputFile>(args->output_file().value());
	}

	// Case 3: User wants to run the compiled code on exit
	// Write to a temporary file, which will be deleted after the program exits
	if (args->run_on_exit()) {
		output_stream = std::make_unique<bpp::CodeGen::TemporaryFile>();
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
		args->set_output_file(static_cast<bpp::CodeGen::TemporaryFile*>(output_stream.get())->path().string());
	}

	return output_stream;
}
