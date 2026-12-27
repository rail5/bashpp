/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <lsp/BashppServer.h>
#include <lsp/generated/DidOpenTextDocumentNotification.h>

void bpp::LSP::BashppServer::handleDidOpen(const GenericNotificationMessage& request) {
	DidOpenTextDocumentNotification did_open_notification = request.toSpecific<DidOpenTextDocumentParams>();

	log("Received DidOpen notification for URI: ", did_open_notification.params.textDocument.uri);

	auto uri = validateURI(did_open_notification.params.textDocument.uri);
	if (uri.empty()) {
		log("Invalid URI in DidOpen notification: ", did_open_notification.params.textDocument.uri);
		return;
	}

	program_pool.setUnsavedFileContents(uri, did_open_notification.params.textDocument.text);
	auto programs = program_pool.reparsePrograms(uri);
	auto program = programs.empty() ? nullptr : programs.front();
	log("Finished parsing: ", uri);
	if (program == nullptr) {
		log("Failed to parse program: ", uri);
		return;
	}
	publishDiagnostics(program);
	program_pool.openFile(uri); // Mark the file as open
}
