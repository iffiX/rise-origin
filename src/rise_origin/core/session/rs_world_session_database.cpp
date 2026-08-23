// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_session_database.h"

#include <iterator>

#include "rise_origin/utils/interchange/rs_json.h"
#include "rise_origin/utils/rs_exception.h"

namespace rise {

std::vector<std::string> RS_WorldSessionDatabase::getComponentNames() const {
    std::lock_guard lock(_mutex);
    std::vector<std::string> names;
    names.reserve(_ownership.size());
    for (const auto &[component_name, ownership] : _ownership) names.push_back(component_name);
    return names;
}

void RS_WorldSessionDatabase::dropComponent(const std::string &component_name) {
    std::lock_guard lock(_mutex);
    for (auto it = _owner.begin(); it != _owner.end();) {
        it = it->second == component_name ? _owner.erase(it) : std::next(it);
    }
    _ownership.erase(component_name);
}

void RS_WorldSessionDatabase::setOwner(
    RSE_WorldSessionRSCType type,
    const std::string &rsc_name,
    const std::string &component_name
) {
    std::lock_guard lock(_mutex);
    auto key = std::make_pair(type, rsc_name);

    // A characterization has one owner, so a new one takes it from the component owning it.
    if (auto held = _owner.find(key); held != _owner.end()) {
        if (held->second == component_name) return;
        if (auto previous = _ownership.find(held->second); previous != _ownership.end()) {
            _getOwnershipSet(previous->second, type).erase(rsc_name);
        }
    }

    _owner[key] = component_name;
    _getOwnershipSet(_ownership[component_name], type).insert(rsc_name);
}

void RS_WorldSessionDatabase::clearOwner(
    RSE_WorldSessionRSCType type,
    const std::string &rsc_name
) {
    std::lock_guard lock(_mutex);
    auto held = _owner.find(std::make_pair(type, rsc_name));
    if (held == _owner.end()) return;

    if (auto owned = _ownership.find(held->second); owned != _ownership.end()) {
        _getOwnershipSet(owned->second, type).erase(rsc_name);
    }
    _owner.erase(held);
}

std::string RS_WorldSessionDatabase::findOwner(
    RSE_WorldSessionRSCType type,
    const std::string &rsc_name
) const {
    std::lock_guard lock(_mutex);
    auto held = _owner.find(std::make_pair(type, rsc_name));
    return held == _owner.end() ? std::string() : held->second;
}

RS_WorldSessionOwnership RS_WorldSessionDatabase::findOwnership(
    const std::string &component_name
) const {
    std::lock_guard lock(_mutex);
    auto owned = _ownership.find(component_name);
    return owned == _ownership.end() ? RS_WorldSessionOwnership() : owned->second;
}

std::vector<std::string> RS_WorldSessionDatabase::findNames(RSE_WorldSessionRSCType type) const {
    std::lock_guard lock(_mutex);
    std::vector<std::string> names;
    for (const auto &[owned, component_name] : _owner) {
        if (owned.first == type) names.push_back(owned.second);
    }
    return names;
}

std::string RS_WorldSessionDatabase::toJson() const {
    std::lock_guard lock(_mutex);
    RS_JSON root = RS_JSON::object();
    for (const auto &[component_name, ownership] : _ownership) {
        RS_JSON component = RS_JSON::object();
        component["resources"] = ownership.resources;
        component["essences"] = ownership.essences;
        component["entities"] = ownership.entities;
        component["records"] = ownership.records;
        component["signals"] = ownership.signals;
        component["recorders"] = ownership.recorders;
        component["controllers"] = ownership.controllers;
        root[component_name] = component;
    }
    return root.dump();
}

void RS_WorldSessionDatabase::fromJson(const std::string &text) {
    RS_JSON root = RS_JSON::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        RS_THROW(RS_InvalidArgumentException("Session ownership json is not an object"));
    }

    std::lock_guard lock(_mutex);
    _owner.clear();
    _ownership.clear();
    for (const auto &[component_name, component] : root.items()) {
        if (!component.is_object()) {
            RS_THROW(RS_InvalidArgumentException(
                "Session ownership of component '{}' is not an object", component_name
            ));
        }

        RS_WorldSessionOwnership &ownership = _ownership[component_name];
        ownership.resources = component.value("resources", std::unordered_set<std::string>());
        ownership.essences = component.value("essences", std::unordered_set<std::string>());
        ownership.entities = component.value("entities", std::unordered_set<std::string>());
        ownership.records = component.value("records", std::unordered_set<std::string>());
        ownership.signals = component.value("signals", std::unordered_set<std::string>());
        ownership.recorders = component.value("recorders", std::unordered_set<std::string>());
        ownership.controllers = component.value("controllers", std::unordered_set<std::string>());

        for (const std::string &name : ownership.resources)
            _owner[std::make_pair(RSE_WORLD_SESSION_RSC_RESOURCE, name)] = component_name;
        for (const std::string &name : ownership.essences)
            _owner[std::make_pair(RSE_WORLD_SESSION_RSC_ESSENCE, name)] = component_name;
        for (const std::string &name : ownership.entities)
            _owner[std::make_pair(RSE_WORLD_SESSION_RSC_ENTITY, name)] = component_name;
        for (const std::string &name : ownership.records)
            _owner[std::make_pair(RSE_WORLD_SESSION_RSC_RECORD, name)] = component_name;
        for (const std::string &name : ownership.signals)
            _owner[std::make_pair(RSE_WORLD_SESSION_RSC_SIGNAL, name)] = component_name;
        for (const std::string &name : ownership.recorders)
            _owner[std::make_pair(RSE_WORLD_SESSION_RSC_RECORDER, name)] = component_name;
        for (const std::string &name : ownership.controllers)
            _owner[std::make_pair(RSE_WORLD_SESSION_RSC_CONTROLLER, name)] = component_name;
    }
}

std::unordered_set<std::string> &RS_WorldSessionDatabase::_getOwnershipSet(
    RS_WorldSessionOwnership &ownership,
    RSE_WorldSessionRSCType type
) {
    switch (type) {
        case RSE_WORLD_SESSION_RSC_RESOURCE:
            return ownership.resources;
        case RSE_WORLD_SESSION_RSC_ESSENCE:
            return ownership.essences;
        case RSE_WORLD_SESSION_RSC_ENTITY:
            return ownership.entities;
        case RSE_WORLD_SESSION_RSC_RECORD:
            return ownership.records;
        case RSE_WORLD_SESSION_RSC_SIGNAL:
            return ownership.signals;
        case RSE_WORLD_SESSION_RSC_RECORDER:
            return ownership.recorders;
        default:
            return ownership.controllers;
    }
}

}  // namespace rise
