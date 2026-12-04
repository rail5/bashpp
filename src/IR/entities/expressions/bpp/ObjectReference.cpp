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

std::string ObjectReference::ReferenceChain::prettyPrint() const {
	// E.g.: @object.inner.member
	std::string result = "@";

	bpp_assert(!chain.empty(), "Reference chain is empty");
	const auto* root = getRoot();
	bpp_assert(root != nullptr, "Root object is null");
	result += root->getName();
	for (auto it = std::next(chain.begin()); it != chain.end(); ++it) {
		const auto* obj = *it;
		bpp_assert(obj != nullptr, "Data member in reference chain is null");
		result += '.' + obj->getName();
	}

	if (hasMethod()) {
		const auto* method = getMethod();
		bpp_assert(method != nullptr, "Method is null");
		result += '.' + method->getName();
	}

	return result;
}

bpp::CodeGen::CodeSegment ObjectReference::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp_assert(!getReferenceChain().empty(), "Reference chain is empty");
	bpp_assert(getReferenceChain().getRoot() != nullptr, "Object pointer is null");
	bpp::CodeGen::CodeSegment result;

	const auto* root = getReferenceChain().getRoot();
	const auto* last = getReferenceChain().getFinalObject();

	std::string current_address = getCompleteAddressForObject(root, state);
	bool force_static_resolution = last->getName() == "super";

	auto objs = getReferenceChain().view();
	if (!root->isPointer()) objs = objs.subspan(1);

	// If we're doing address-of (&@obj) and not calling a method,
	// the final link IS the result, and shouldn't be wrapped in a nameref.
	const bool leaf_is_result = isAddressOf() && !getReferenceChain().hasMethod();
	if (leaf_is_result && !objs.empty()) objs = objs.first(objs.size() - 1);

	for (std::size_t i = 0; i < objs.size(); ++i) {
		const auto* obj = objs[i];
		bpp_assert(obj != nullptr, "Object is nullptr in reference chain");
		// rvalue becomes ${__temporary}__dmSuffix
		const std::string address = (obj == root)
			? current_address
			: current_address + obj->getAddress();

		if (i != 0) result.add_pre_code(" && ");

		const auto tmp = "__ref" + std::to_string(state->get_new_temporary());
		result.add_pre_code(std::format("declare -n {}={}", tmp, address));
		result.add_post_code("\nunset -n " + tmp);
		current_address = "${" + tmp + "}";
	}

	std::string refString = current_address;
	if (leaf_is_result && last != root) refString += last->getAddress();

	if (!result.get_pre_code().empty()) result.add_pre_code("\n");
	if (!result.get_post_code().empty()) result.add_post_code("\n");

	if (getReferenceChain().hasMethod()) {
		const auto* method = getReferenceChain().getMethod();
		bpp_assert(method != nullptr, "Method is null");

		bpp::CodeGen::CodeSegment call;

		// Optimization: If the object is stack-like, we *know* its type at compile-time and can skip the vtable lookup.
		if (method->isVirtual() && last->isPointer() && !force_static_resolution) {
			if (state->should_declare_local()) call.add_pre_code("local __func\n");
			call.add_pre_code(
				std::format("bpp____vTable_lookup {} {} __func\n", refString, method->getName())
			);
			call.add_main_code("${__func} " + refString);
			state->requires_vtable_lookup_function = true;
		} else {
			call.add_main_code(method->getAddress() + " " + refString);
		}

		// If rvalue method call: Implicit supershell
		if (!isLvalue() && !isAddressOf()) call = Supershell::wrap(state, std::move(call));
		// If lvalue or explicit address-of: either way, we write the method's address directly

		result.egalitarian_merge(std::move(call));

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

	os << getReferenceChain().prettyPrint()
		<< ")\n";
	return os;
})

} // namespace bpp::IR
