/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "ProcessSubstitution.h"

namespace bpp::IR {

bpp::CodeGen::CodeSegment ProcessSubstitution::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp::CodeGen::CodeSegment result;

	result.copy_to_main_code(m_substitution_start);
	result.absorb_all_to_main(LocalScope::generateCode(state));
	result.add_main_code(") ");

	return result;
}

PRETTYPRINT_IMPLEMENTATION(ProcessSubstitution, {
	std::string indent(indentation_level * PRETTYPRINT_INDENTATION_AMOUNT, ' ');
	os << indent << "(ProcessSubstitution: " << m_substitution_start << "\n";
	CodeEntity::prettyPrint(os, indentation_level + 1);
	os << indent << ")\n";
	return os;
})

} // namespace bpp::IR
