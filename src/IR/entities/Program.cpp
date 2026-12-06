/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "Program.h"
#include <IR/entities/Class.h>
#include <IR/entities/expressions/bpp/IncludeStatement.h>

#include <error/InternalError.h>

namespace bpp::IR {

std::expected<const Class*, NameConflictError> Program::addClass(std::unique_ptr<Class> class_entity) {
	// If this class was pre-registered, remove it from the preregistered list, since it is now being fully defined
	preregistered_class = nullptr;

	if (classes.find(class_entity->viewName())) return std::unexpected(NameConflictError::EXISTING_CLASS);
	if (getObject(class_entity->getName())) return std::unexpected(NameConflictError::EXISTING_OBJECT);

	const auto* res = classes.add(std::move(class_entity));
	if (!res) return std::unexpected(NameConflictError::EXISTING_CLASS);
	return res;
}

void Program::preregisterClass(Class* class_entity) {
	bpp_assert(class_entity != nullptr, "Class pointer is null");
	preregistered_class = class_entity;
}

Class* Program::getClass(const std::string& name, std::size_t max_visible_index) const {
	Class* res = classes.find(name, max_visible_index);
	if (res) return res;

	// If not found in the owned classes, check the preregistered classes
	if (preregistered_class && preregistered_class->getName() == name) {
		if (max_visible_index <= classes.size()) return nullptr; // The preregistered class is not visible at this index
		return preregistered_class;
	}
	return nullptr;
}

std::vector<Class*> Program::getAllKnownClasses() const {
	std::vector<Class*> result;
	result.reserve(classes.size() + 1);
	std::transform(classes.view_entities().begin(), classes.view_entities().end(), std::back_inserter(result), [](const std::unique_ptr<Class>& class_ptr) { return class_ptr.get(); });
	if (preregistered_class) result.push_back(preregistered_class);
	return result;
}

std::size_t Program::getNumberOfKnownClasses() const {
	return classes.size() + (preregistered_class ? 1 : 0);
}

void Program::collectEntityReferences() {
	auto mirror_references_normal = [this]<ReferenceableEntity T>(const T* entity) {
		if (!entity) return;
		const auto& definition = entity->getDefinitionPosition();
		if (definition) file_data[definition->source_file].entity_references.insert(definition->start, definition->end, entity);
		for (const auto& ref : entity->getReferencePositions()) {
			file_data[ref.source_file].entity_references.insert(ref.start, ref.end, entity);
		}
	};

	auto mirror_references_include = [this](const IncludeStatement* entity) {
		if (!entity) return;
		// Do not mirror the definition position.
		for (const auto& ref : entity->getReferencePositions()) {
			file_data[ref.source_file].entity_references.insert(ref.start, ref.end, entity);
		}
	};

	auto mirror_references_method = [mirror_references_normal](const Method* entity) {
		mirror_references_normal(entity);
		for (const auto& [idx, param] : entity->getParameters()) {
			mirror_references_normal(param);
		}
	};

	auto mirror_references_class = [mirror_references_normal, mirror_references_method](const Class* entity) {
		mirror_references_normal(entity);
		mirror_references_normal(entity->getThisPtr());
		mirror_references_normal(entity->getSuperPtr());
		for (const auto& datamember : entity->getAllDatamembers()) {
			mirror_references_normal(datamember.get());
		}
		for (const auto& method : entity->getAllMethods()) {
			mirror_references_method(method.get());
		}
	};

	// 1. Mirror references for all classes and their members

	for (const auto& cls : classes.view_entities()) {
		mirror_references_class(cls.get());
	}

	// 2. Mirror references for all global-scope (Program-owned) objects

	for (const auto& obj : local_objects.view_entities()) {
		mirror_references_normal(obj.get());
	}

	// 3. Mirror references for all @include statements
	for (const auto* include_entity : include_statements) {
		mirror_references_include(include_entity);
	}

	// 4. Iterate over every "local scope", and mirror references for all objects owned by that local scope
	// Copy the "getAllSourceFiles()" view into a vector, since we can't iterate over it while also mutating the underlying map
	auto source_files_view = getAllSourceFiles();
	std::vector<std::filesystem::path> source_files(source_files_view.begin(), source_files_view.end());
	for (const auto& source_file : source_files) {
		// Copy the viewAllEntities() view, for the same reason as above
		auto entities_view = file_data[source_file].context_entities.viewAllEntities();
		std::vector<const Entity*> entities(entities_view.begin(), entities_view.end());
		for (const auto* ctx : entities) {
			if (!ctx || !ctx->is<LocalScope>()) continue;
			const auto* code_entity = static_cast<const LocalScope*>(ctx);
			for (const auto& obj : code_entity->getLocalObjects().view_entities()) {
				mirror_references_normal(obj.get());
			}
		}
	}
}

bpp::CodeGen::CodeSegment Program::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp::CodeGen::CodeSegment code;

	code.add_pre_code("#!/usr/bin/env bash\n");

	for (const auto& class_entity : classes.view_entities()) {
		code.absorb_all_to_main(class_entity->generateCode(state));
	}

	if (!state->library_mode) code.absorb_all_to_main(createScopeFrame(state, false));
	code.absorb_all_to_main(CodeEntity::generateCode(state));
	if (!state->library_mode) code.absorb_all_to_main(destroyScopeFrame(state));

	if (!state->requires_global_object_stack && state->library_mode) {
		code.add_pre_code("if ! type bpp____destroy_objectStack &>/dev/null; then\nbpp____destroy_objectStack() { return 0; }\nfi\n");
		// Why?
		// Suppose two files, A and B, are compiled separately, and 'A' dynamically includes 'B'.
		// File A instantiates a stack-like object, which registers itself in the global object stack.
		// File B does NOT instantiate any stack-like objects, and therefore does not require the global object stack.
		// File B nevertheless contains an early-exit path (inside a function, or a method) that calls 'exit'
		//
		// Because we can't know (at the time of compiling file B) whether the "full program" (file A + file B) will have a global object stack,
		// we have to just call the destroy_objectStack function anyway, even though file B itself doesn't require it.
		//
		// So, just in case the full program doesn't require a global object stack, we add a no-op destroy_objectStack function here,
		// so that we don't get any "command not found" errors.
		//
		// This only applies if we're compiling a dynamic library (library_mode = true)
		// If a standalone program, then state->requires_global_object_stack is definitive.
	}

	code.absorb_all_to_pre(this->global_object_stack_function->generateCode(state, state->requires_global_object_stack));

	if (!state->scope_frames.empty()) code.add_pre_code("declare -a __scopeFrames\n");

	if (state->target_bash_version < BashVersion{5, 3}) {
		code.absorb_all_to_pre(this->supershell_function->generateCode(state, state->requires_supershell_function));
	} // Bash>=5.3 has a native supershell implementation, skip adding our own

	code.absorb_all_to_pre(this->vtable_lookup_function->generateCode(state, state->requires_vtable_lookup_function));
	code.absorb_all_to_pre(this->dynamic_cast_function->generateCode(state, state->requires_dynamic_cast_function));
	code.absorb_all_to_pre(this->typeof_function->generateCode(state, state->requires_typeof_function));
	code.absorb_all_to_pre(this->repeat_function->generateCode(state, state->requires_repeat_function));

	return code;
}

PRETTYPRINT_IMPLEMENTATION(Program, {
	for (const auto& class_entity : classes.view_entities()) {
		class_entity->prettyPrint(os, indentation_level);
	}
	CodeEntity::prettyPrint(os, indentation_level);
	return os;
})

} // namespace bpp::IR
