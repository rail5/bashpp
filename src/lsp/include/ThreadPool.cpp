/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "ThreadPool.h"

namespace bpp::LSP {

ThreadPool::ThreadPool(std::size_t threads)  {
	if (threads == 0) threads = 1;
	for (std::size_t i = 0; i < threads; i++) {
		workers.emplace_back([this] {
			while (true) {
				std::function<void()> task;
				{
					std::unique_lock<std::mutex> lock(this->queue_mutex);
					this->condition.wait(lock, [this] { return this->stop || !this->tasks.empty(); });

					if (this->stop && this->tasks.empty()) return;

					// Get the next task
					task = std::move(this->tasks.front());
					this->tasks.pop();
				}
				try {
					task();
				} catch (...) {} // Exceptions thrown by tasks are ignored to prevent thread termination.
			}
		});
	}
}

ThreadPool::~ThreadPool() {
	{
		std::unique_lock<std::mutex> lock(queue_mutex);
		stop = true; // Set stop to true to signal all threads to exit
	}

	condition.notify_all(); // Notify all threads to wake up and check the stop condition

	for (std::thread& worker : workers) {
		if (worker.joinable()) worker.join(); // Wait for all threads to finish
	}
}

void ThreadPool::enqueue(std::function<void()> task)  {
	{
		std::unique_lock<std::mutex> lock(queue_mutex);
		tasks.push(std::move(task)); // Add the task to the queue
	}
	condition.notify_one(); // Notify one thread that a new task is available
}

void ThreadPool::cleanup() {
	{
		std::unique_lock<std::mutex> lock(queue_mutex);
		while (!tasks.empty()) tasks.pop(); // Clear any remaining queued tasks
		stop = true; // Set stop to true to signal all threads to exit
	}
	condition.notify_all(); // Notify all threads to wake up and check the stop condition
	for (std::thread& worker : workers) {
		if (worker.joinable() && worker.get_id() != std::this_thread::get_id()) worker.join();
	}
}

size_t ThreadPool::getThreadCount() const {
	return workers.size();
}

} // namespace bpp::LSP
