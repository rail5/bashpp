/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <IR/bpp.h>
#include <IR/entities/expressions/String.h>
#include <IR/entities/expressions/bpp/ObjectReference.h>

namespace bpp::IR {

class ValueAssignment : public StringType {
	private:
		bool lvalue_nonprimitive = false;
		std::unique_ptr<ObjectReference> rvalue_reference;

		bool array_assignment = false; // E.g arr=()
		bool adding = false; // E.g. arr+=("value")
	public:
		ValueAssignment() = default;
		~ValueAssignment() override = default;
		ValueAssignment(const ValueAssignment& other) = delete;
		ValueAssignment& operator=(const ValueAssignment& other) = delete;
		ValueAssignment(ValueAssignment&& other) = delete;
		ValueAssignment& operator=(ValueAssignment&& other) = delete;

		void setLvalueNonprimitive(bool is_nonprimitive) { lvalue_nonprimitive = is_nonprimitive; }
		void setRvalueReference(std::unique_ptr<ObjectReference> obj) { rvalue_reference = std::move(obj); }
		void setArrayAssignment(bool is_array_assignment) { array_assignment = is_array_assignment; }
		void setAdding(bool is_adding) { adding = is_adding; }

		bool isLvalueNonprimitive() const { return lvalue_nonprimitive; }
		bool isRvalueNonprimitive() const { return rvalue_reference != nullptr; }
		const ObjectReference* getRvalueReference() const { return rvalue_reference.get(); }
		bool isArrayAssignment() const { return array_assignment; }
		bool isAdding() const { return adding; }

		std::unique_ptr<ObjectReference> releaseRvalueReference() { return std::move(rvalue_reference); }

		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state) const override;
		PRETTYPRINT_OVERRIDE();
};

} // namespace bpp::IR
