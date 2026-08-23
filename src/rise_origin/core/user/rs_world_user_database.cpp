// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_user_database.h"

namespace rise {

RS_WorldUserDatabase::RS_WorldUserDatabase(
    const rsc::RSC_SimulationUserAuthenticationConstant &authentication
)
    : _authentication(authentication) {}

RSE_WorldUserType RS_WorldUserDatabase::authenticate(
    const std::string &user_name,
    const std::string &password
) const {
    std::lock_guard lock(_mutex);
    for (const auto &one : _authentication.accounts) {
        if (one.name != user_name) continue;
        // The password never reaches an error or a log, so a refusal says only which account was
        // asked for.
        if (one.password != password) {
            RS_THROW(RS_InvalidAccessException("Account '{}' was refused", user_name));
        }
        return one.type == rsc::RSE_SIMULATION_USER_TYPE_ADMINISTRATOR
                   ? RSE_WORLD_USER_TYPE_ADMINISTRATOR
                   : RSE_WORLD_USER_TYPE_REGULAR;
    }
    RS_THROW(RS_InvalidAccessException("Account '{}' was refused", user_name));
}

std::vector<std::string> RS_WorldUserDatabase::getUserNames() const {
    std::lock_guard lock(_mutex);
    std::vector<std::string> names;
    names.reserve(_authentication.accounts.size());
    for (const auto &one : _authentication.accounts) names.push_back(one.name);
    return names;
}

void RS_WorldUserDatabase::dropUser(const std::string &user_name) {
    std::lock_guard lock(_mutex);
    for (auto it = _owner.begin(); it != _owner.end();) {
        it = it->second == user_name ? _owner.erase(it) : std::next(it);
    }
    _ownership.erase(user_name);
}

void RS_WorldUserDatabase::setOwner(
    RSE_WorldUserRSCType type,
    const std::string &rsc_name,
    const std::string &user_name
) {
    std::lock_guard lock(_mutex);
    auto key = std::make_pair(type, rsc_name);

    // A characterization has one owner, so handing it over takes it out of the hands holding it.
    if (auto held = _owner.find(key); held != _owner.end()) {
        if (held->second == user_name) return;
        if (auto previous = _ownership.find(held->second); previous != _ownership.end()) {
            _getOwnershipSet(previous->second, type).erase(rsc_name);
        }
    }

    _owner[key] = user_name;
    _getOwnershipSet(_ownership[user_name], type).insert(rsc_name);
}

void RS_WorldUserDatabase::clearOwner(RSE_WorldUserRSCType type, const std::string &rsc_name) {
    std::lock_guard lock(_mutex);
    auto held = _owner.find(std::make_pair(type, rsc_name));
    if (held == _owner.end()) return;

    if (auto owned = _ownership.find(held->second); owned != _ownership.end()) {
        _getOwnershipSet(owned->second, type).erase(rsc_name);
    }
    _owner.erase(held);
}

std::string RS_WorldUserDatabase::findOwner(
    RSE_WorldUserRSCType type,
    const std::string &rsc_name
) const {
    std::lock_guard lock(_mutex);
    auto held = _owner.find(std::make_pair(type, rsc_name));
    return held == _owner.end() ? std::string() : held->second;
}

RS_WorldUserOwnership RS_WorldUserDatabase::findOwnership(const std::string &user_name) const {
    std::lock_guard lock(_mutex);
    auto owned = _ownership.find(user_name);
    return owned == _ownership.end() ? RS_WorldUserOwnership() : owned->second;
}

std::unordered_set<std::string> &RS_WorldUserDatabase::_getOwnershipSet(
    RS_WorldUserOwnership &ownership,
    RSE_WorldUserRSCType type
) {
    switch (type) {
        case RSE_WORLD_USER_RSC_RESOURCE:
            return ownership.resources;
        case RSE_WORLD_USER_RSC_ESSENCE:
            return ownership.essences;
        case RSE_WORLD_USER_RSC_ENTITY:
            return ownership.entities;
        case RSE_WORLD_USER_RSC_RECORD:
            return ownership.records;
        case RSE_WORLD_USER_RSC_SIGNAL:
            return ownership.signals;
        case RSE_WORLD_USER_RSC_RECORDER:
            return ownership.recorders;
        default:
            return ownership.controllers;
    }
}

}  // namespace rise
