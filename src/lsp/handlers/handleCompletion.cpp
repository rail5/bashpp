/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <lsp/BashppServer.h>
#include <lsp/generated/CompletionRequest.h>

#include <IR/entities/Entity.h>
#include <IR/entities/Program.h>
#include <IR/entities/Class.h>
#include <IR/entities/Object.h>
#include <IR/entities/Method.h>
#include <IR/entities/DataMember.h>

namespace {

CompletionList handleATCompletion(const bpp::IR::Entity* context_entity, const CompletionList& default_completions) {
	if (!context_entity) return {};
	// Handle '@' completions
	// Suggest class names, object names, and standard operators like include or dynamic_cast
	CompletionList completion_list = default_completions;

	const auto& classes = context_entity->getAllKnownClasses();

	// Collect objects both foreign to & owned by the active entity into a single 'objects' map
	const auto& objects = context_entity->getAllKnownObjects();

	for (const auto* obj : objects) {
		if (obj == nullptr) continue;
		if (obj->getType() == nullptr) continue; // Skip primitive objects
		CompletionItem item;
		item.label = obj->getName();
		item.kind = CompletionItemKind::Variable;
		item.detail = "@" + obj->getType()->getName() + " " + obj->getName(); // As in: @ClassName objectName
		completion_list.items.push_back(item);
	}

	for (const auto& cls : classes) {
		if (cls == nullptr) continue;
		CompletionItem item;
		item.label = cls->getName();
		item.kind = CompletionItemKind::Class;
		item.detail = "@class " + cls->getName(); // As in: @class ClassName
		completion_list.items.push_back(item);
	}

	return completion_list;
}

CompletionList handleDOTCompletion(const bpp::IR::Entity* referenced_entity) {
	if (!referenced_entity) return {};
	// Handle '.' completions
	// Suggest method names and data members of the current object
	CompletionList completion_list;

	if (!referenced_entity->is<bpp::IR::Object>()) return {};
	const auto* obj = static_cast<const bpp::IR::Object*>(referenced_entity);
	if (!obj->getType()) return {};
	const auto* entity_class = obj->getType();
	auto entity_name = obj->viewName();

	for (const auto& method : entity_class->getAllMethods()) {
		if (method->getName().contains("__")) continue; // Skip system methods

		CompletionItem item;
		item.label = method->getName();
		item.kind = CompletionItemKind::Method;

		std::string detail;

		if (method->isVirtual()) {
			detail += "@virtual ";
		}

		switch (method->getScope()) {
			case bpp::IR::VisibilityScope::PUBLIC:
				detail += "@public ";
				break;
			case bpp::IR::VisibilityScope::PRIVATE:
			case bpp::IR::VisibilityScope::INACCESSIBLE:
				detail += "@private ";
				break;
			case bpp::IR::VisibilityScope::PROTECTED:
				detail += "@protected ";
				break;
		}

		detail += "@method " + method->getName();

		for (const auto& [index, param] : method->getParameters()) {
			if (param->getType() == nullptr) {
				detail += " $" + param->getName();
			} else {
				detail += std::format(" @{}* {}", param->getType()->getName(), param->getName());
			}
		}

		item.detail = detail;
		// Full example: @virtual @public @method methodName @ClassName* param1 $primitive_param2

		completion_list.items.push_back(item);
	}

	for (const auto& data_member : entity_class->getAllDatamembers()) {
		CompletionItem item;
		item.label = data_member->getName();
		item.kind = CompletionItemKind::Field;

		std::string detail = std::format("@{}.{} (", entity_name, data_member->getName());

		if (data_member->getType() == nullptr) {
			detail += "primitive";
			if (data_member->isArray()) detail += " array";
		} else {
			detail += "@" + data_member->getType()->getName();

			if (data_member->isPointer()) detail += "*";
		}
		detail += ")";

		item.detail = detail;
		// Full example: @objectName.dataMemberName (primitive)
		// Or: @objectName.dataMemberName (primitive array)
		// Or: @objectName.dataMemberName (@ClassName)
		// Or: @objectName.dataMemberName (@ClassName*)

		completion_list.items.push_back(item);
	}

	return completion_list;
}

} // anonymous namespace

GenericResponseMessage bpp::LSP::BashppServer::handleCompletion(const GenericRequestMessage& request) {
	CompletionRequestResponse response;
	response.id = request.id;
	CompletionRequest completion_request = request.toSpecific<CompletionParams>();

	auto uri = validateURI(completion_request.params.textDocument.uri);
	if (uri.empty()) {
		log("Invalid URI in completion request: ", completion_request.params.textDocument.uri);
		response.result = nullptr;
		return response;
	}

	const Position& position = completion_request.params.position;
	auto program = program_pool.getProgram(uri, true); // Jump the queue and get the program immediately
	if (!program) {
		log("Program not found for URI: ", uri);
		response.result = nullptr;
		return response;
	}

	// Which character triggered the request?
	char trigger_character = '@';
	if (completion_request.params.context.has_value() && completion_request.params.context->triggerCharacter.has_value()) {
		trigger_character = completion_request.params.context->triggerCharacter.value()[0];
	}
	log("Received Completion request for URI: ", uri, " with trigger character: '", trigger_character, "'");

	CompletionList completion_list;

	// If it was '@', suggest class names, object names, and standard operators like include or dynamic_cast
	// If it was '.', suggest method names and data members of the current object
	// Also, '.' requires for us to wait until previous unsaved changes have been stored (done by default)
	switch (trigger_character) {
		case '@':
		default:
			{
				const auto* context_entity = program->getContextEntity(
					{uri, position.line, position.character}
				);
				if (!context_entity) {
					log("No context entity found at position: (", position.line, ", ", position.character, ") in URI: ", uri);
					response.result = nullptr;
					return response;
				}
				completion_list = handleATCompletion(context_entity, default_completion_list);
			}
			break;
		case '.':
			{
				const auto& referenced_entities = program->getReferencedEntities(
					{uri, position.line, position.character - 1} // Position before the dot
				);
				if (referenced_entities.empty()) {
					log("No referenced entity found at position: (", position.line, ", ", position.character - 1, ") in URI: ", uri);
					response.result = nullptr;
					return response;
				}
				// FIXME(@rail5): This relies on insertion ordering
				// It assumes e.g. for method references that the most-derived implementation of the method will be the last entity in the set
				// Better ways to provide this guarantee?
				const auto* referenced_entity = referenced_entities.back();
				completion_list = handleDOTCompletion(referenced_entity);
			}
			break;
	}

	response.result = completion_list;
	return response;
}
