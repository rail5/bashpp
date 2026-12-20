/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <lsp/BashppServer.h>

#include <lsp/generated/InitializeRequest.h>
#include <lsp/generated/InitializeResult.h>
#include <lsp/generated/SemanticTokensLegend.h>
#include <lsp/generated/SemanticTokensOptions.h>

GenericResponseMessage bpp::LSP::BashppServer::handleInitialize(const GenericRequestMessage& request) {
	InitializeRequest initialize_request = request.toSpecific<InitializeParams>();
	InitializeRequestResponse response;
	response.id = request.id;
	semantic_tokens_enabled = true;
	if (initialize_request.params.capabilities.textDocument.has_value()
		&& initialize_request.params.capabilities.textDocument->semanticTokens.has_value()
		&& initialize_request.params.capabilities.textDocument->semanticTokens->augmentsSyntaxTokens == false
	) {
		// If the client reports that it will overwrite its syntax highlighting with our semantic tokens,
		// then we will refuse to provide semantic tokens.
		// Since we only provide augmenting tokens: if the client replaced theirs with ours,
		// the resulting document would be 99% unhighlighted, which nobody wants.
		semantic_tokens_enabled = false;
	}

	InitializeResult result;
	result.capabilities.textDocumentSync = TextDocumentSyncKind::Full; // Full sync mode

	// Advertise that we support hover requests
	result.capabilities.hoverProvider = true;

	// Advertise that we support completion requests
	result.capabilities.completionProvider = CompletionOptions{
		.triggerCharacters = std::vector<std::string>{".", "@"},
		.resolveProvider = false
	};

	// Advertise that we support definition requests
	result.capabilities.definitionProvider = true;

	// Advertise that we support rename requests
	result.capabilities.renameProvider = true;

	// Advertise that we support references requests
	result.capabilities.referencesProvider = true;

	// Advertise that we support DocumentSymbol requests
	result.capabilities.documentSymbolProvider = true;

	if (semantic_tokens_enabled) {
		SemanticTokensOptions semantic_tokens_options;
		semantic_tokens_options.legend.tokenTypes = {"variable", "property", "method"};
		semantic_tokens_options.legend.tokenModifiers = {};
		semantic_tokens_options.full = true;
		result.capabilities.semanticTokensProvider = semantic_tokens_options;
	}

	// Planned but not yet implemented:
	//result.capabilities.workspaceSymbolProvider = true;

	// If the client advertises that it supports UTF-8 position data, respond to let it know that's what we'll be sending
	if (initialize_request.params.capabilities.general.has_value()
		&& initialize_request.params.capabilities.general->positionEncodings.has_value()
		&& std::ranges::contains(*initialize_request.params.capabilities.general->positionEncodings, PositionEncodingKind::UTF8)
	) {
		result.capabilities.positionEncoding = PositionEncodingKind::UTF8;
	} else {
		program_pool.setUTF16Mode(true);
		result.capabilities.positionEncoding = PositionEncodingKind::UTF16;
	}

	response.result = result;

	return response;
}
