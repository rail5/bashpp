/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <lsp/BashppServer.h>
#include <lsp/generated/DidCloseTextDocumentNotification.h>

void bpp::LSP::BashppServer::handleDidClose(const GenericNotificationMessage& request) {
	DidCloseTextDocumentNotification did_close_notification = request.toSpecific<DidCloseTextDocumentParams>();

	auto uri = validateURI(did_close_notification.params.textDocument.uri);
	if (uri.empty()) {
		log("Invalid URI in DidClose notification: ", did_close_notification.params.textDocument.uri);
		return;
	}

	// If we've stored unsaved changes for this URI, we can remove them
	program_pool.removeUnsavedFileContents(uri);
	program_pool.closeFile(uri); // Mark the file as closed
}
