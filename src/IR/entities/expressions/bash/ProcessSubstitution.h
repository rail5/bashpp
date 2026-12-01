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
 * @brief A process substitution, e.g., `<(command)` or `>(command)`.
 */
class ProcessSubstitution : public LocalScope {
	private:
		RawCode m_substitution_start;
	public:
		ProcessSubstitution() = delete;
		explicit ProcessSubstitution(const RawCode& substitution_start) : m_substitution_start(substitution_start) {}
		
		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state) const override;
		PRETTYPRINT_OVERRIDE();
};

} // namespace bpp::IR
