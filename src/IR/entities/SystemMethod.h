/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <IR/bpp.h>
#include <IR/entities/Method.h>

namespace bpp::IR::Builtins {

/**
 * @brief A Bash++ system method, which is a special type of method whose contents are automatically generated for each class that contains it,
 * based on the state of the class entity.
 * The system methods represented by this class are __new, __delete, and __copy.
 *
 * Only __new can be inlined.
 *
 * __delete implicitly calls the object's destructors, if any exist, before freeing the object's memory.
 * NOTE: This means that the compiler should never call destructors explicitly.
 *
 * __constructor and __destructor are not represented because their contents are user-defined.
 */
class SystemMethod : public Method {
	public:
		enum class Type : std::uint8_t {
			NEW,
			DELETE,
			COPY,
		};
		SystemMethod() = delete;
		explicit SystemMethod(Type type) : Method(getNameForType(type)), type(type) {}

		/**
		 * @brief Generate the code for the __new method,
		 * either inlined at the call-site,
		 * or as the body of the __new method itself.
		 *
		 * __new takes 2 parameters: WriteOut, and RequestedAddress.
		 * If a RequestedAddress is provided, the new object will be initialized at that address.
		 * If no RequestedAddress is provided, a new address will be generated at runtime.
		 * If a WriteOut variable is provided, the new object's address will be written to that variable.
		 * If no WriteOut variable is provided, the new object's address will not be returned.
		 *
		 * If comptime_writeout or comptime_reqaddr are provided, this elevates them to compile-time parameters,
		 * which is only allowed if we're inlining __new.
		 *
		 * Both comptime_writeout and comptime_reqaddr cannot be provided at the same time, because that would be redundant.
		 * If inlining new, EXACTLY ONE of comptime_writeout or comptime_reqaddr must be provided (not both, not neither).
		 *
		 * @param state The current code generation state
		 * @param inline_new Whether to generate the code for the __new method itself, or to inline it at the call-site
		 * @param comptime_writeout Optional compile-time write-out variable name (only allowed if inlining __new AND no comptime_reqaddr is provided)
		 * @param comptime_reqaddr Optional compile-time requested address (only allowed if inlining __new AND no comptime_writeout is provided)
		 */
		bpp::CodeGen::CodeSegment generateNewCode(
			bpp::CodeGen::CodeGenState* state,
			bool inline_new,
			std::optional<std::string> comptime_writeout,
			std::optional<std::string> comptime_reqaddr) const;

		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state) const override;
		PRETTYPRINT_OVERRIDE();

	private:
		Type type = Type::NEW;

		bpp::CodeGen::CodeSegment generateCopyCode(bpp::CodeGen::CodeGenState* state) const;
		bpp::CodeGen::CodeSegment generateDeleteCode(bpp::CodeGen::CodeGenState* state) const;

		static std::string getNameForType(Type type) {
			switch (type) {
				case Type::NEW: return "__new";
				case Type::DELETE: return "__delete";
				case Type::COPY: return "__copy";
				default: throw bpp::ErrorHandling::InternalError("Unknown SystemMethodType");
			}
		}
};

} // namespace bpp::IR::Builtins
