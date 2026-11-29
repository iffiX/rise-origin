// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_supervisor_database.h"

#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_exception.h"

namespace rise {

RS_WorldSupervisorDatabase::RS_WorldSupervisorDatabase(
    const rsc::RSC_SimulationUserAuthenticationConstant &authentication
)
    : _authentication(authentication) {}

/*****************************************************************
 * Users
 *****************************************************************/
RSE_WorldUserType RS_WorldSupervisorDatabase::authenticate(
    const std::string &user_name,
    const std::string &password
) const {
    std::lock_guard lock(_table_mutex);
    for (const auto &one : _authentication.accounts) {
        if (one.name != user_name) continue;
        // The password never reaches an error or a log, so a refusal says only which user was
        // asked for.
        if (one.password != password) {
            RS_THROW(RS_InvalidAccessException("User '{}' was refused", user_name));
        }
        return one.type == rsc::RSE_SIMULATION_USER_TYPE_ADMINISTRATOR
                   ? RSE_WORLD_USER_TYPE_ADMINISTRATOR
                   : RSE_WORLD_USER_TYPE_REGULAR;
    }
    RS_THROW(RS_InvalidAccessException("User '{}' was refused", user_name));
}

RSE_WorldUserType RS_WorldSupervisorDatabase::findUserType(const std::string &user_name) const {
    if (user_name == RS_WORLD_ROOT_USER) return RSE_WORLD_USER_TYPE_ADMINISTRATOR;
    std::lock_guard lock(_table_mutex);
    for (const auto &one : _authentication.accounts) {
        if (one.name != user_name) continue;
        return one.type == rsc::RSE_SIMULATION_USER_TYPE_ADMINISTRATOR
                   ? RSE_WORLD_USER_TYPE_ADMINISTRATOR
                   : RSE_WORLD_USER_TYPE_REGULAR;
    }
    RS_THROW(RS_InvalidAccessException("User '{}' is unknown", user_name));
}

std::vector<std::string> RS_WorldSupervisorDatabase::getUserNames() const {
    std::lock_guard lock(_table_mutex);
    std::vector<std::string> names;
    names.reserve(_authentication.accounts.size());
    for (const auto &one : _authentication.accounts) names.push_back(one.name);
    return names;
}

/*****************************************************************
 * Objects
 *****************************************************************/
void RS_WorldSupervisorDatabase::setWorldName(const std::string &name) {
    std::lock_guard lock(_table_mutex);
    _world_name = name;
}

std::string RS_WorldSupervisorDatabase::getWorldName() const {
    std::lock_guard lock(_table_mutex);
    return _world_name;
}

void RS_WorldSupervisorDatabase::setSimulation(const rsc::RSC_Simulation &simulation) {
    std::lock_guard lock(_table_mutex);
    _simulation = simulation;
}

rsc::RSC_Simulation RS_WorldSupervisorDatabase::getSimulation() const {
    std::lock_guard lock(_table_mutex);
    return _simulation;
}

RS_WorldCharacterizationNames RS_WorldSupervisorDatabase::getObjectNames() const {
    std::lock_guard lock(_table_mutex);
    RS_WorldCharacterizationNames names;
    for (const auto &[name, row] : _objects) _addName(names, name);
    return names;
}

void RS_WorldSupervisorDatabase::addObject(
    const RS_WorldCharacterizationName &name,
    const std::string &user_name,
    RGid gid
) {
    std::lock_guard lock(_table_mutex);
    ObjectRow row;
    row.owner = user_name;
    row.gid = gid;
    _objects[name] = std::move(row);
    if (gid != RS_NULL_GID) _gid_to_characterization_names[RIndex(name.type)][gid] = name.name;
}

void RS_WorldSupervisorDatabase::removeObject(const RS_WorldCharacterizationName &name) {
    std::lock_guard lock(_table_mutex);
    if (auto it = _objects.find(name); it != _objects.end()) {
        _gid_to_characterization_names[RIndex(name.type)].erase(it->second.gid);
        _objects.erase(it);
    }
    if (auto it = _dependencies.find(name); it != _dependencies.end()) {
        for (const auto &on_name : it->second) {
            auto dependents_it = _dependents.find(on_name);
            if (dependents_it == _dependents.end()) continue;
            dependents_it->second.erase(name);
            if (dependents_it->second.empty()) _dependents.erase(dependents_it);
        }
        _dependencies.erase(it);
    }
    if (auto it = _dependents.find(name); it != _dependents.end()) {
        for (const auto &dependent : it->second) {
            auto dependencies_it = _dependencies.find(dependent);
            if (dependencies_it == _dependencies.end()) continue;
            dependencies_it->second.erase(name);
            if (dependencies_it->second.empty()) _dependencies.erase(dependencies_it);
        }
        _dependents.erase(it);
    }
}

void RS_WorldSupervisorDatabase::setObjectFrozen(
    const RS_WorldCharacterizationName &name,
    bool is_frozen
) {
    std::lock_guard lock(_table_mutex);
    auto it = _objects.find(name);
    if (it != _objects.end()) it->second.is_frozen = is_frozen;
}

bool RS_WorldSupervisorDatabase::hasObject(const RS_WorldCharacterizationName &name) const {
    std::lock_guard lock(_table_mutex);
    return _objects.count(name) > 0;
}

RGid RS_WorldSupervisorDatabase::findObjectGID(const RS_WorldCharacterizationName &name) const {
    std::lock_guard lock(_table_mutex);
    auto it = _objects.find(name);
    return it == _objects.end() ? RS_NULL_GID : it->second.gid;
}

std::string RS_WorldSupervisorDatabase::findObjectName(RSE_WorldRSCType type, RGid gid) const {
    std::lock_guard lock(_table_mutex);
    const auto &names = _gid_to_characterization_names[RIndex(type)];
    auto it = names.find(gid);
    return it == names.end() ? std::string() : it->second;
}

std::string RS_WorldSupervisorDatabase::findObjectOwner(
    const RS_WorldCharacterizationName &name
) const {
    std::lock_guard lock(_table_mutex);
    auto it = _objects.find(name);
    return it == _objects.end() ? std::string() : it->second.owner;
}

RS_WorldCharacterizationNames RS_WorldSupervisorDatabase::findObjectsOwnedBy(
    const std::string &user_name
) const {
    std::lock_guard lock(_table_mutex);
    RS_WorldCharacterizationNames names;
    for (const auto &[name, row] : _objects) {
        if (row.owner == user_name) _addName(names, name);
    }
    return names;
}

bool RS_WorldSupervisorDatabase::isObjectFrozen(const RS_WorldCharacterizationName &name) const {
    std::lock_guard lock(_table_mutex);
    auto it = _objects.find(name);
    return it != _objects.end() && it->second.is_frozen;
}

/*****************************************************************
 * Dependencies
 *****************************************************************/
void RS_WorldSupervisorDatabase::addDependency(
    const RS_WorldCharacterizationName &name,
    const RS_WorldCharacterizationName &on_name
) {
    std::lock_guard lock(_table_mutex);
    _dependencies[name].insert(on_name);
    _dependents[on_name].insert(name);
}

void RS_WorldSupervisorDatabase::removeDependency(
    const RS_WorldCharacterizationName &name,
    const RS_WorldCharacterizationName &on_name
) {
    std::lock_guard lock(_table_mutex);
    if (auto it = _dependencies.find(name); it != _dependencies.end()) {
        it->second.erase(on_name);
        if (it->second.empty()) _dependencies.erase(it);
    }
    if (auto it = _dependents.find(on_name); it != _dependents.end()) {
        it->second.erase(name);
        if (it->second.empty()) _dependents.erase(it);
    }
}

bool RS_WorldSupervisorDatabase::hasDependency(
    const RS_WorldCharacterizationName &name,
    const RS_WorldCharacterizationName &on_name
) const {
    std::lock_guard lock(_table_mutex);
    auto it = _dependencies.find(name);
    return it != _dependencies.end() && it->second.count(on_name) > 0;
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisorDatabase::findDependencies(
    const RS_WorldCharacterizationName &name
) const {
    std::lock_guard lock(_table_mutex);
    auto it = _dependencies.find(name);
    if (it == _dependencies.end()) return {};
    return {it->second.begin(), it->second.end()};
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisorDatabase::findDependents(
    const RS_WorldCharacterizationName &name
) const {
    std::lock_guard lock(_table_mutex);
    auto it = _dependents.find(name);
    if (it == _dependents.end()) return {};
    return {it->second.begin(), it->second.end()};
}

std::vector<RS_WorldCharacterizationName> RS_WorldSupervisorDatabase::findDependentsRecursively(
    const std::vector<RS_WorldCharacterizationName> &names
) const {
    std::lock_guard lock(_table_mutex);

    // Depth first over the dependents, each name written after everything built on it, so the
    // finishing order removes dependents first.
    std::vector<RS_WorldCharacterizationName> finished;
    std::set<RS_WorldCharacterizationName> is_finished;
    std::set<RS_WorldCharacterizationName> is_on_path;
    std::vector<std::pair<RS_WorldCharacterizationName, bool>> stack;
    for (const auto &root : names) {
        if (is_finished.count(root) > 0) continue;
        stack.emplace_back(root, false);
        while (!stack.empty()) {
            auto [name, is_expanded] = stack.back();
            stack.pop_back();
            if (is_expanded) {
                is_on_path.erase(name);
                is_finished.insert(name);
                finished.push_back(name);
                continue;
            }
            if (is_finished.count(name) > 0) continue;
            if (is_on_path.count(name) > 0) {
                RS_THROW(
                    RS_InvalidOperationException("Dependencies of '{}' form a cycle", name.name)
                );
            }
            is_on_path.insert(name);
            stack.emplace_back(name, true);
            if (auto it = _dependents.find(name); it != _dependents.end()) {
                for (const auto &dependent : it->second) {
                    if (is_finished.count(dependent) == 0) stack.emplace_back(dependent, false);
                }
            }
        }
    }
    return finished;
}

void RS_WorldSupervisorDatabase::_addName(
    RS_WorldCharacterizationNames &names,
    const RS_WorldCharacterizationName &name
) {
    switch (name.type) {
        case RSE_WORLD_RSC_RESOURCE:
            names.resources.push_back(name.name);
            break;
        case RSE_WORLD_RSC_ESSENCE:
            names.essences.push_back(name.name);
            break;
        case RSE_WORLD_RSC_ENTITY:
            names.entities.push_back(name.name);
            break;
        case RSE_WORLD_RSC_RECORD:
            names.records.push_back(name.name);
            break;
        case RSE_WORLD_RSC_SIGNAL:
            names.signals.push_back(name.name);
            break;
        case RSE_WORLD_RSC_RECORDER:
            names.recorders.push_back(name.name);
            break;
        case RSE_WORLD_RSC_CONTROLLER:
            names.controllers.push_back(name.name);
            break;
    }
}

}  // namespace rise
