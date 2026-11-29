/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <IR/bpp.h>
#include <IR/entities/CodeEntity.h>
#include <IR/entities/expressions/bpp/ObjectReference.h>

namespace bpp::IR {

class DeleteStatement : public CodeEntity {
	private:
		std::unique_ptr<ObjectReference> delete_method_call;
	public:
		DeleteStatement() = default;
		~DeleteStatement() override = default;
		DeleteStatement(const DeleteStatement& other) = delete;
		DeleteStatement& operator=(const DeleteStatement& other) = delete;
		DeleteStatement(DeleteStatement&& other) = delete;
		DeleteStatement& operator=(DeleteStatement&& other) = delete;

		void setObjectToDelete(std::unique_ptr<ObjectReference> obj_ref);

		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state) const override;
		PRETTYPRINT_OVERRIDE();
};

} // namespace bpp::IR
