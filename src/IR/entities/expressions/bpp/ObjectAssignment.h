/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <IR/bpp.h>
#include <IR/entities/expressions/String.h>
#include <IR/entities/expressions/bpp/ObjectReference.h>
#include <IR/entities/expressions/ValueAssignment.h>

namespace bpp::IR {

/**
 * @brief An assignment statement where the left-hand side is an object reference
 *
 * E.g., @object.dataMember="value"
 * Nonprimitive copies (@obj1=@obj2) are not handled here, but by a call to @lhs.__copy
 */
class ObjectAssignment : public StringType {
	private:
		std::unique_ptr<ObjectReference> lhs;
		std::unique_ptr<ValueAssignment> rhs;
	public:
		ObjectAssignment() = default;
		~ObjectAssignment() override = default;
		ObjectAssignment(const ObjectAssignment& other) = delete;
		ObjectAssignment& operator=(const ObjectAssignment& other) = delete;
		ObjectAssignment(ObjectAssignment&& other) = delete;
		ObjectAssignment& operator=(ObjectAssignment&& other) = delete;

		void setLHS(std::unique_ptr<ObjectReference> l) {
			lhs = std::move(l);
			lhs->setLvalue(true);

			// If the reference is a primitive data member, we're assigning something to the *address* of the data member
			// FIXME(@rail5): This is almost certainly not the proper place for this concern
			if (lhs->isPrimitive()) lhs->setAddressOf(true);
		}
		void setRHS(std::unique_ptr<ValueAssignment> r) { rhs = std::move(r); }

		const ObjectReference* getLHS() const { return lhs.get(); }
		std::unique_ptr<ObjectReference> releaseLHS() { return std::move(lhs); }
		const ValueAssignment* getRHS() const { return rhs.get(); }
		std::unique_ptr<ValueAssignment> releaseRHS() { return std::move(rhs); }

		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state) const override;
		PRETTYPRINT_OVERRIDE();
};

} // namespace bpp::IR
