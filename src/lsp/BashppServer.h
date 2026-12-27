/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <iostream>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <atomic>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>
#include <fstream>
#include <utility>

#include <nlohmann/json.hpp>

#include <unistd.h>

#include <lsp/include/JobQueue.h>
#include <lsp/include/ProgramPool.h>

#include <lsp/static/Message.h>

#include <lsp/generated/CompletionList.h>
#include <lsp/generated/CompletionParams.h>

#include <include/BashVersion.h>

namespace bpp {

using json = nlohmann::json;

template<typename T>
void printValue(std::ostream& os, const T& value) {
	os << value;
}

template<typename... Ts>
void printValue(std::ostream& os, const std::variant<Ts...>& v) {
	std::visit([&os](auto&& arg) { os << arg; }, v);
}

namespace LSP {

/**
 * @class BashppServer
 * @brief The main server class for handling LSP requests and notifications.
 *
 * This class manages the server's lifecycle, handles incoming messages,
 * processes requests and notifications, logs, and maintains the state of the server.
 * 
 */
class BashppServer {
	public:
		BashppServer();
		~BashppServer();
		BashppServer(const BashppServer& other) = delete; // Non-copyable
		BashppServer& operator=(const BashppServer& other) = delete;
		BashppServer(BashppServer&& other) noexcept = delete; // Non-movable
		BashppServer& operator=(BashppServer&& other) noexcept = delete;

		void mainLoop();
		int exitStatus() const { return exit_status; }

		void setLogFile(const std::filesystem::path& path);
		void setTargetBashVersion(const BashVersion& version);
		void setThreadCount(std::size_t num_threads);

		GenericResponseMessage shutdown(const GenericRequestMessage& request);
		void exit(const GenericNotificationMessage& notification);
		void cleanup();

		void processMessage(const std::string& message);

		// Request-Response handlers
		GenericResponseMessage handleInitialize(const GenericRequestMessage& request);
		GenericResponseMessage handleDefinition(const GenericRequestMessage& request);
		GenericResponseMessage handleHover(const GenericRequestMessage& request);
		GenericResponseMessage handleDocumentSymbol(const GenericRequestMessage& request);
		GenericResponseMessage handleRename(const GenericRequestMessage& request);
		GenericResponseMessage handleReferences(const GenericRequestMessage& request);
		GenericResponseMessage handleCompletion(const GenericRequestMessage& request);
		GenericResponseMessage handleSemanticTokens(const GenericRequestMessage& request);

		// Notification handlers
		void handleDidOpen(const GenericNotificationMessage& request);
		void handleDidChange(const GenericNotificationMessage& request);
		void handleDidChangeWatchedFiles(const GenericNotificationMessage& request);
		void handleDidClose(const GenericNotificationMessage& request);
		void handleDidSave(const GenericNotificationMessage& request);

		void sendResponse(const GenericResponseMessage& response);
		void sendNotification(const GenericNotificationMessage& notification);

		void publishDiagnostics(std::shared_ptr<bpp::IR::Program> program);

		void addIncludePath(const std::filesystem::path& path);

		/**
		 * @brief Add a warning option for use by all future programs to be added to the program pool.
		 * 
		 * @param warning_option The warning option to add.
		 * @throws std::runtime_error if the warning option is invalid
		 * @see bpp::ErrorHandling::WarningOptions for valid warning options
		 */
		void addWarningOption(std::string_view warning_option);

		template <typename... Args>
		void log(Args&&... args) {
			if (!log_file.is_open()) return; // Not logging

			std::lock_guard<std::mutex> lock(log_mutex);
			auto now = std::chrono::system_clock::now();
			auto now_time_t = std::chrono::system_clock::to_time_t(now);
			std::tm tm_buf{};
			localtime_r(&now_time_t, &tm_buf);
			log_file << "[" << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S") << "] ";
			log_file << "[" << std::to_string(pid) << "] ";
			((printValue(log_file, std::forward<Args>(args))), ...);
			log_file << std::endl;
		}

	private:
		using RequestHandler = GenericResponseMessage (BashppServer::*)(const GenericRequestMessage&);
		struct DeferredRequest {
			GenericRequestMessage request;
			RequestHandler handler = nullptr;
			std::uint64_t target_generation = 0;
			DeferredRequest(GenericRequestMessage value, RequestHandler request_handler, std::uint64_t generation)
				: request(std::move(value)), handler(request_handler), target_generation(generation) {}
		};

		pid_t pid = getpid();
		std::atomic<bool> exiting = false;
		std::atomic<bool> cleanup_started = false;
		std::atomic<bool> shutdown_requested = false;
		int exit_status = 0;

		// Resources
		std::istream* input_stream = &std::cin;  // Held as std::stream* for future extensions beyond stdio
		std::ostream* output_stream = &std::cout;
		std::unique_ptr<JobQueue> job_queue = std::make_unique<JobQueue>(std::thread::hardware_concurrency());
		ProgramPool program_pool = ProgramPool(10); // Maximum 10 programs in the pool
		std::ofstream log_file;
		bool semantic_tokens_enabled = true;

		// Global didChange debounce state. Snapshots are URI-keyed, but all documents
		// share one quiet-period deadline.
		static constexpr std::chrono::milliseconds did_change_debounce_delay{100};
		std::mutex did_change_debounce_mutex;
		std::condition_variable did_change_debounce_cv;
		std::unordered_map<std::filesystem::path, std::string> pending_did_changes;
		std::chrono::steady_clock::time_point did_change_debounce_deadline;
		std::uint64_t did_change_debounce_revision = 0;
		std::uint64_t accepted_did_change_generation = 0;
		std::uint64_t pending_did_change_generation = 0;
		std::uint64_t completed_did_change_generation = 0;
		std::vector<DeferredRequest> deferred_requests;
		bool did_change_debounce_stopping = false;
		std::thread did_change_debounce_thread;

