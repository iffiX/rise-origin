// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rise_origin/core/rs_world_session.h"

#include <fstream>
#include <sstream>
#include <unordered_set>
#include <utility>
#include <vector>

#include "rise_origin/core/rs_world_session_component.h"
#include "rise_origin/utils/rs_exception.h"
#include "rs_world_session_database.h"
#include "rs_world_session_handle.h"
#include "rs_world_session_name.h"

namespace rise {

RS_WorldSession::RS_WorldSession(
    std::shared_ptr<RS_WorldHandle> handle,
    std::shared_ptr<RS_WorldCallback> callback,
    std::string session_path
)
    : _raw(std::move(handle)),
      _callback(std::move(callback)),
      _session_path(std::move(session_path)),
      _database(std::make_unique<RS_WorldSessionDatabase>()) {
    _loadDatabase();
    _core_component = _makeCoreComponent();

    // The monitor thread starts after everything above that throws. An exception leaving this
    // constructor with the thread running ends the process.
    _monitor_thread = std::thread([this]() { _monitorThreadFunc(); });

    // The callback is taken last, since a step can arrive the moment it is, and it runs over what
    // is built above.
    _callback->setCallback([this](RBigFloat time, std::vector<RS_WorldController> controllers) {
        _onCallback(time, std::move(controllers));
    });
}

RS_WorldSession::~RS_WorldSession() {
    // Detach components here so their threads and handles tear down before library unload at exit.
    _detachComponents();
    if (_callback) _callback->resetCallback();
    _stopMonitor();

    // The file is written after the monitor drained, so it holds what actually happened.
    if (!_session_path.empty()) {
        std::ofstream file(_session_path);
        if (file) file << _database->toJson();
    }
}

bool RS_WorldSession::hasComponent(const std::string &name) const {
    std::lock_guard lock(_component_mutex);
    return _components.count(name) != 0;
}

void RS_WorldSession::addComponent(
    std::shared_ptr<RS_WorldSessionComponent> component,
    RSE_WorldSessionScope scope
) {
    const std::string name = component->name();
    checkWorldSessionComponentName(name);
    if (name == RS_WORLD_SESSION_CORE_NAME) {
        RS_THROW(RS_DuplicateException(
            "'{}' is the session's own component name and cannot be taken", name
        ));
    }
    std::lock_guard attach_lock(_attach_mutex);
    if (hasComponent(name)) {
        RS_THROW(RS_DuplicateException("Session component '{}' is already attached", name));
    }
    // onAttach runs with the component mutex unlocked. It waits for a world task, the task
    // finishes only when the world steps, and a step locks the mutex.
    component->onAttach(_makeAccess(scope, name));
    std::lock_guard lock(_component_mutex);
    _components.emplace(name, std::move(component));
}

void RS_WorldSession::removeComponent(const std::string &name) {
    std::shared_ptr<RS_WorldSessionComponent> component;
    {
        std::lock_guard lock(_component_mutex);
        auto found = _components.find(name);
        if (found == _components.end()) {
            RS_THROW(RS_NotFoundException("Session component '{}' not found", name));
        }
        component = std::move(found->second);
        _components.erase(found);
    }
    component->onDetach();
    _database->dropComponent(name);
}

std::shared_ptr<RS_WorldSessionComponentGeneric> RS_WorldSession::getCoreComponent() {
    return _core_component;
}

void RS_WorldSession::save(const std::string &path) {
    const std::string &target = path.empty() ? _session_path : path;
    if (target.empty()) {
        RS_THROW(RS_InvalidArgumentException("This session has no path to save to"));
    }

    std::ofstream file(target);
    if (!file) RS_THROW(RS_IOException("Session cannot be written to '{}'", target));
    file << _database->toJson();
}

void RS_WorldSession::run(bool is_blocking) {
    if (is_blocking) {
        _raw->waitForEnd();
        _detachComponents();
    }
}

RS_WorldTask RS_WorldSession::_queueTakeOwnership(
    RSE_WorldRSCType type,
    const std::string &name,
    const std::string &component_name,
    const RS_WorldTask &task
) {
    if (name.empty()) return task;
    return _queueChange(type, name, component_name, task, true);
}

RS_WorldTask RS_WorldSession::_queueDropOwnership(
    RSE_WorldRSCType type,
    const std::string &name,
    const RS_WorldTask &task
) {
    if (name.empty()) return task;
    return _queueChange(type, name, {}, task, false);
}

std::string RS_WorldSession::_findOwner(RSE_WorldRSCType type, const std::string &name) {
    return _database->findOwner(type, name);
}

RS_WorldCharacterizationNames RS_WorldSession::_findOwnership(const std::string &component_name) {
    RS_WorldSessionOwnership ownership = _database->findOwnership(component_name);

    RS_WorldCharacterizationNames names;
    names.resources.assign(ownership.resources.begin(), ownership.resources.end());
    names.essences.assign(ownership.essences.begin(), ownership.essences.end());
    names.entities.assign(ownership.entities.begin(), ownership.entities.end());
    names.records.assign(ownership.records.begin(), ownership.records.end());
    names.signals.assign(ownership.signals.begin(), ownership.signals.end());
    names.recorders.assign(ownership.recorders.begin(), ownership.recorders.end());
    names.controllers.assign(ownership.controllers.begin(), ownership.controllers.end());
    return names;
}

void RS_WorldSession::_monitorThreadFunc() {
    while (true) {
        OwnershipChange change;
        {
            std::unique_lock lock(_pending_mutex);
            _pending_cv.wait(lock, [this]() {
                return _is_monitor_stopped || !_pending_changes.empty();
            });
            if (_pending_changes.empty()) return;
            change = std::move(_pending_changes.front());
            _pending_changes.pop_front();
        }

        RS_WorldTaskData data = change.task.get();
        _recordChange(change.type, change.name, change.component_name, data, change.is_added);

        // The caller's task finishes here, so waiting for it reads ownership already recorded.
        change.promise.set_value(std::move(data));
    }
}

void RS_WorldSession::_stopMonitor() {
    {
        std::lock_guard lock(_pending_mutex);
        _is_monitor_stopped = true;
    }
    _pending_cv.notify_all();
    if (_monitor_thread.joinable()) _monitor_thread.join();
}

RS_WorldTask RS_WorldSession::_queueChange(
    RSE_WorldRSCType type,
    const std::string &name,
    const std::string &component_name,
    const RS_WorldTask &task,
    bool is_added
) {
    OwnershipChange change;
    change.type = type;
    change.name = name;
    change.component_name = component_name;
    change.task = task;
    change.is_added = is_added;
    RS_WorldTask answer(change.promise.get_future().share());

    {
        std::lock_guard lock(_pending_mutex);
        _pending_changes.push_back(std::move(change));
    }
    _pending_cv.notify_one();
    return answer;
}

void RS_WorldSession::_recordChange(
    RSE_WorldRSCType type,
    const std::string &name,
    const std::string &component_name,
    const RS_WorldTaskData &data,
    bool is_added
) {
    // A failed task means no ownership change.
    if (data.is<RS_WorldTaskDataFailed>()) return;

    if (is_added) {
        _database->setOwner(type, name, component_name);
    } else {
        _database->clearOwner(type, name);
    }
}

void RS_WorldSession::_loadDatabase() {
    if (!_session_path.empty()) {
        std::ifstream file(_session_path);
        if (file) {
            std::stringstream text;
            text << file.rdbuf();
            _database->fromJson(text.str());
        }
    }

    RS_WorldCharacterizationNames world = _raw->getWorldCharacterizationNames();
    RS_WorldCharacterizationNames owned = _raw->getOwnedCharacterizationNames();
    _loadDatabaseKind(RSE_WORLD_RSC_RESOURCE, world.resources, owned.resources);
    _loadDatabaseKind(RSE_WORLD_RSC_ESSENCE, world.essences, owned.essences);
    _loadDatabaseKind(RSE_WORLD_RSC_ENTITY, world.entities, owned.entities);
    _loadDatabaseKind(RSE_WORLD_RSC_RECORD, world.records, owned.records);
    _loadDatabaseKind(RSE_WORLD_RSC_SIGNAL, world.signals, owned.signals);
    _loadDatabaseKind(RSE_WORLD_RSC_RECORDER, world.recorders, owned.recorders);
    _loadDatabaseKind(RSE_WORLD_RSC_CONTROLLER, world.controllers, owned.controllers);
}

void RS_WorldSession::_loadDatabaseKind(
    RSE_WorldRSCType type,
    const std::vector<std::string> &world_names,
    const std::vector<std::string> &owned_names
) {
    // A saved row for a name the world no longer carries is dropped.
    std::unordered_set<std::string> present(world_names.begin(), world_names.end());
    for (const std::string &name : _database->findNames(type)) {
        if (present.count(name) == 0) _database->clearOwner(type, name);
    }

    // What the account owns and no component claims goes to the core component, which stands for
    // the session itself.
    for (const std::string &name : owned_names) {
        if (_database->findOwner(type, name).empty()) {
            _database->setOwner(type, name, RS_WORLD_SESSION_CORE_NAME);
        }
    }
}

/*****************************************************************
 * Components
 *****************************************************************/
RS_WorldSessionAccess
RS_WorldSession::_makeAccess(RSE_WorldSessionScope scope, const std::string &name) {
    return RS_WorldSessionAccess(
        this,
        std::make_shared<RS_WorldSessionHandle>(this, _raw, name, scope),
        name,
        scope,
        _controllers,
        _broker
    );
}

std::shared_ptr<RS_WorldSessionComponentGeneric> RS_WorldSession::_makeCoreComponent() {
    auto core = std::make_shared<RS_WorldSessionComponentGeneric>(RS_WORLD_SESSION_CORE_NAME);
    core->onAttach(_makeAccess(RSE_WORLD_SESSION_SCOPE_OWNED, RS_WORLD_SESSION_CORE_NAME));
    return core;
}

void RS_WorldSession::_detachComponents() {
    std::vector<std::shared_ptr<RS_WorldSessionComponent>> components;
    {
        std::lock_guard lock(_component_mutex);
        // Idempotent so run() and the destructor can both call it without detaching twice.
        if (_is_detached) return;
        _is_detached = true;
        for (auto &entry : _components) components.push_back(entry.second);
    }
    _core_component->onDetach();
    for (auto &component : components) component->onDetach();
}

void RS_WorldSession::_onCallback(RBigFloat time, std::vector<RS_WorldController> controllers) {
    // Locked for the whole step. A component gets no step once it is removed or detached.
    std::lock_guard lock(_component_mutex);
    if (_is_detached) return;
    _controllers = std::move(controllers);

    _core_component->onCallback(time, _pool);
    for (auto &entry : _components) entry.second->onCallback(time, _pool);
    _pool.wait();
}

}  // namespace rise
