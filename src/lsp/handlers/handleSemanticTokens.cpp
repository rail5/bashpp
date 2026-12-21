/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <lsp/BashppServer.h>
#include <lsp/generated/SemanticTokensRequest.h>
#include <lsp/include/validateUri.h>

#include <IR/entities/DataMember.h>
#include <IR/entities/Method.h>
#include <IR/entities/Object.h>
#include <IR/entities/Program.h>
#include <IR/entities/components/Referenceable.h>

namespace {

// TODO(@rail5): It would be nice to be able to distinguish between primitives v. nonprimitives, and pointers v. non-pointers
// Unfortunately, the LSP spec does not define these semantic token types.
// Which is odd, considering very few languages don't have these concepts.
//
// Small hack: we can mark nonprimitives as "variable" and primitives as "property".
// This doesn't express the correct semantics, and also ignores the distinction
// between pure-primitives and pointers.
std::optional<std::uint32_t> getTokenType(const bpp::IR::Entity* entity) {
	if (entity == nullptr) return std::nullopt;

	if (entity->is<bpp::IR::Object>()) {
		if (entity->is<bpp::IR::ThisPtr>()) return std::nullopt; // Do not change highlighting for keywords @this or @super
		const auto* obj = static_cast<const bpp::IR::Object*>(entity);
		if (obj->isNonprimitive()) return 0; // return "variable" for nonprimitive objects
		return 1; // return "property" for primitives (including pointers)
	}

	if (entity->is<bpp::IR::Method>()) {
		const auto* method = static_cast<const bpp::IR::Method*>(entity);
		if (method->viewName().starts_with("__")) return std::nullopt; // Do not change highlighting for non-callable methods (e.g., __constructor or __destructor)
		return 2; // method
	}
	return std::nullopt;
}

} // anonymous namespace

GenericResponseMessage bpp::LSP::BashppServer::handleSemanticTokens(const GenericRequestMessage& request) {
	SemanticTokensRequestResponse response;
	response.id = request.id;
	if (!semantic_tokens_enabled) {
		response.result = nullptr;
		return response;
	}

	const SemanticTokensRequest token_request = request.toSpecific<SemanticTokensParams>();
	std::string uri;
	try {
		uri = validateUri(token_request.params.textDocument.uri);
	} catch (const std::exception& e) {
		log("Invalid URI in Semantic Tokens request: ", e.what());
		response.result = nullptr;
		return response;
	}

	auto program = program_pool.getProgram(uri, true);
	if (program == nullptr) {
		response.result = nullptr;
		return response;
	}
	const auto* reference_map = program->getEntityReferenceMap(uri);
	if (reference_map == nullptr) {
		response.result = SemanticTokens{};
		return response;
	}

	std::vector<std::uint32_t> data;
	std::uint32_t previous_line = 0;
	std::uint32_t previous_start = 0;
	std::uint32_t previous_end = 0;
	bool have_previous_token = false;

	for (const auto& interval : reference_map->getIntervals()) {
		if (interval.payload.empty()) continue;
		const auto* entity = interval.payload.back();
		const auto token_type = getTokenType(entity);
		if (!token_type) continue;

		const auto line = static_cast<std::uint32_t>(interval.low >> 32);
		const auto start = static_cast<std::uint32_t>(interval.low);
		const auto end = static_cast<std::uint32_t>(interval.high);
		if (end <= start) continue;
		if (have_previous_token && line == previous_line && start < previous_end) continue;

		const std::uint32_t delta_line = have_previous_token ? line - previous_line : line;
		const std::uint32_t delta_start = have_previous_token && delta_line == 0 ? start - previous_start : start;
		data.push_back(delta_line);
		data.push_back(delta_start);
		data.push_back(end - start);
		data.push_back(*token_type);
		data.push_back(0); // No token modifiers

		previous_line = line;
		previous_start = start;
		previous_end = end;
		have_previous_token = true;
	}

	SemanticTokens semantic_tokens;
	semantic_tokens.data = std::move(data);
	response.result = std::move(semantic_tokens);
	return response;
}