		void didChangeDebounceLoop();
		void stopDidChangeDebouncer();
		void enqueueRequest(const GenericRequestMessage& request, RequestHandler handler);
		void completeDidChangeGeneration(std::uint64_t generation);

		static std::string readHeaderLine(std::streambuf* buffer);

		void _sendMessage(const std::string& message);

		static std::mutex output_mutex; // Mutex for thread-safe output
		static std::mutex log_mutex; // Mutex for thread-safe logging

		static GenericResponseMessage invalidRequestHandler(const GenericRequestMessage& request);

		void processRequest(const GenericRequestMessage& request);
		void processNotification(const GenericNotificationMessage& notification);

		CompletionList default_completion_list{
			.isIncomplete = false,
			.items = {
				CompletionItem{
					.label = "class",
					.kind = CompletionItemKind::Keyword,
					.detail = "Define a new class"
				},
				CompletionItem{
					.label = "public",
					.kind = CompletionItemKind::Keyword,
					.detail = "Public access specifier"
				},
				CompletionItem{
					.label = "private",
					.kind = CompletionItemKind::Keyword,
					.detail = "Private access specifier"
				},
				CompletionItem{
					.label = "protected",
					.kind = CompletionItemKind::Keyword,
					.detail = "Protected access specifier"
				},
				CompletionItem{
					.label = "method",
					.kind = CompletionItemKind::Keyword,
					.detail = "Define a new method in a class"
				},
				CompletionItem{
					.label = "constructor",
					.kind = CompletionItemKind::Keyword,
					.detail = "Define a constructor for a class"
				},
				CompletionItem{
					.label = "destructor",
					.kind = CompletionItemKind::Keyword,
					.detail = "Define a destructor for a class"
				},
				CompletionItem{
					.label = "virtual",
					.kind = CompletionItemKind::Keyword,
					.detail = "Declare a method to be virtual"
				},
				CompletionItem{
					.label = "this",
					.kind = CompletionItemKind::Keyword,
					.detail = "Reference the current object"
				},
				CompletionItem{
					.label = "super",
					.kind = CompletionItemKind::Keyword,
					.detail = "Reference the current object as an instance of its parent class"
				},
				CompletionItem{
					.label = "include",
					.kind = CompletionItemKind::Keyword,
					.detail = "Include a file"
				},
				CompletionItem{
					.label = "include_always",
					.kind = CompletionItemKind::Keyword,
					.detail = "Include a file even if it has been included before"
				},
				CompletionItem{
					.label = "dynamic_cast",
					.kind = CompletionItemKind::Keyword,
					.detail = "Perform a dynamic cast"
				},
				CompletionItem{
					.label = "typeof",
					.kind = CompletionItemKind::Keyword,
					.detail = "Get the type of a pointer"
				},
				CompletionItem{
					.label = "new",
					.kind = CompletionItemKind::Keyword,
					.detail = "Create a new object"
				},
				CompletionItem{
					.label = "delete",
					.kind = CompletionItemKind::Keyword,
					.detail = "Delete an object"
				},
				CompletionItem{
					.label = "nullptr",
					.kind = CompletionItemKind::Keyword,
					.detail = "Null pointer constant"
				}
			}
		};

		using NotificationHandler = void (BashppServer::*)(const GenericNotificationMessage&);

		struct RequestHandlerEntry {
			std::string_view method_name;
			RequestHandler handler;
			bool requires_fresh_document;
		};
		struct NotificationHandlerEntry {
			std::string_view method_name;
			NotificationHandler handler;
			bool requires_reparse;
		};

		/**
		 * @brief Maps request types to the functions that handle them.
		 * 
		 */
		static constexpr std::array<RequestHandlerEntry, 9> request_handlers = {{
			{"initialize",                       &BashppServer::handleInitialize,     false},
			{"textDocument/definition",          &BashppServer::handleDefinition,     false},
			{"textDocument/completion",          &BashppServer::handleCompletion,     true},
			{"textDocument/hover",               &BashppServer::handleHover,          false},
			{"textDocument/documentSymbol",      &BashppServer::handleDocumentSymbol, false},
			{"textDocument/rename",              &BashppServer::handleRename,         true},
			{"textDocument/references",          &BashppServer::handleReferences,     false},
			{"textDocument/semanticTokens/full", &BashppServer::handleSemanticTokens, true},
			{"shutdown",                         &BashppServer::shutdown,             false}
		}};

		/**
		 * @brief Maps notification types to the functions that handle them.
		 * 
		 */
		static constexpr std::array<NotificationHandlerEntry, 6> notification_handlers = {{
			{"textDocument/didOpen",            &BashppServer::handleDidOpen,               true},
			{"textDocument/didChange",          &BashppServer::handleDidChange,             true},
			{"workspace/didChangeWatchedFiles", &BashppServer::handleDidChangeWatchedFiles, true},
			{"textDocument/didSave",            &BashppServer::handleDidSave,               false},
			{"textDocument/didClose",           &BashppServer::handleDidClose,              false},
			{"exit",                            &BashppServer::exit,                        false}
		}};

		/**
		 * @brief Validates a URI and returns the path if it's valid, or an empty string_view if it's invalid.
		 *
		 * This rejects any URI that does not start with "file://".
		 *
		 * @param uri The URI to validate.
		 * @return std::string_view The path extracted from the URI if valid, or an empty string_view if invalid.
		 */
		static std::string_view validateURI(std::string_view uri) {
			if (!uri.starts_with("file://")) return {};
			return uri.substr(7); // Strip "file://" prefix
		}
};

} // namespace LSP

} // namespace bpp
