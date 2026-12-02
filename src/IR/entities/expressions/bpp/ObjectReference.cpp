/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <IR/bpp.h>
#include <IR/entities/Object.h>
#include <IR/entities/Method.h>
#include <IR/entities/DataMember.h>
#include <IR/entities/expressions/bpp/Supershell.h>
#include <IR/entities/Program.h>
#include "ObjectReference.h"

#include <error/InternalError.h>

namespace bpp::IR {

#ifndef NDEBUG
std::string get_reference_chain_prettyprint_string(const ObjectReference::ReferenceChain& chain) {
	// E.g.: @object.inner.member
	std::string result = "@";

	bpp_assert(!chain.empty(), "Reference chain is empty");
	const auto* root = chain.getRoot();
	bpp_assert(root != nullptr, "Root object is null");
	result += root->getName();
	for (auto it = std::next(chain.begin()); it != chain.end(); ++it) {
		const auto* obj = *it;
		bpp_assert(obj != nullptr, "Data member in reference chain is null");
		result += '.' + obj->getName();
	}

	if (chain.hasMethod()) {
		const auto* method = chain.getMethod();
		bpp_assert(method != nullptr, "Method is null");
		result += '.' + method->getName();
	}

	return result;
}
#endif // NDEBUG

bpp::CodeGen::CodeSegment ObjectReference::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp_assert(!getReferenceChain().empty(), "Reference chain is empty");
	bpp_assert(getReferenceChain().getRoot() != nullptr, "Object pointer is null");
	bpp::CodeGen::CodeSegment result;

	const auto* root = getReferenceChain().getRoot();
	const auto* last = getReferenceChain().getFinalObject();

	std::string current_address = getCompleteAddressForObject(root, state);
	std::string refString = current_address;

	std::optional<std::string> temporary;
	auto get_temporary = [&temporary, &result, state]() -> const std::string& {
		if (!temporary.has_value()) {
			temporary = "__ref" + std::to_string(state->get_new_temporary());
			result.add_post_code("\nunset -n " + *temporary + "\n");
		}

		return *temporary;
	};

	auto objs = getReferenceChain().view();
	if (!root->isPointer()) objs = objs.subspan(1);

	auto handle_obj = [&](const Object* obj) {
		bpp_assert(obj != nullptr, "Object is nullptr in reference chain");
		// rvalue becomes ${__temporary}__dmSuffix
		std::string t_rvalue = current_address + obj->getAddress();
		if (obj == root) t_rvalue = current_address;
		if (obj == last && isAddressOf() && !getReferenceChain().hasMethod()) {
			refString = t_rvalue;
			return;
		}

		const auto& tmp = get_temporary();
		result.add_pre_code(
			std::format("declare -n {}={} && ", tmp, t_rvalue)
		);
		current_address = "${" + tmp + "}";
		refString = current_address;
	};

	for (const auto* o : objs) handle_obj(o);
	result.add_pre_code("\n");

	if (getReferenceChain().hasMethod()) {
		const auto* method = getReferenceChain().getMethod();
		bpp_assert(method != nullptr, "Method is null");

		bpp::CodeGen::CodeSegment call;

		// Optimization: If the object is stack-like, we *know* its type at compile-time and can skip the vtable lookup.
		if (method->isVirtual() && last->isPointer()) {
			if (state->should_declare_local()) call.add_pre_code("local __func\n");
			call.add_pre_code(
				std::format("bpp____vTable_lookup {} {} __func\n", refString, method->getName())
			);
			call.add_main_code("${__func} " + refString);
			state->requires_vtable_lookup_function = true;
		} else {
			call.add_main_code(method->getAddress() + " " + refString);
		}

		if (!isLvalue() && !isAddressOf()) {
			// Rvalue method call: Implicit supershell
			result.egalitarian_merge(bpp::IR::Supershell::wrap(state, std::move(call)));
		} else {
			// lvalue or explicit address-of:
			// Either way, we write the method's address directly
			result.egalitarian_merge(std::move(call));
		}

		return result; // TODO(@rail5): HACK. Early return in special-case. Unify procedure.
	}

	// Here: No method
	result.add_main_code(std::move(refString));

	return result;
}

PRETTYPRINT_IMPLEMENTATION(ObjectReference, {
	std::string indent(indentation_level * PRETTYPRINT_INDENTATION_AMOUNT, ' ');
	os << indent << "(ObjectReference ";

	if (isAddressOf()) os << '&';
	if (isPointerDereference()) os << '*';

	os << get_reference_chain_prettyprint_string(getReferenceChain())
		<< ")\n";
	return os;
})

} // namespace bpp::IR
