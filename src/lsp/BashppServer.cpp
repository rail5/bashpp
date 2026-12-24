/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "BashppServer.h"

#include <algorithm>
#include <unistd.h>

#include "generated/PublishDiagnosticsNotification.h"
#include "generated/ErrorCodes.h"

#include <IR/entities/Program.h>

namespace bpp::LSP {

std::mutex BashppServer::output_mutex;
std::mutex BashppServer::log_mutex;

BashppServer::BashppServer() {
	did_change_debounce_thread = std::thread([this] { didChangeDebounceLoop(); });
}

BashppServer::~BashppServer() {
	cleanup();
}

void BashppServer::setLogFile(const std::filesystem::path& path) {
	log_file.open(path, std::ios::app);
	if (!log_file.is_open()) throw std::runtime_error("Failed to open log file: " + path.string());
}

void BashppServer::setTargetBashVersion(const BashVersion& version) {
	program_pool.setTargetBashVersion(version);
}

void BashppServer::setThreadCount(std::size_t num_threads) {
	if (job_queue->isActive()) throw std::runtime_error("Cannot change thread count after the job queue has started processing jobs.");
	job_queue = std::make_unique<JobQueue>(num_threads);
	log("Set number of threads to: ", num_threads);
}

void BashppServer::cleanup() {
	if (cleanup_started.exchange(true)) return; // Already cleaned up
	exiting.store(true);
	stopDidChangeDebouncer();

	job_queue->cleanup();
	if (output_stream) output_stream->flush();
	log("Bash++ Language Server cleaned up and exiting.");
	log_file.close();
}

void BashppServer::didChangeDebounceLoop() {
	std::unique_lock<std::mutex> lock(did_change_debounce_mutex);
	while (!did_change_debounce_stopping) {
		did_change_debounce_cv.wait(lock, [this] {
			return did_change_debounce_stopping || !pending_did_changes.empty();
		});
		if (did_change_debounce_stopping) return;

		const std::uint64_t revision = did_change_debounce_revision;
		const auto deadline = did_change_debounce_deadline;
		const bool interrupted = did_change_debounce_cv.wait_until(lock, deadline, [this, revision] {
			return did_change_debounce_stopping || did_change_debounce_revision != revision;
		});
		if (did_change_debounce_stopping) return;
		if (interrupted) continue; // A new didChange reset the global quiet period.

		std::unordered_map<std::filesystem::path, std::string> batch;
		batch.swap(pending_did_changes);
		if (batch.empty()) continue;
		const std::uint64_t batch_generation = pending_did_change_generation;
		pending_did_change_generation = 0;

		job_queue->enqueue({[this, batch = std::move(batch), batch_generation]() {
			std::vector<std::shared_ptr<bpp::IR::Program>> programs;
			try {
				programs = program_pool.reparsePrograms(batch);
			} catch (const std::exception& e) {
				log("Failed to re-parse didChange batch: ", e.what());
			} catch (...) {
				log("Failed to re-parse didChange batch with an unknown exception.");
			}

			// Complete the generation even if parsing failed, so deferred requests
			// cannot remain stranded indefinitely.
			completeDidChangeGeneration(batch_generation);
			if (programs.empty()) {
				log("Failed to re-parse any programs for a didChange batch.");
				return;
			}
			for (const auto& program : programs) {
				if (program != nullptr) publishDiagnostics(program);
			}
		}, true});
	}
}

void BashppServer::completeDidChangeGeneration(std::uint64_t generation) {
	std::vector<DeferredRequest> ready_requests;
	{
		std::lock_guard<std::mutex> lock(did_change_debounce_mutex);
		completed_did_change_generation = std::max(completed_did_change_generation, generation);
		auto it = deferred_requests.begin();
		while (it != deferred_requests.end()) {
			if (it->target_generation <= completed_did_change_generation) {
				ready_requests.push_back(std::move(*it));
				it = deferred_requests.erase(it);
			} else {
				++it;
			}
		}
	}

	for (const auto& deferred : ready_requests) {
		enqueueRequest(deferred.request, deferred.handler);
	}
}

void BashppServer::stopDidChangeDebouncer() {
	{
		std::lock_guard<std::mutex> lock(did_change_debounce_mutex);
		did_change_debounce_stopping = true;
		pending_did_changes.clear();
		deferred_requests.clear();
	}
	did_change_debounce_cv.notify_all();
	if (did_change_debounce_thread.joinable() &&
		did_change_debounce_thread.get_id() != std::this_thread::get_id()) {
		did_change_debounce_thread.join();
	}
}

std::string BashppServer::readHeaderLine(std::streambuf* buffer) {
	std::string header;
	char c = '\0';
	while (true) {
		const std::streamsize n = buffer->sgetn(&c, 1);
		if (n != 1) {
			throw std::runtime_error("End of input stream reached while reading header.");
		}
		if (c == '\n') break;
		if (c == '\r') continue;
		header += c;
	}
	return header;
}

void BashppServer::mainLoop() {
	if (!input_stream || !output_stream) {
		throw std::runtime_error("Input or output stream not set.");
	}

	log("Bash++ Language Server initialized.");
	log("Using ", job_queue->getThreadCount(), " threads for processing requests.");

	std::streambuf* buffer = input_stream->rdbuf();
	while (!exiting) {
		std::string header;
		try {
			header = readHeaderLine(buffer);
		} catch (...) {
			log("End of input stream or error encountered.");
			break;
		}

		if (header.empty()) continue;

		log("Received header: ", header);

		std::size_t content_length = 0;
		if (header.starts_with("Content-Length: ")) {
			content_length = std::stoul(header.substr(16));
		}

		if (content_length == 0) continue;

		content_length += 2; // Account for the trailing "\r\n"

		// Read content
		std::vector<char> content(content_length);
		std::streamsize read_count = buffer->sgetn(content.data(), static_cast<std::streamsize>(content_length));
		if (read_count != static_cast<std::streamsize>(content_length)) {
			log("Error reading content, expected ", content_length, " bytes but got less.");
			break;
		}

		std::string message(content.begin(), content.end());
		log("Received message (", content_length, " bytes): ", message);

		try {
			this->processMessage(message);
		} catch (const std::exception& e) {
			log("Error processing message: ", e.what());
		}
	}
	log("Main loop exiting.");
}

GenericResponseMessage BashppServer::invalidRequestHandler(const GenericRequestMessage& request) {
	GenericResponseMessage response;
	response.id = request.id;
	ResponseError error;
	error.code = static_cast<int>(ErrorCodes::MethodNotFound);
	error.message = "Request method not understood: " + request.method;
	response.error = error;
	return response;
}

void BashppServer::_sendMessage(const std::string& message) {
	std::lock_guard<std::mutex> lock(output_mutex);
	std::string header = "Content-Length: " + std::to_string(message.size()) + "\r\n\r\n";
	*output_stream << header << message << std::flush;
}

void BashppServer::sendResponse(const GenericResponseMessage& response) {
	std::string response_str = nlohmann::json(response).dump();
	_sendMessage(response_str);
	log("Sent response for request ID: ", response.id, ":", response_str);
}

void BashppServer::sendNotification(const GenericNotificationMessage& notification) {
	std::string notification_str = nlohmann::json(notification).dump();
	_sendMessage(notification_str);
	log("Sent notification for method: ", notification.method, ":", notification_str);
}

void BashppServer::processRequest(const GenericRequestMessage& request) {
	const auto* const it = std::find_if(request_handlers.begin(), request_handlers.end(),
		[&request](const RequestHandlerEntry& entry) {
			return entry.method_name == request.method;
		}
	);
	if (it == request_handlers.end()) {
		enqueueRequest(request, nullptr);
		return;
	}

	if (it->requires_fresh_document) {
		std::lock_guard<std::mutex> lock(did_change_debounce_mutex);
		const std::uint64_t target_generation = accepted_did_change_generation;
		if (target_generation > completed_did_change_generation) {
			deferred_requests.emplace_back(request, it->handler, target_generation);
			return;
		}
	}

	enqueueRequest(request, it->handler);
}

void BashppServer::enqueueRequest(const GenericRequestMessage& request, RequestHandler handler) {
	job_queue->enqueue({[this, request, handler]() {
		GenericResponseMessage response;
		response.id = request.id;

		if (handler == nullptr) {
			log("No handler found for request method: ", request.method);
			response = invalidRequestHandler(request);
			sendResponse(response);
			return;
		}

		try {
			response = (this->*handler)(request);
		} catch (const std::exception& e) {
			log("Error handling request: ", e.what());
			ResponseError err;
			err.code = static_cast<int>(ErrorCodes::InternalError);
			err.message = "Internal error";
			err.data = e.what();
			response.error = err;
		}

		sendResponse(response);
	}, false});
}

void BashppServer::processNotification(const GenericNotificationMessage& notification) {
	const auto* it = std::find_if(notification_handlers.begin(), notification_handlers.end(),
		[&notification](const NotificationHandlerEntry& entry) {
			return entry.method_name == notification.method;
		}
	);

	if (it == notification_handlers.end()) {
		log("No handler found for notification method: ", notification.method);
		return;
	}

	job_queue->enqueue(
		{[this, notification, handler = it->handler]() {
			try {
				(this->*handler)(notification);
			} catch (const std::exception& e) {
				log("Error handling notification: ", e.what());
			}
		}, it->requires_reparse
	});
}

void BashppServer::processMessage(const std::string& message) {
	GenericRequestMessage request;
	GenericNotificationMessage notification;

	nlohmann::json json_message;
	try {
		json_message = nlohmann::json::parse(message);
	} catch (const nlohmann::json::parse_error& e) {
		log("Error parsing JSON message: ", e.what());
		return;
	}

	// Request or notification?
	// Check if 'id' field is present
	// Requests are required to have IDs, notifications are required to not have IDs
	if (json_message.contains("id")) {
		request = json_message.get<GenericRequestMessage>();
		if (shutdown_requested) {
			// LSP spec says we should send an InvalidRequest error for any request received after shutdown is requested
			GenericResponseMessage response;
			response.id = request.id;
			response.error = ResponseError{
				static_cast<int>(ErrorCodes::InvalidRequest),
				"Server is shutting down and cannot process new requests.", nullptr};
			sendResponse(response);
			log("Received request after shutdown requested, sent error response.");
			return;
		}
		if (request.method == "shutdown") shutdown_requested.store(true);
		processRequest(request);
	} else {
		notification = json_message.get<GenericNotificationMessage>();
		if (shutdown_requested && notification.method != "exit") {
			log("Received notification after shutdown requested, ignoring: ", notification.method);
			return;
		}
		if (notification.method == "textDocument/didChange") {
			handleDidChange(notification);
		} else if (notification.method == "exit") {
			exit(notification);
		} else {
			processNotification(notification);
		}
	}
}

GenericResponseMessage BashppServer::shutdown(const GenericRequestMessage& request) {
	GenericResponseMessage response;
	response.id = request.id;
	response.result = nullptr; // No result for shutdown
	log("Received shutdown request, preparing to shut down the server.");
	shutdown_requested = true;
	return response;
}

void BashppServer::exit(const GenericNotificationMessage& /*notification*/) {
	log("Received exit notification, exiting the server.");
	if (!shutdown_requested) exit_status = 1;
	// mainLoop returns after this message and the main thread performs cleanup,
	// allowing queued work to drain before the manager and workers are joined.
	exiting.store(true);
}

void BashppServer::publishDiagnostics(std::shared_ptr<bpp::IR::Program> program) {
	log("Publishing diagnostics for program rooted at: ", program->getSourceFile());
	if (program == nullptr) {
		log("Cannot publish diagnostics for a null program.");
		return;
	}

	for (const auto& file : program->getAllSourceFiles()) {
		PublishDiagnosticsNotification notification;
		notification.params.uri = "file://" + file.string();
		std::vector<Diagnostic> lsp_diags;
		for (const auto& diag : program->getDiagnostics(file)) {
			Diagnostic lsp_diag;
			lsp_diag.range.start.line = diag.getLine();
			lsp_diag.range.start.character = diag.getColumn();
			lsp_diag.range.end.line = diag.getLine();
			lsp_diag.range.end.character = diag.getColumn() + diag.getTextLength(); // Only good so long as errors don't span multiple lines (which they shouldn't)

			switch (diag.getType()) {
				case bpp::ErrorHandling::DiagnosticType::DIAGNOSTIC_ERROR:
					lsp_diag.severity = DiagnosticSeverity::Error;
					break;
				case bpp::ErrorHandling::DiagnosticType::DIAGNOSTIC_WARNING:
					lsp_diag.severity = DiagnosticSeverity::Warning;
					break;
				case bpp::ErrorHandling::DiagnosticType::DIAGNOSTIC_INFO:
					lsp_diag.severity = DiagnosticSeverity::Information;
					break;
				case bpp::ErrorHandling::DiagnosticType::DIAGNOSTIC_HINT:
					lsp_diag.severity = DiagnosticSeverity::Hint;
					break;
			}

			lsp_diag.message = diag.what();

			lsp_diags.push_back(lsp_diag);
		}

		notification.params.diagnostics = lsp_diags;
		log("Publishing ", lsp_diags.size(), " diagnostics for file: ", file);
		sendNotification(notification);
	}
}

void BashppServer::addIncludePath(const std::filesystem::path& path) {
	program_pool.addIncludePath(path);
}

void BashppServer::addWarningOption(std::string_view warning_option) {
	program_pool.addWarningOption(warning_option);
}

} // namespace bpp::LSP
