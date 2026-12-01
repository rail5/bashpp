/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <IR/bpp.h>
#include <IR/entities/CodeEntity.h>
#include <IR/entities/expressions/String.h>

namespace bpp::IR {

class BashWhileOrUntilStatement : public LocalScope {
	private:
		bool is_until = false;
		std::unique_ptr<StringType> condition;
	public:
		BashWhileOrUntilStatement() = default;
		~BashWhileOrUntilStatement() override = default;
		BashWhileOrUntilStatement(const BashWhileOrUntilStatement& other) = delete;
		BashWhileOrUntilStatement& operator=(const BashWhileOrUntilStatement& other) = delete;
		BashWhileOrUntilStatement(BashWhileOrUntilStatement&& other) = delete;
		BashWhileOrUntilStatement& operator=(BashWhileOrUntilStatement&& other) = delete;

		bool isUntil() const { return is_until; }
		void setIsUntil(bool until) { is_until = until; }
		const StringType* getCondition() const { return condition.get(); }
		void setCondition(std::unique_ptr<StringType> cond) { condition = std::move(cond); }

		bpp::CodeGen::CodeSegment generateCode(bpp::CodeGen::CodeGenState* state) const override;
		PRETTYPRINT_OVERRIDE();
};

} // namespace bpp::IR
