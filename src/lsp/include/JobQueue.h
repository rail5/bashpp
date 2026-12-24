/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <lsp/include/ThreadPool.h>

#include <functional>
#include <deque>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <stdexcept>

namespace bpp::LSP {

using Task = std::function<void()>;

struct Job {
	Task task;
	bool requires_reparse = false;
};

/**
 * @brief A chunked queue of jobs, where each chunk is a list of sibling jobs.
 *
 * Each chunk represents a group of jobs that can be executed concurrently, preceded by a common re-parse.
 * When a job that requires a re-parse is added to the queue, it starts a new chunk.
 * This ensures that all jobs in a chunk are executed after the necessary re-parse has been completed,
 * and that a re-parse is only performed after all jobs in the previous chunk have been executed.
 *
 * TODO(@rail5): We currently rely on an oversimplified (conservative) approximation:
 *   When any re-parse is requested, all subsequent jobs are queued after that re-parse.
 * In fact, a particular re-parse will only affect jobs that depend on the Programs that were re-parsed.
 *   E.g., if Programs 1, 2 and 3 depend on file A, a re-parse of File A should not affect the state of Programs 4, 5 and 6,
 *   and so any jobs for those Programs (e.g., hover requests etc) do not need to wait for the re-parse to complete.
 *   (but nevertheless DO wait in the current implementation)
 *
 * This oversimplification is deemed acceptable because:
 *   1. The language server is expected to be served over stdio to a single user.
 *   2. Most Bash++ programs are expected to be small (at most a few thousand lines).
 *   3. The Bash++ compiler backend is extremely fast, and so re-parses are expected to be very quick;
 *      even for abnormally large programs (tens of thousands or hundreds of thousands of lines), a
 *      re-parse is expected to complete in a fraction of a second on modern hardware.
 * This means that it's astronomically unlikely that a user will be able to send multiple requests
 *   for multiple different Programs in the time it takes for a re-parse to complete.
 * Therefore the oversimplification is expected to have negligible impact on performance in practice.
 * Still, leaving this as a TODO, since it's not exactly correct.
 */
class JobQueue {
	public:
		using Chunk = std::deque<Job>;

		JobQueue() = delete;
		explicit JobQueue(std::size_t thread_count) : thread_pool(std::make_unique<ThreadPool>(thread_count)) {
			manager_thread = std::thread([this] { manage(); });
		}
		~JobQueue() { cleanup(); }
		JobQueue(const JobQueue&) = delete;
		JobQueue& operator=(const JobQueue&) = delete;
		JobQueue(JobQueue&&) = delete;
		JobQueue& operator=(JobQueue&&) = delete;

		/**
		 * @brief Enqueue a new job to be executed by the job queue.
		 * If the job requires a reparse, it will be placed in a new chunk.
		 *
		 * @param value The job to be added to the queue.
		 */
		void enqueue(Job&& value) {
			std::lock_guard<std::mutex> lock(queue_mutex);
			if (stop_requested) throw std::runtime_error("Cannot enqueue a job after the job queue has stopped.");
			has_accepted_jobs.store(true, std::memory_order_release);
			if (value.requires_reparse || queue.empty()) queue.emplace_back(); // new chunk
			queue.back().push_back(std::move(value));
			queue_cv.notify_one(); // Notify the manager thread that a new job has been added
		}

		/**
		 * @brief Start the job queue manager thread, which will manage the execution of jobs in chunks.
		 *
		 * The manager thread will wait for jobs to be added to the queue, and will execute them in chunks.
		 * If a job requires a re-parse, it will be executed in the manager thread BEFORE the rest of the
		 * jobs in the chunk are assigned to the thread pool.
		 * The manager thread will wait for all jobs in a chunk to complete before processing the next chunk.
		 */
		void manage() {
			while (true) {
				Chunk chunk;
				{
					std::unique_lock<std::mutex> lock(queue_mutex);
					queue_cv.wait(lock, [this] { return stop_requested || !queue.empty(); });
					if (queue.empty()) return; // Stop only after all queued chunks have drained.
					chunk = std::move(queue.front());
					queue.pop_front();
				}
				if (chunk.empty()) continue; // Should never happen, but just in case
				// If the first job in the chunk requires a re-parse,
				// execute that job in this manager thread, BEFORE
				// assigning the rest of the jobs in the chunk to the thread pool.
				if (chunk.front().requires_reparse) {
					try {
						chunk.front().task(); // Execute the re-parse job in this thread
					} catch (...) {
						// Keep the manager alive so later queued chunks can still run.
					}
					chunk.pop_front();
				}
				// Enqueue the rest of the jobs in the chunk to the thread pool,
				// then wait until all of them have completed before processing
				// the next chunk.
				if (chunk.empty()) continue;
				auto completion = std::make_shared<BatchCompletion>(chunk.size());
				for (auto& job : chunk) {
					auto task = std::move(job.task);
					thread_pool->enqueue([completion, task = std::move(task)]() mutable {
						CompletionGuard guard(completion);
						task();
					});
				}
				completion->wait();
			}
		}

		bool isActive() const { return has_accepted_jobs.load(std::memory_order_acquire); }
		void cleanup() {
			{
				std::lock_guard<std::mutex> lock(queue_mutex);
				stop_requested = true;
			}
			queue_cv.notify_all();

			if (manager_thread.joinable() && manager_thread.get_id() != std::this_thread::get_id()) {
				manager_thread.join();
			}
			thread_pool->cleanup();
		}
		std::size_t getThreadCount() const { return thread_pool->getThreadCount(); }
	private:
		struct BatchCompletion {
			std::mutex mutex;
			std::condition_variable cv;
			std::size_t remaining;

			explicit BatchCompletion(std::size_t task_count) : remaining(task_count) {}

			void taskFinished() {
				bool notify = false;
				{
					std::lock_guard<std::mutex> lock(mutex);
					notify = (--remaining == 0);
				}
				if (notify) cv.notify_one();
			}

			void wait() {
				std::unique_lock<std::mutex> lock(mutex);
				cv.wait(lock, [this] { return remaining == 0; });
			}
		};

		struct CompletionGuard {
			std::shared_ptr<BatchCompletion> completion;
			explicit CompletionGuard(std::shared_ptr<BatchCompletion> value) : completion(std::move(value)) {}
			CompletionGuard(const CompletionGuard&) = delete;
			CompletionGuard& operator=(const CompletionGuard&) = delete;
			CompletionGuard(CompletionGuard&& other) noexcept : completion(std::move(other.completion)) {}
			CompletionGuard& operator=(CompletionGuard&&) = delete;
			~CompletionGuard() { if (completion) completion->taskFinished(); }
		};

		std::deque<Chunk> queue;
		std::mutex queue_mutex;
		std::condition_variable queue_cv;
		bool stop_requested = false;
		std::unique_ptr<ThreadPool> thread_pool;
		std::thread manager_thread;
		std::atomic<bool> has_accepted_jobs{false}; // Indicates whether the queue has ever accepted a job.
};


} // namespace bpp::LSP
