/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <IR/bpp.h>
#include <IR/entities/CodeEntity.h>

namespace bpp::IR {

/**
 * @brief A StringType code entity is one which requires an egalitarian merge of its children when generating code, and is therefore treated as a single string.
 *
 * I.e., the pre-code and post-code of the children are merged into the pre-code and post-code of the StringType, respectively,
 * rather than being merged into the main code of the StringType.
 */
class StringType : public CodeEntity {
	public:
		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state) const override;

		PRETTYPRINT_OVERRIDE();
};

/**
 * @brief A StringType code entity which is also a LocalScope, i.e., it has its own local objects and requires a scope frame to be created when generating code.
 *
 * This is a much rarer case, but does happen.
 */
class StringTypeLocalScope : public LocalScope {
	public:
		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state) const override;

		PRETTYPRINT_OVERRIDE();
};

} // namespace bpp::IR
