// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_local_handle.h"

#include <memory>
#include <utility>

#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/string/rs_format.h"
#include "rs_world_raw_handle.h"

namespace rise {

RS_WorldLocalHandle::RS_WorldLocalHandle(const std::shared_ptr<RS_World> &world)
    : RS_WorldForwardHandle(std::make_shared<RS_WorldRawHandle>(world)), _world(world) {
    _monitor_thread = std::thread([this]() { _monitorThreadFunc(); });
}

RS_WorldLocalHandle::~RS_WorldLocalHandle() { _stopMonitor(); }

void RS_WorldLocalHandle::takeInitialOwnership(
    const std::shared_ptr<RS_World> &world,
    const rsc::RSC_World &world_rsc
) {
    if (!world->user_database) return;
    auto take = [&](RSE_WorldUserRSCType type, const std::string &name) {
        if (!name.empty()) world->user_database->setOwner(type, name, RS_WORLD_LOCAL_ACCOUNT);
    };
    for (const auto &resource : world_rsc.resources)
        take(RSE_WORLD_USER_RSC_RESOURCE, _nameOf(resource));
    for (const auto &essence : world_rsc.essences)
        take(RSE_WORLD_USER_RSC_ESSENCE, _nameOf(essence));
    for (const auto &entity : world_rsc.entities) take(RSE_WORLD_USER_RSC_ENTITY, _nameOf(entity));
    for (const auto &record : world_rsc.records) take(RSE_WORLD_USER_RSC_RECORD, _nameOf(record));
    for (const auto &signal : world_rsc.signals) take(RSE_WORLD_USER_RSC_SIGNAL, _nameOf(signal));
    for (const auto &recorder : world_rsc.recorders)
        take(RSE_WORLD_USER_RSC_RECORDER, _nameOf(recorder));
    for (const auto &controller : world_rsc.controllers)
        take(RSE_WORLD_USER_RSC_CONTROLLER, _nameOf(controller));
}

/*****************************************************************
 * Root
 *****************************************************************/
RS_WorldCharacterizationNames RS_WorldLocalHandle::getOwnedCharacterizationNames() {
    if (!_world->user_database) return {};
    RS_WorldUserOwnership ownership = _world->user_database->findOwnership(RS_WORLD_LOCAL_ACCOUNT);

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

/*****************************************************************
 * Resource
 *****************************************************************/
RS_WorldTask RS_WorldLocalHandle::addResource(const rsc::RSC_ResourceVariant &resource) {
    std::string name = _nameOf(resource);
    std::string error = _getOwnershipError(RSE_WORLD_USER_RSC_RESOURCE, name);
    if (!error.empty()) return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{error});

    RS_WorldTask task = RS_WorldForwardHandle::addResource(resource);
    return _queueTakeOwnership(RSE_WORLD_USER_RSC_RESOURCE, name, task);
}

RS_WorldTask RS_WorldLocalHandle::removeResource(const std::string &name) {
    RS_WorldTask task = RS_WorldForwardHandle::removeResource(name);
    return _queueDropOwnership(RSE_WORLD_USER_RSC_RESOURCE, name, task);
}

/*****************************************************************
 * Essence
 *****************************************************************/
RS_WorldTask RS_WorldLocalHandle::addEssence(const rsc::RSC_EssenceVariant &essence) {
    std::string name = _nameOf(essence);
    std::string error = _getOwnershipError(RSE_WORLD_USER_RSC_ESSENCE, name);
    if (!error.empty()) return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{error});

    RS_WorldTask task = RS_WorldForwardHandle::addEssence(essence);
    return _queueTakeOwnership(RSE_WORLD_USER_RSC_ESSENCE, name, task);
}

RS_WorldTask RS_WorldLocalHandle::removeEssence(const std::string &name) {
    RS_WorldTask task = RS_WorldForwardHandle::removeEssence(name);
    return _queueDropOwnership(RSE_WORLD_USER_RSC_ESSENCE, name, task);
}

/*****************************************************************
 * Entity
 *****************************************************************/
RS_WorldTask RS_WorldLocalHandle::addEntity(const rsc::RSC_EntityVariant &entity) {
    std::string name = _nameOf(entity);
    std::string error = _getOwnershipError(RSE_WORLD_USER_RSC_ENTITY, name);
    if (!error.empty()) return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{error});

    RS_WorldTask task = RS_WorldForwardHandle::addEntity(entity);
    return _queueTakeOwnership(RSE_WORLD_USER_RSC_ENTITY, name, task);
}

RS_WorldTask RS_WorldLocalHandle::removeEntity(const std::string &name) {
    RS_WorldTask task = RS_WorldForwardHandle::removeEntity(name);
    return _queueDropOwnership(RSE_WORLD_USER_RSC_ENTITY, name, task);
}

/*****************************************************************
 * Record
 *****************************************************************/
RS_WorldTask RS_WorldLocalHandle::addRecord(const rsc::RSC_RecordVariant &record) {
    std::string name = _nameOf(record);
    std::string error = _getOwnershipError(RSE_WORLD_USER_RSC_RECORD, name);
    if (!error.empty()) return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{error});

    RS_WorldTask task = RS_WorldForwardHandle::addRecord(record);
    return _queueTakeOwnership(RSE_WORLD_USER_RSC_RECORD, name, task);
}

