/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <lsp/BashppServer.h>
#include <lsp/generated/DidSaveTextDocumentNotification.h>

void bpp::LSP::BashppServer::handleDidSave(const GenericNotificationMessage& request) {
	DidSaveTextDocumentNotification did_save_notification = request.toSpecific<DidSaveTextDocumentParams>();

	log("Received DidSave notification for URI: ", did_save_notification.params.textDocument.uri);

	auto uri = validateURI(did_save_notification.params.textDocument.uri);
	if (uri.empty()) {
		log("Invalid URI in DidSave notification: ", did_save_notification.params.textDocument.uri);
		return;
	}

	program_pool.removeUnsavedFileContents(uri); // Remove unsaved changes for this URI
}
