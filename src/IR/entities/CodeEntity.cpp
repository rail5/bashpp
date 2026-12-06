/*
 * Copyright (C) 2026 Andrew S. Rightenburg
 * Bash++: Bash with classes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "CodeEntity.h"

#include <error/InternalError.h>

namespace bpp::IR {

CodeEntity::CodeEntity(CodeEntity&& other) noexcept
	: Entity(std::move(other)),
	children(std::move(other.children))
{
	for (auto& c : children) {
		if (std::holds_alternative<std::unique_ptr<Entity>>(c)) {
			std::get<std::unique_ptr<Entity>>(c)->reparent(this);
		}
	}
}

CodeEntity& CodeEntity::operator=(CodeEntity&& other) noexcept {
	if (this == &other) return *this;

	Entity::operator=(std::move(other));
	children = std::move(other.children);

	for (auto& c : children) {
		if (std::holds_alternative<std::unique_ptr<Entity>>(c)) {
			std::get<std::unique_ptr<Entity>>(c)->reparent(this);
		}
	}

	return *this;
}

void CodeEntity::add(const RawCode& child) {
	// If the previous child is also raw code, merge this raw code with the previous one.
	if (!children.empty() && std::holds_alternative<RawCode>(children.back())) {
		std::get<RawCode>(children.back()) += child;
	} else {
		children.emplace_back(child);
	}
}

void CodeEntity::add(std::unique_ptr<Entity> child) {
	children.emplace_back(std::move(child));
}

bpp::CodeGen::CodeSegment CodeEntity::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp::CodeGen::CodeSegment code_segment;

	for (const auto& child : children) {
		if (std::holds_alternative<RawCode>(child)) {
			code_segment.copy_to_main_code(std::get<RawCode>(child));
		} else if (std::holds_alternative<std::unique_ptr<Entity>>(child)) {
			auto* child_entity = std::get<std::unique_ptr<Entity>>(child).get();
			code_segment.absorb_all_to_main(child_entity->generateCode(state));
		}
	}

	return code_segment;
}

PRETTYPRINT_IMPLEMENTATION(CodeEntity, {
	std::string indent(indentation_level * PRETTYPRINT_INDENTATION_AMOUNT, ' ');

	for (const auto& child : children) {
		if (std::holds_alternative<RawCode>(child)) {
			os << indent;
			prettyprint_raw_code(os, std::get<RawCode>(child));
			os << "\n";
		} else if (std::holds_alternative<std::unique_ptr<Entity>>(child)) {
			std::get<std::unique_ptr<Entity>>(child)->prettyPrint(os, indentation_level);
		}
	}
	return os;
})




LocalScope::LocalScope(LocalScope&& other) noexcept
	: CodeEntity(std::move(other)),
	local_objects(std::move(other.local_objects))
{
	for (auto& o : local_objects) o->reparent(this);
}

LocalScope& LocalScope::operator=(LocalScope&& other) noexcept {
	if (this == &other) return *this;

	CodeEntity::operator=(std::move(other));
	local_objects = std::move(other.local_objects);

	for (auto& o : local_objects) o->reparent(this);

	return *this;
}

Object* LocalScope::getObject(const std::string& name, std::size_t max_visible_index) const {
	// Search local objects first (if allowed)
	const auto number_of_unowned_objects = Entity::getNumberOfKnownObjects();
	if (max_visible_index > number_of_unowned_objects) {
		const auto local_max_visible_index = max_visible_index - number_of_unowned_objects;
		auto* obj = local_objects.find(name, local_max_visible_index);
		if (obj) return obj;
	}

	// If not found in local objects, check parent entities
	// This is precisely the procedure for ordinary (non-code) entities, which can't contain their own local objects
	return Entity::getObject(name, max_visible_index);
}

std::vector<Object*> LocalScope::getAllKnownObjects() const {
	auto result = Entity::getAllKnownObjects();

	// Add local objects
	const auto& local_objs = local_objects.view_entities(); // returns a std::span<const std::unique_ptr<Object>>
	result.reserve(result.size() + local_objs.size());
	std::transform(local_objs.begin(), local_objs.end(), std::back_inserter(result), [](const std::unique_ptr<Object>& obj_ptr) { return obj_ptr.get(); });

	return result;
}

size_t LocalScope::getNumberOfKnownObjects() const {
	return Entity::getNumberOfKnownObjects() + local_objects.size();
}

bool LocalScope::addObject(std::unique_ptr<Object> object) {
	if (getObject(object->getName())) return false; // Object with this name already exists
	if (getClass(object->getName())) return false; // Name conflicts with an existing class

	// Add the object to our local list of owned objects, so that it can be found by name later
	object->reparent(this);
	local_objects.add(std::move(object));
	return true;
}

void LocalScope::adoptObjectsOf(LocalScope* other) {
	auto objects = other->releaseLocalObjects().release_entities();
	local_objects.reserve(local_objects.size() + objects.size());
	for (auto&& obj : objects) {
		bpp_assert(obj != nullptr, "Object pointer in other CodeEntity's local objects is null");
		bpp_assert(
			this->getObject(obj->getName()) == nullptr,
			"Name conflict when adopting local objects from another CodeEntity: " + obj->getName()
		);
		obj->reparent(this);
		local_objects.add(std::move(obj));
	}
}

bpp::IR::OwnedEntityList<Object> LocalScope::releaseLocalObjects() {
	return std::move(local_objects);
}

bool LocalScope::managesObjectLifetimes() const {
	for (const auto& o : local_objects.view_entities()) {
		if (o->isNonprimitive()) return true;
	}
	return false;
}

bpp::CodeGen::CodeSegment LocalScope::createScopeFrame(bpp::CodeGen::CodeGenState* state, bool force) const {
	bpp_assert(state != nullptr, "State pointer is null");
	if (!force && !managesObjectLifetimes()) return {}; // Don't bother creating a scope frame if we're not going to use it
	if (managesObjectLifetimes()) state->requires_global_object_stack = true;
	state->scope_frames.insert(this);
	bpp::CodeGen::CodeSegment result;
	result.add_main_code("\n__scopeFrames+=(0)\n");
	return result;
}

bpp::CodeGen::CodeSegment LocalScope::destroyScopeFrame(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	if (!state->has_scope_frame(this)) return {};
	bpp::CodeGen::CodeSegment result;

	// Destroy objects in reverse order of creation
	if (managesObjectLifetimes()) result.add_main_code("\nbpp____destroy_objectStack ${__scopeFrames[-1]}");
	result.add_main_code("\nunset __scopeFrames[-1]\n");
	return result;
}

bpp::CodeGen::CodeSegment LocalScope::markLoopFrame(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	if (!state->has_scope_frame(this)) return {};
	bpp::CodeGen::CodeSegment result;
	result.add_main_code("\ndeclare -a __loopFrames\n");
	result.add_main_code("__loopFrames+=(${#__scopeFrames[@]})\n");
	return result;
}

bpp::CodeGen::CodeSegment LocalScope::unmarkLoopFrame(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	if (!state->has_scope_frame(this)) return {};
	bpp::CodeGen::CodeSegment result;
	result.add_main_code("\nunset __loopFrames[-1]\n");
	return result;
}

bpp::CodeGen::CodeSegment LocalScope::generateCode(bpp::CodeGen::CodeGenState* state) const {
	bpp_assert(state != nullptr, "State pointer is null");
	bpp::CodeGen::CodeSegment code_segment;

	code_segment.absorb_all_to_main(createScopeFrame(state, false));
	code_segment.absorb_all_to_main(CodeEntity::generateCode(state));
	code_segment.absorb_all_to_main(destroyScopeFrame(state));

	return code_segment;
}

} // namespace bpp::IR