RS_WorldTask RS_WorldLocalHandle::removeRecord(const std::string &name) {
    RS_WorldTask task = RS_WorldForwardHandle::removeRecord(name);
    return _queueDropOwnership(RSE_WORLD_USER_RSC_RECORD, name, task);
}

/*****************************************************************
 * Signal
 *****************************************************************/
RS_WorldTask RS_WorldLocalHandle::addSignal(const rsc::RSC_SignalVariant &signal) {
    std::string name = _nameOf(signal);
    std::string error = _getOwnershipError(RSE_WORLD_USER_RSC_SIGNAL, name);
    if (!error.empty()) return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{error});

    RS_WorldTask task = RS_WorldForwardHandle::addSignal(signal);
    return _queueTakeOwnership(RSE_WORLD_USER_RSC_SIGNAL, name, task);
}

RS_WorldTask RS_WorldLocalHandle::removeSignal(const std::string &name) {
    RS_WorldTask task = RS_WorldForwardHandle::removeSignal(name);
    return _queueDropOwnership(RSE_WORLD_USER_RSC_SIGNAL, name, task);
}

/*****************************************************************
 * Recorder
 *****************************************************************/
RS_WorldTask RS_WorldLocalHandle::addRecorder(const rsc::RSC_RecorderVariant &recorder) {
    std::string name = _nameOf(recorder);
    std::string error = _getOwnershipError(RSE_WORLD_USER_RSC_RECORDER, name);
    if (!error.empty()) return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{error});

    RS_WorldTask task = RS_WorldForwardHandle::addRecorder(recorder);
    return _queueTakeOwnership(RSE_WORLD_USER_RSC_RECORDER, name, task);
}

RS_WorldTask RS_WorldLocalHandle::removeRecorder(const std::string &name) {
    RS_WorldTask task = RS_WorldForwardHandle::removeRecorder(name);
    return _queueDropOwnership(RSE_WORLD_USER_RSC_RECORDER, name, task);
}

/*****************************************************************
 * Controller
 *****************************************************************/
RS_WorldTask RS_WorldLocalHandle::addController(const rsc::RSC_ControllerVariant &controller) {
    std::string name = _nameOf(controller);
    std::string error = _getOwnershipError(RSE_WORLD_USER_RSC_CONTROLLER, name);
    if (!error.empty()) return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{error});

    RS_WorldTask task = RS_WorldForwardHandle::addController(controller);
    return _queueTakeOwnership(RSE_WORLD_USER_RSC_CONTROLLER, name, task);
}

RS_WorldTask RS_WorldLocalHandle::removeController(const std::string &name) {
    RS_WorldTask task = RS_WorldForwardHandle::removeController(name);
    return _queueDropOwnership(RSE_WORLD_USER_RSC_CONTROLLER, name, task);
}

/*****************************************************************
 * Ownership
 *****************************************************************/
void RS_WorldLocalHandle::_monitorThreadFunc() {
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
        _recordChange(change.type, change.name, data, change.is_added);

        // The caller's task finishes here, so waiting for it reads ownership already recorded.
        change.promise.set_value(std::move(data));
    }
}

void RS_WorldLocalHandle::_stopMonitor() {
    {
        std::lock_guard lock(_pending_mutex);
        _is_monitor_stopped = true;
    }
    _pending_cv.notify_all();
    if (_monitor_thread.joinable()) _monitor_thread.join();
}

std::string
RS_WorldLocalHandle::_getOwnershipError(RSE_WorldUserRSCType type, const std::string &name) {
    if (!_world->user_database || name.empty()) return {};

    std::string owner = _world->user_database->findOwner(type, name);
    if (!owner.empty() && owner != RS_WORLD_LOCAL_ACCOUNT) {
        return format("Name [{}] is held by another account", name);
    }
    return {};
}

RS_WorldTask RS_WorldLocalHandle::_queueTakeOwnership(
    RSE_WorldUserRSCType type,
    const std::string &name,
    const RS_WorldTask &task
) {
    if (!_world->user_database || name.empty()) return task;
    return _queueChange(type, name, task, true);
}

RS_WorldTask RS_WorldLocalHandle::_queueDropOwnership(
    RSE_WorldUserRSCType type,
    const std::string &name,
    const RS_WorldTask &task
) {
    if (!_world->user_database || name.empty()) return task;
    return _queueChange(type, name, task, false);
}

RS_WorldTask RS_WorldLocalHandle::_queueChange(
    RSE_WorldUserRSCType type,
    const std::string &name,
    const RS_WorldTask &task,
    bool is_added
) {
    OwnershipChange change;
    change.type = type;
    change.name = name;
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

void RS_WorldLocalHandle::_recordChange(
    RSE_WorldUserRSCType type,
    const std::string &name,
    const RS_WorldTaskData &data,
    bool is_added
) {
    // A failed task means no ownership change.
    if (data.is<RS_WorldTaskDataFailed>()) return;

    if (is_added) {
        _world->user_database->setOwner(type, name, RS_WORLD_LOCAL_ACCOUNT);
    } else {
        _world->user_database->clearOwner(type, name);
    }
}

}  // namespace rise
