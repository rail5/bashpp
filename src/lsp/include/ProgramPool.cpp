/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <fstream>
#include <set>
#include <unordered_set>

#include "ProgramPool.h"

#include <AST/Parser.h>
#include <AST/Listener/Listener.h>

#include <IR/entities/Program.h>

namespace bpp::LSP {

ProgramPool::ProgramPool(std::size_t max_programs) : max_programs(max_programs) {
	// Initialize the program pool with a maximum number of programs
	programs.reserve(max_programs);
}

void ProgramPool::addIncludePath(const std::filesystem::path& path) {
	include_paths.push_back(path);
}

void ProgramPool::addWarningOption(std::string_view warning_option) {
	warning_options.parse(warning_option);
}

void ProgramPool::setUTF16Mode(bool mode) {
	utf16_mode = mode;
}

bool ProgramPool::getUTF16Mode() const {
	return utf16_mode;
}

void ProgramPool::setTargetBashVersion(const BashVersion& version) {
	target_bash_version = version;
}

void ProgramPool::setUnsavedFileContents(const std::filesystem::path& file_path, const std::string& contents) {
	{
		std::lock_guard<std::recursive_mutex> lock(pool_mutex);
		unsaved_changes[file_path] = contents;
	}
	update_snapshot();
}

void ProgramPool::removeUnsavedFileContents(const std::filesystem::path& file_path) {
	{
		std::lock_guard<std::recursive_mutex> lock(pool_mutex);
		auto it = unsaved_changes.find(file_path);
		if (it != unsaved_changes.end()) {
			unsaved_changes.erase(it);
		}
	}
	update_snapshot();
}

std::string ProgramPool::getFileContents(const std::filesystem::path& file_path) {
	// If a copy exists in unsaved_changes, return that
	// Otherwise, read from the file on disk
	{
		std::lock_guard<std::recursive_mutex> lock(pool_mutex);
		auto it = unsaved_changes.find(file_path);
		if (it != unsaved_changes.end()) {
			return it->second;
		}
	}

	// Read from disk
	std::ifstream file_stream(file_path);
	if (!file_stream.is_open()) {
		return ""; // Could not open file
	}
	std::string contents((std::istreambuf_iterator<char>(file_stream)), std::istreambuf_iterator<char>());
	return contents;
}

void ProgramPool::_remove_oldest_program() {
	_remove_program(0);
}

void ProgramPool::update_snapshot() {
	auto new_snapshot = std::make_unique<Snapshot>();
	{
		std::lock_guard<std::recursive_mutex> lock(pool_mutex);
		new_snapshot->programs_snapshot = programs;
		new_snapshot->program_indices_snapshot = program_indices;
		new_snapshot->open_files_snapshot = open_files;
		new_snapshot->unsaved_changes_snapshot = unsaved_changes;
	}
	{
		std::lock_guard<std::recursive_mutex> lock(snapshot_mutex);
		snapshot = std::move(new_snapshot);
	}
}

ProgramPool::Snapshot ProgramPool::load_snapshot() const {
	std::lock_guard<std::recursive_mutex> lock(snapshot_mutex);
	// Return a copy of the current snapshot
	return *snapshot;
}

void ProgramPool::_remove_program(std::size_t index) {
	std::lock_guard<std::recursive_mutex> lock(pool_mutex);
	if (index >= programs.size()) return; // Invalid index

	auto program = programs[index];
	if (program != nullptr) {
		// Close all files associated with this program
		for (const auto& file_path : program->getAllSourceFiles()) {
			open_files.erase(file_path); // Remove the file from the open files map
		}
	}

	// Remove the program at the specified index
	programs.erase(programs.begin() + static_cast<std::vector<std::shared_ptr<bpp::IR::Program>>::difference_type>(index));

	// Update the program indices
	for (auto& [filePath, indices] : program_indices) {
		std::erase(indices, index); // Remove the index of the removed program

		std::transform(indices.begin(), indices.end(), indices.begin(), [index](std::size_t i) {
			return (i > index) ? (i - 1) : i; // Decrement indices of all programs after the removed one
		});
	}
	std::erase_if(program_indices, [](const auto& pair) { return pair.second.empty(); }); // Clean up any file paths with no associated programs
}

std::shared_ptr<bpp::IR::Program> ProgramPool::_parse_program(const std::filesystem::path& file_path) {
	try {
		bpp::AST::Listener listener;
		listener.setSourceFile(file_path);
		listener.setWarningOptions(warning_options);
		listener.setIncludePaths(include_paths);
		listener.setUTF16Mode(utf16_mode);
		listener.setReplacementFileContents(unsaved_changes); // Provide the unsaved changes to the listener
		// This tells it to use the unsaved changes instead of reading from disk when parsing the program
		listener.indexSourceFiles(); // Explicitly request that source files should be indexed for the language server

		bpp::AST::Parser parser;
		parser.setUTF16Mode(utf16_mode);

		if (unsaved_changes.contains(file_path)) {
			parser.setInputFromStringContents(unsaved_changes[file_path], file_path);
		} else {
			parser.setInputFromFilePath(file_path);
		}

		parser.parse();
		auto program = parser.release_program();
		listener.setHasErrors(!parser.get_errors().empty());
		if (program == nullptr) {
			program = std::make_unique<bpp::AST::Program>(); // Parsing failed
		}

		// Walk the tree
		listener.walk(program.get());
		std::shared_ptr<bpp::IR::Program> ir_program = listener.release_program();

		// Propagate parser errors to diagnostics in the IR::Program entity
		for (const auto& e : parser.get_errors()) {
			ir_program->addDiagnostic(file_path, e);
		}

		return ir_program;
	} catch (const std::exception& e) {
		std::cerr << "Error while parsing program: " << e.what() << std::endl;
		return nullptr; // Return nullptr if parsing fails
	} catch (...) {
		std::cerr << "Unknown error while parsing program." << std::endl;
		return nullptr; // Return nullptr if parsing fails
	}
}

std::shared_ptr<bpp::IR::Program> ProgramPool::getProgram(const std::filesystem::path& file_path, bool jump_queue) {
	if (jump_queue) {
		// Jump the queue:
		// Skip getting a lock on the pool's main state, since we're not modifying it
		// Instead, read from the snapshot
		// And REFUSE to modify the pool if the file isn't already in it
		Snapshot snapshot_copy = load_snapshot();
		if (!snapshot_copy.program_indices_snapshot.contains(file_path)) return nullptr;

		// Many different programs may be associated with this file path
		// We just return the first one, which should be as good as any other
		// TODO(@rail5): Review this decision in the future
		const std::vector<std::size_t>& indices = snapshot_copy.program_indices_snapshot[file_path];
		if (indices.empty()) return nullptr; // No programs associated with this file path, shouldn't happen since we checked contains() but just in case
		return snapshot_copy.programs_snapshot[indices[0]];
	}

	std::shared_ptr<bpp::IR::Program> new_program = nullptr;
	{
		std::lock_guard<std::recursive_mutex> lock(pool_mutex);

		// Check if the program is already in the pool
		if (program_indices.contains(file_path)) {
			const std::vector<std::size_t>& indices = program_indices[file_path];
			if (!indices.empty()) return programs[indices[0]]; // Return the first program associated with this file path
		}

		// If the pool is full, remove the oldest program
		if (programs.size() >= max_programs) _remove_oldest_program();

		// Create a new program and add it to the pool
		new_program = _parse_program(file_path);
		if (new_program == nullptr) return nullptr; // Return nullptr if parsing fails

		programs.push_back(new_program);
		std::size_t index = programs.size() - 1;
		for (const auto& path : new_program->getAllSourceFiles()) {
			auto& indices_for_path = program_indices[path];
			if (!std::ranges::contains(indices_for_path, index)) {
				indices_for_path.push_back(index); // Map the file path to the program index
			}
		}

		open_files[file_path] = true; // Mark the file as open

		// If the main source file of any earlier programs is *included* in this program,
		// we can remove those earlier programs from the pool, effectively subsuming them
		// into this new program, since this new program's AST contains *all* of the
		// information in the earlier programs and more.
		for (std::size_t i = 0; i < programs.size() - 1; i++) {
			std::shared_ptr<bpp::IR::Program> program = programs[i];
			if (program == nullptr) continue;
			const auto& main_source_file = program->getSourceFile();
			if (std::ranges::contains(new_program->getAllSourceFiles(), main_source_file) && main_source_file != file_path) {
				_remove_program(i);
				i--; // Decrement i to account for the removed program
			}
		}
	}

	update_snapshot();

	return new_program;
}

std::vector<std::shared_ptr<bpp::IR::Program>> ProgramPool::getProgramsForFile(const std::filesystem::path& file_path, bool jump_queue) {
	if (jump_queue) {
		// Jump the queue:
		// Skip getting a lock on the pool's main state, since we're not modifying it
		// Instead, read from the snapshot
		// And REFUSE to modify the pool if the file isn't already in it
		Snapshot snapshot_copy = load_snapshot();
		if (!snapshot_copy.program_indices_snapshot.contains(file_path)) return {}; // No programs associated with this file path

		std::vector<std::shared_ptr<bpp::IR::Program>> programs_for_file;
		const std::vector<std::size_t>& indices = snapshot_copy.program_indices_snapshot[file_path];
		programs_for_file.reserve(indices.size());
		for (std::size_t index : indices) {
			programs_for_file.push_back(snapshot_copy.programs_snapshot[index]);
		}
		return programs_for_file;
	}

	std::vector<std::shared_ptr<bpp::IR::Program>> programs_for_file;
	{
		std::lock_guard<std::recursive_mutex> lock(pool_mutex);

		if (program_indices.contains(file_path)) {
			const std::vector<std::size_t>& indices = program_indices[file_path];
			programs_for_file.reserve(indices.size());
			for (std::size_t index : indices) {
				programs_for_file.push_back(programs[index]);
			}
			return programs_for_file; // Return all programs associated with this file path
		}

		// If we get here, there are no programs associated with this file path, so we create a new one
		auto new_program = getProgram(file_path, jump_queue);
		if (new_program != nullptr) {
			programs_for_file.push_back(new_program);
		}
	}
	return programs_for_file;
}

bool ProgramPool::hasProgram(const std::filesystem::path& file_path) {
	// Scan the SNAPSHOT for the program
	Snapshot snapshot_copy = load_snapshot();
	const auto& program_indices_snapshot = snapshot_copy.program_indices_snapshot;
	return program_indices_snapshot.contains(file_path);
}



std::vector<std::shared_ptr<bpp::IR::Program>> ProgramPool::reparsePrograms(const std::filesystem::path& file_path) {
	if (!hasProgram(file_path)) return { getProgram(file_path) }; // If it doesn't exist, create it

	std::vector<std::shared_ptr<bpp::IR::Program>> successful_reparses;
	{
		std::lock_guard<std::recursive_mutex> lock(pool_mutex);
		// There are programs associated with this file, so we need to re-parse all of them
		std::vector<std::size_t> indices = program_indices[file_path];
		for (std::size_t index : indices) {
			std::string main_source_file = programs[index]->getSourceFile();

			auto new_program = _parse_program(main_source_file);
			if (new_program != nullptr) {
				successful_reparses.push_back(new_program);
				programs[index] = new_program;

				// The new AST may reference a different set of source files than the old AST,
				// so we need to update the program_indices map accordingly
				// First, remove all references to this program index from all file paths
				for (auto& [filePath, indices] : program_indices) {
					std::erase(indices, index);
				}
				// Then, add references to this program index for all file paths referenced by the new AST
				for (const auto& path : new_program->getAllSourceFiles()) {
					auto& indices_for_path = program_indices[path];
					if (!std::ranges::contains(indices_for_path, index)) {
						indices_for_path.push_back(index); // Map the file path to the program index
					}
				}
				// Finally, clean up any file paths that no longer have any programs associated with them
				std::erase_if(program_indices, [](const auto& pair) { return pair.second.empty(); });
			}
		}
	}
	update_snapshot();

	return successful_reparses;
}

std::vector<std::shared_ptr<bpp::IR::Program>> ProgramPool::reparsePrograms(
	const std::unordered_map<std::filesystem::path, std::string>& updated_files
) {
	if (updated_files.empty()) return {};

	std::vector<std::shared_ptr<bpp::IR::Program>> successful_reparses;
	std::vector<std::filesystem::path> files_without_programs;
	{
		std::lock_guard<std::recursive_mutex> lock(pool_mutex);

		// Install every latest snapshot before parsing any affected program.
		for (const auto& [file_path, contents] : updated_files) {
			unsaved_changes[file_path] = contents;
		}

		std::set<std::size_t> affected_program_indices;
		for (const auto& [file_path, _] : updated_files) {
			auto it = program_indices.find(file_path);
			if (it == program_indices.end() || it->second.empty()) {
				files_without_programs.push_back(file_path);
				continue;
			}
			affected_program_indices.insert(it->second.begin(), it->second.end());
		}

		// Reparse the union of affected program indices, not once per changed file.
		// Replacing a program updates its dependency index for subsequent batches.
		for (const std::size_t index : affected_program_indices) {
			if (index >= programs.size() || programs[index] == nullptr) continue;

			const std::filesystem::path main_source_file = programs[index]->getSourceFile();
			auto new_program = _parse_program(main_source_file);
			if (new_program == nullptr) continue;

			successful_reparses.push_back(new_program);
			programs[index] = new_program;

			for (auto& [file_path, indices] : program_indices) {
				std::erase(indices, index);
			}
			for (const auto& path : new_program->getAllSourceFiles()) {
				auto& indices_for_path = program_indices[path];
				if (!std::ranges::contains(indices_for_path, index)) {
					indices_for_path.push_back(index);
				}
			}
			std::erase_if(program_indices, [](const auto& pair) { return pair.second.empty(); });
		}
	}
	update_snapshot();

	// Preserve the single-file behavior for changed files that did not yet belong to
	// any pooled program. A prior reparse may have made such a file a dependency, so
	// query the updated index before creating a new root program.
	std::unordered_set<const bpp::IR::Program*> included_programs;
	for (const auto& program : successful_reparses) {
		if (program != nullptr) included_programs.insert(program.get());
	}
	for (const auto& file_path : files_without_programs) {
		for (const auto& program : getProgramsForFile(file_path)) {
			if (program != nullptr && included_programs.insert(program.get()).second) {
				successful_reparses.push_back(program);
			}
		}
	}

	return successful_reparses;
}

std::vector<const bpp::IR::Entity*> ProgramPool::findAllEntitiesForSymbol(const bpp::IR::SourceLocation& location) const {
	std::vector<const bpp::IR::Entity*> result;
	result.reserve(programs.size());
	Snapshot snapshot_copy = load_snapshot();
	for (const auto& program : snapshot_copy.programs_snapshot) {
		for (const auto& entity : program->getReferencedEntities(location)) {
			if (entity) result.push_back(entity);
		}
	}
	result.shrink_to_fit();
	return result;
}

std::shared_ptr<bpp::IR::Program> ProgramPool::getProgramForEntity(const bpp::IR::Entity* entity) const {
	Snapshot snapshot_copy = load_snapshot();
	const auto* containing_program = entity->getContainingProgram();
	if (containing_program == nullptr) return nullptr;
	for (const auto& program : snapshot_copy.programs_snapshot) {
		if (program.get() == containing_program) return program;
	}
	return nullptr; // No program found for the given entity
}

void ProgramPool::openFile(const std::filesystem::path& file_path) {
	{
		std::lock_guard<std::recursive_mutex> lock(pool_mutex);
		auto it = program_indices.find(file_path);
		if (it == program_indices.end()) {
			// Invalid request to 'open file', ignore
			return;
		}

		open_files[file_path] = true; // Mark the file as open
	}
	update_snapshot();
}

void ProgramPool::closeFile(const std::filesystem::path& file_path) {
	{
		std::lock_guard<std::recursive_mutex> lock(pool_mutex);

		if (!open_files.contains(file_path)) return;

		open_files.erase(file_path); // Remove the file from the open files map

		// Now, find all of the programs associated with this file
		if (!program_indices.contains(file_path)) return;

		std::vector<std::size_t> indices = program_indices[file_path];
		std::sort(indices.rbegin(), indices.rend()); // Sort in reverse order so we can remove programs without invalidating indices of programs we haven't removed yet

		for (std::size_t index : indices) {
			// For each program:
			// Check if it's associated with any other files that are still open
			bool program_still_has_some_files_open = false;

			for (const auto& source_file : programs[index]->getAllSourceFiles()) {
				if (open_files.contains(source_file)) {
					program_still_has_some_files_open = true;
					break; // At least one file is still open, so we don't remove the program
				}
			}
			// If none of this program's files are still open,
			// we can remove it from the pool to free up memory
			if (!program_still_has_some_files_open) _remove_program(index);
		}
	}
	update_snapshot();
}

void ProgramPool::clean() {
	{
		std::lock_guard<std::recursive_mutex> lock(pool_mutex);
		programs.clear();
		program_indices.clear();
		open_files.clear();
	}
	update_snapshot(); // Update the snapshot after cleaning
}

} // namespace bpp::LSP
