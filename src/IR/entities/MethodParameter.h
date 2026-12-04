/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <IR/bpp.h>
#include <IR/entities/Object.h>

namespace bpp::IR {

/**
 * @brief A parameter to a method in a class
 *
 * Note that some parameters may be removed from the method's parameter list by optimizations, if they are unused.
 *
 * For this reason it's important to retain the index of the parameter in the original parameter list,
 * so that it can be matched up with the corresponding argument in the method call (e.g. `local arg3="$3"`),
 * rather than just relying on the parameter's position in the parameter list.
 */
class MethodParameter : public Object {
	public:
		MethodParameter() = delete;
		explicit MethodParameter(const std::string& name);
		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state) const override;
		virtual bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state, std::uint32_t index) const;
};

/**
 * @brief The implicit `this` parameter of a method, which refers to the object on which the method was called.
 */
class ThisPtr : public MethodParameter {
	public:
		ThisPtr() = delete;
		explicit ThisPtr(const Class* containing_class);

		/// @brief For constructing `this` pointers with name other than "this" (e.g., "super")
		ThisPtr(const Class* containing_class, const std::string& special_name);

		std::string getAddress() const override { return "__this"; }

		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state, std::uint32_t index) const override;
};

/**
 * @brief A `this` pointer that does not undergo type verification, used in cases where the type is known at compile-time.
 */
class UnverifiedThisPtr : public ThisPtr {
	public:
		UnverifiedThisPtr() = delete;
		explicit UnverifiedThisPtr(const Class* containing_class);

		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state, std::uint32_t index) const override;

		PRETTYPRINT_OVERRIDE();
};

/**
 * @brief A special parameter passed to __copy, which is the address of the object to be copied from.
 */
class CopyFromParam : public ThisPtr {
	public:
		CopyFromParam() = delete;
		explicit CopyFromParam(const Class* containing_class);

		std::string getAddress() const override { return "__source"; }

		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state, std::uint32_t index) const override;
};

class NoOpParam : public MethodParameter {
	public:
		NoOpParam();
		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* /*state*/, std::uint32_t /*index*/) const override { return {}; }
		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* /*state*/) const override { return {}; }
};

} // namespace bpp::IR
