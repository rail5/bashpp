/*
 * Copyright (C) 2025 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <memory>
#include <vector>
#include <concepts>

#include <IR/bpp.h>
#include <IR/entities/Entity.h>
#include <IR/entities/CodeEntity.h>

namespace bpp::IR {

/**
 * @brief A stack of entities used during AST traversal to keep track of the current context.
 */
class EntityStack {
	public:
		/**
		 * @brief Push a new entity onto the stack.
		 *
		 * @param entity The entity to push onto the stack.
		 */
		template <class T>
		requires std::derived_from<T, Entity>
		void push(std::unique_ptr<T> entity) {
			stack.push_back(std::move(entity));
			if constexpr (std::derived_from<T, LocalScope>) {
				local_scope_indices_stack.push_back(stack.size() - 1);
			}
		}

		/**
		 * @brief Pop the top entity off the stack and return it.
		 *
		 * @return std::unique_ptr<Entity> The entity that was popped off the stack.
		 */
		std::unique_ptr<Entity> pop();

		/**
		 * @brief Pop the top entity off the stack and return it as a specific type.
		 * This performs a simple static_cast. No type checking is performed; that is the caller's responsibility.
		 *
		 * @tparam T The type to cast the popped entity to.
		 * @return std::unique_ptr<T> The entity that was popped off the stack, cast to type T.
		 */
		template <class T>
		std::unique_ptr<T> pop_as() {
			auto entity = pop();
			return std::unique_ptr<T>(static_cast<T*>(entity.release()));
		}

		/**
		 * @brief View the top entity on the stack without popping it.
		 * 
		 * @return Entity* A non-owning pointer to the top entity on the stack
		 */
		Entity* top() const;

		/**
		 * @brief View the top entity on the stack without popping it, cast to a specific type.
		 * This performs a simple static_cast. No type checking is performed; that is the caller's responsibility.
		 * @tparam T The type to cast the top entity to.
		 * @return T* A non-owning pointer to the top entity on the stack, cast to type T
		 */
		template <class T>
		T* top_as() const { return static_cast<T*>(top()); }

		/**
		 * @brief Check if the top entity on the stack is of a specific type.
		 * 
		 * @tparam T The type to check against
		 * @return true if the top entity on the stack is of type T (or derived from T), false otherwise
		 */
		template <class T>
		bool top_is() const {
			if (stack.empty()) return false;
			return stack.back()->is<T>();
		}

		/**
		 * @brief Get the innermost local scope entity on the stack.
		 * This will only return nullptr if the entity stack is completely empty.
		 * If the entity stack is non-empty, there is always a containing local scope, because the root program is always a local scope.
		 *
		 * @return LocalScope* A non-owning pointer to the innermost local scope entity on the stack
		 */
		LocalScope* innermost_local_scope() const;

		bool empty() const { return stack.empty(); }
		std::size_t size() const { return stack.size(); }

		auto begin() const { return stack.begin(); }
		auto end() const { return stack.end(); }
		auto rbegin() const { return stack.rbegin(); }
		auto rend() const { return stack.rend(); }
	private:
		std::vector<std::unique_ptr<Entity>> stack;

		/**
		 * @brief A stack of indices into the entity stack, indicating which entities are local scopes.
		 * The top of this stack is the most recent local scope, and the bottom is the outermost local scope.
		 */
		std::vector<std::size_t> local_scope_indices_stack;
};

} // namespace bpp::IR
