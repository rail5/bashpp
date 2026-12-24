/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <lsp/BashppServer.h>
#include <lsp/generated/DidChangeTextDocumentNotification.h>
#include <lsp/include/validateUri.h>

void bpp::LSP::BashppServer::handleDidChange(const GenericNotificationMessage& request) {
	DidChangeTextDocumentNotification did_change_notification = request.toSpecific<DidChangeTextDocumentParams>();
	std::string uri = did_change_notification.params.textDocument.uri;

	log("Received DidChange notification for URI: ", uri);

	try {
		uri = validateUri(did_change_notification.params.textDocument.uri);
	} catch (const std::exception& e) {
		log("Invalid URI in DidChange notification: ", e.what());
		return;
	}

	if (did_change_notification.params.contentChanges.size() != 1) {
		// For now, we only support single content changes
		log("Ignoring DidChange notification for URI: ", uri, " as it has multiple content changes.");
		return;
	}

	if (!std::holds_alternative<TextDocumentContentChangeWholeDocument>(did_change_notification.params.contentChanges.at(0))) {
		// For now, we only support whole document changes
		log("Ignoring DidChange notification for URI: ", uri, " as its content change is not a whole document change.");
		return;
	}

	const std::string new_content = std::get<TextDocumentContentChangeWholeDocument>(did_change_notification.params.contentChanges.at(0)).text;
	{
		std::lock_guard<std::mutex> lock(did_change_debounce_mutex);
		if (did_change_debounce_stopping) return;
		pending_did_changes[std::filesystem::path(uri)] = new_content;
		pending_did_change_generation = ++accepted_did_change_generation;
		did_change_debounce_deadline = std::chrono::steady_clock::now() + did_change_debounce_delay;
		++did_change_debounce_revision;
	}
	did_change_debounce_cv.notify_one();
}
