/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

// Bash++ Language Server

#include <iostream>

#include <lsp/BashppServer.h>
#include <include/BashVersion.h>
#include <include/gxgetopt.h>

#include <version.h>
#include <updated_year.h>

int main(int argc, char* argv[]) {
	bpp::LSP::BashppServer server;

	using OptionParser = GXGetOpt::OptionParser<
		GXGetOpt::ParserCFG<>,
		GXGetOpt::Option<'b', "target-bash", "Set target Bash version (default: 5.2)", GXGetOpt::RequiredArgument, "version">,
		GXGetOpt::Option<'I', "include", "Add a directory to include path", GXGetOpt::RequiredArgument, "path">,
		GXGetOpt::Option<'W', "warn", "Enable/disable specific warnings\nSee the manual for a list of available warnings", GXGetOpt::RequiredArgument, "warning">,
		GXGetOpt::Option<'j', "threads", "Number of threads to use for parsing and analysis (default: number of CPU cores)", GXGetOpt::RequiredArgument, "num_threads">,
		GXGetOpt::Option<'l', "log", "Log messages to the specified file", GXGetOpt::RequiredArgument, "file">,
		GXGetOpt::Option<'h', "help", "Show this help message", GXGetOpt::NoArgument>,
		GXGetOpt::Option<'v', "version", "Show version information", GXGetOpt::NoArgument>,
		GXGetOpt::Option<1001, "stdio", "Use standard input/output for communication (default)", GXGetOpt::NoArgument>
	>;

	static constinit OptionParser parser;

	constexpr const char* help_intro = "Bash++ Language Server " bpp_compiler_version "\n"
		"Usage: bpp-lsp [options]\n"
		"This program should be used via an editor plugin rather than invoked directly.\n"
		"Options:\n";

	constexpr const char* version_string = "Bash++ Language Server " bpp_compiler_version "\n"
		"Copyright (C) 2024-" bpp_compiler_updated_year " Andrew S. Rightenburg\n"
		"\n"
		"This program is free software; you can redistribute it and/or modify\n"
		"it under the terms of the GNU General Public License as published by\n"
		"the Free Software Foundation; either version 3 of the License, or\n"
		"(at your option) any later version.\n"
		"\n"
		"This program is distributed in the hope that it will be useful,\n"
		"but WITHOUT ANY WARRANTY; without even the implied warranty of\n"
		"MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the\n"
		"GNU General Public License for more details.\n"
		"\n"
		"You should have received a copy of the GNU General Public License\n"
		"along with this program. If not, see http://www.gnu.org/licenses/.\n";

	parser.setInputSource(argc, argv);

	while (auto arg = parser.next()) {
		switch (arg.getShortOption()) {
			case 'h':
				std::cout << help_intro << OptionParser::getHelpString();
				return 0;
			case 'I':
				server.addIncludePath(std::string(arg.getArgument().value()));
				break;
			case 'b':
				try {
					server.setTargetBashVersion(BashVersion(arg.getArgument().value()));
				} catch (const std::exception& e) {
					std::cerr << "Invalid Bash version: " << arg.getArgument().value() << std::endl
						<< "Expected format: <major>[.<minor>] (e.g., 5.2)" << std::endl;
					return 1;
				}
				break;
			case 'W':
				try {
					server.addWarningOption(arg.getArgument().value());
				} catch (const std::exception& e) {
					std::cerr << "Invalid warning option: " << arg.getArgument().value() << std::endl
						<< "See the manual for a list of available warnings" << std::endl;
					return 1;
				}
				break;
			case 'v':
				std::cout << version_string << std::flush;
				return 0;
			case 'l':
				try {
					server.setLogFile(std::string(arg.getArgument().value()));
				} catch (const std::exception& e) {
					std::cerr << "Error setting log file: " << e.what() << std::endl;
					return 1;
				}
				break;
			case 'j':
				try {
					std::size_t num_threads = std::stoul(std::string(arg.getArgument().value()));
					if (num_threads == 0) {
						std::cerr << "Number of threads must be greater than 0." << std::endl;
						return 1;
					}
					server.setThreadCount(num_threads);
				} catch (const std::runtime_error& e) {
					std::cerr << "Error: " << e.what() << std::endl;
					return 1;
				} catch (const std::exception& e) {
					std::cerr << "Invalid number of threads: " << arg.getArgument().value() << std::endl;
					return 1;
				}
				break;
			case 1001: // --stdio, ignore
				break;
			case GXGetOpt::Sentinel::NonOptionArgument:
				std::cerr << "bpp-lsp: Warning: Positional argument '" << arg.getArgument().value() << "' ignored" << std::endl;
				break;
			case GXGetOpt::Sentinel::MissingRequiredArgument:
				std::cerr << "bpp-lsp: Option '-" << (arg.isLongOption() ? "-" : "") << arg.getParsedOptionString() << "' requires an argument\n"
					<< "Try 'bpp-lsp --help' for more information." << std::endl;
				return 1;
			case GXGetOpt::Sentinel::UnrecognizedOption:
			default:
				std::cerr << "bpp-lsp: Unrecognized option '-" << (arg.isLongOption() ? "-" : "") << arg.getParsedOptionString() << "'\n"
					<< "Try 'bpp-lsp --help' for more information." << std::endl;
				return 1;
		}
	}
	std::cerr << "Client connected, running..." << std::endl;
	server.log("Defaulting to standard input/output for communication.");

	server.mainLoop();
	server.cleanup();
	return 0;
}
