// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include <unordered_set>
#include <utility>
#include <vector>

#include "rise_origin/core/rs_world_session.h"
#include "rise_origin/core/rs_world_session_component.h"
#include "rs_world_session_name.h"

namespace rise {

/*****************************************************************************
 * RS_WorldSessionHandle
 *****************************************************************************/
RS_WorldSessionHandle::RS_WorldSessionHandle(
    std::shared_ptr<RS_WorldHandle> raw,
    RSE_WorldSessionScope scope,
    std::unordered_set<std::string> owned_resources,
    std::unordered_set<std::string> owned_essences,
    std::unordered_set<std::string> owned_entities,
    std::unordered_set<std::string> owned_records,
    std::unordered_set<std::string> owned_signals,
    std::unordered_set<std::string> owned_recorders,
    std::unordered_set<std::string> owned_controllers
)
    : _raw(std::move(raw)), _scope(scope) {
    _grantOwnership(_resource_ownership, owned_resources);
    _grantOwnership(_essence_ownership, owned_essences);
    _grantOwnership(_entity_ownership, owned_entities);
    _grantOwnership(_record_ownership, owned_records);
    _grantOwnership(_signal_ownership, owned_signals);
    _grantOwnership(_recorder_ownership, owned_recorders);
    _grantOwnership(_controller_ownership, owned_controllers);
}

bool RS_WorldSessionHandle::checkControllerOwnership(const std::string &name) {
    std::lock_guard lock(_ownership_mutex);
    return _checkOwnership(_controller_ownership, name);
}

std::string RS_WorldSessionHandle::name() { return _raw->name(); }

std::string RS_WorldSessionHandle::getInfo(const std::string &info_name) {
    return _raw->getInfo(info_name);
}

bool RS_WorldSessionHandle::isPending() { return _raw->isPending(); }

bool RS_WorldSessionHandle::isRunning() { return _raw->isRunning(); }

bool RS_WorldSessionHandle::isPaused() { return _raw->isPaused(); }

bool RS_WorldSessionHandle::isEnd() { return _raw->isEnd(); }

void RS_WorldSessionHandle::pause() { _raw->pause(); }

void RS_WorldSessionHandle::resume() { _raw->resume(); }

void RS_WorldSessionHandle::terminate() { _raw->terminate(); }

RSE_WorldStatus RS_WorldSessionHandle::getStatus() { return _raw->getStatus(); }

bool RS_WorldSessionHandle::waitForRunning() { return _raw->waitForRunning(); }

void RS_WorldSessionHandle::waitForEnd() { _raw->waitForEnd(); }

RSE_WorldStatus RS_WorldSessionHandle::waitForStatusChange(RSE_WorldStatus last_status) {
    return _raw->waitForStatusChange(last_status);
}

RBigIndex RS_WorldSessionHandle::getNewestMessageIndex() { return _raw->getNewestMessageIndex(); }

RBigIndex RS_WorldSessionHandle::getOldestMessageIndex() { return _raw->getOldestMessageIndex(); }

std::vector<RS_WorldMessage> RS_WorldSessionHandle::getMessagesMatching(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) {
    return _raw->getMessagesMatching(max_count, oldest_index, newest_index, level);
}

RS_WorldMessage RS_WorldSessionHandle::waitForMessage(RSE_WorldMessageLevel level) {
    return _raw->waitForMessage(level);
}

RSize RS_WorldSessionHandle::getMessageBufferSize() { return _raw->getMessageBufferSize(); }

void RS_WorldSessionHandle::setMessageBufferSize(RSize max_messages) {
    _raw->setMessageBufferSize(max_messages);
}

void RS_WorldSessionHandle::beginModificationTransaction() { _raw->beginModificationTransaction(); }

void RS_WorldSessionHandle::endModificationTransaction() { _raw->endModificationTransaction(); }

rsc::RSC_World RS_WorldSessionHandle::getWorld() { return _raw->getWorld(); }

RS_WorldCharacterizationNames RS_WorldSessionHandle::getWorldCharacterizationNames() {
    return _raw->getWorldCharacterizationNames();
}

RS_WorldCharacterizationNames RS_WorldSessionHandle::getModifiableCharacterizationNames() {
    if (_scope == RSE_WORLD_SESSION_SCOPE_FULL) {
        return _raw->getModifiableCharacterizationNames();
    }
    return getOwnedCharacterizationNames();
}

RS_WorldCharacterizationNames RS_WorldSessionHandle::getOwnedCharacterizationNames() {
    std::lock_guard lock(_ownership_mutex);
    RS_WorldCharacterizationNames names;
    names.resources = _getOwnershipNames(_resource_ownership);
    names.essences = _getOwnershipNames(_essence_ownership);
    names.entities = _getOwnershipNames(_entity_ownership);
    names.records = _getOwnershipNames(_record_ownership);
    names.signals = _getOwnershipNames(_signal_ownership);
    names.recorders = _getOwnershipNames(_recorder_ownership);
    names.controllers = _getOwnershipNames(_controller_ownership);
    return names;
}

RS_WorldTask RS_WorldSessionHandle::setSimulation(const rsc::RSC_Simulation &simulation) {
    return _raw->setSimulation(simulation);
}

RS_WorldTask RS_WorldSessionHandle::addResource(const rsc::RSC_ResourceVariant &resource) {
    RS_WorldTask task = _raw->addResource(resource);
    _addOwnership(_resource_ownership, _nameOf(resource), task);
    return task;
}

RS_WorldTask RS_WorldSessionHandle::removeResource(const std::string &name) {
    _checkScope(name, _resource_ownership);
    RS_WorldTask task = _raw->removeResource(name);
    _removeOwnership(_resource_ownership, name, task);
    return task;
}

rsc::RSC_ResourceVariant RS_WorldSessionHandle::findResource(const std::string &name) {
    return _raw->findResource(name);
}

RIndex RS_WorldSessionHandle::findResourceGID(const std::string &name) {
    return _raw->findResourceGID(name);
}

std::string RS_WorldSessionHandle::findResourceName(RIndex gid) {
    return _raw->findResourceName(gid);
}

RS_WorldTask RS_WorldSessionHandle::addEssence(const rsc::RSC_EssenceVariant &essence) {
    RS_WorldTask task = _raw->addEssence(essence);
    _addOwnership(_essence_ownership, _nameOf(essence), task);
    return task;
}

RS_WorldTask RS_WorldSessionHandle::updateEssence(
    const std::string &name,
    const rsc::RSC_EssenceVariant &essence
) {
    _checkScope(name, _essence_ownership);
    return _raw->updateEssence(name, essence);
}

RS_WorldTask RS_WorldSessionHandle::removeEssence(const std::string &name) {
    _checkScope(name, _essence_ownership);
    RS_WorldTask task = _raw->removeEssence(name);
    _removeOwnership(_essence_ownership, name, task);
    return task;
}

rsc::RSC_EssenceVariant RS_WorldSessionHandle::findEssence(const std::string &name) {
    return _raw->findEssence(name);
}

RIndex RS_WorldSessionHandle::findEssenceGID(const std::string &name) {
    return _raw->findEssenceGID(name);
}

std::string RS_WorldSessionHandle::findEssenceName(RIndex gid) {
    return _raw->findEssenceName(gid);
}

RS_WorldTask RS_WorldSessionHandle::addEntity(const rsc::RSC_EntityVariant &entity) {
    RS_WorldTask task = _raw->addEntity(entity);
    _addOwnership(_entity_ownership, _nameOf(entity), task);
    return task;
}

RS_WorldTask RS_WorldSessionHandle::removeEntity(const std::string &name) {
    _checkScope(name, _entity_ownership);
    RS_WorldTask task = _raw->removeEntity(name);
    _removeOwnership(_entity_ownership, name, task);
    return task;
}

RS_WorldTask RS_WorldSessionHandle::freezeEntity(const std::string &name) {
    _checkScope(name, _entity_ownership);
    return _raw->freezeEntity(name);
}

RS_WorldTask RS_WorldSessionHandle::unfreezeEntity(const std::string &name) {
    _checkScope(name, _entity_ownership);
    return _raw->unfreezeEntity(name);
}

bool RS_WorldSessionHandle::isEntityFrozen(const std::string &name) {
    return _raw->isEntityFrozen(name);
}

rsc::RSC_EntityVariant RS_WorldSessionHandle::findEntity(const std::string &name) {
    return _raw->findEntity(name);
}

RIndex RS_WorldSessionHandle::findEntityGID(const std::string &name) {
    return _raw->findEntityGID(name);
}

std::string RS_WorldSessionHandle::findEntityName(RIndex gid) { return _raw->findEntityName(gid); }

RS_WorldTask RS_WorldSessionHandle::addRecord(const rsc::RSC_RecordVariant &record) {
    RS_WorldTask task = _raw->addRecord(record);
    _addOwnership(_record_ownership, _nameOf(record), task);
    return task;
}

RS_WorldTask RS_WorldSessionHandle::removeRecord(const std::string &name) {
    _checkScope(name, _record_ownership);
    RS_WorldTask task = _raw->removeRecord(name);
    _removeOwnership(_record_ownership, name, task);
    return task;
}

rsc::RSC_RecordVariant RS_WorldSessionHandle::findRecord(const std::string &name) {
    return _raw->findRecord(name);
}

RIndex RS_WorldSessionHandle::findRecordGID(const std::string &name) {
    return _raw->findRecordGID(name);
}

std::string RS_WorldSessionHandle::findRecordName(RIndex gid) { return _raw->findRecordName(gid); }

RS_WorldTask RS_WorldSessionHandle::addSignal(const rsc::RSC_SignalVariant &signal) {
    RS_WorldTask task = _raw->addSignal(signal);
    _addOwnership(_signal_ownership, _nameOf(signal), task);
    return task;
}

RS_WorldTask RS_WorldSessionHandle::removeSignal(const std::string &name) {
    _checkScope(name, _signal_ownership);
    RS_WorldTask task = _raw->removeSignal(name);
    _removeOwnership(_signal_ownership, name, task);
    return task;
}

rsc::RSC_SignalVariant RS_WorldSessionHandle::findSignal(const std::string &name) {
    return _raw->findSignal(name);
}

RIndex RS_WorldSessionHandle::findSignalGID(const std::string &name) {
    return _raw->findSignalGID(name);
}

std::string RS_WorldSessionHandle::findSignalName(RIndex gid) { return _raw->findSignalName(gid); }

RS_WorldTask RS_WorldSessionHandle::addRecorder(const rsc::RSC_RecorderVariant &recorder) {
    RS_WorldTask task = _raw->addRecorder(recorder);
    _addOwnership(_recorder_ownership, _nameOf(recorder), task);
    return task;
}

RS_WorldTask RS_WorldSessionHandle::removeRecorder(const std::string &name) {
    _checkScope(name, _recorder_ownership);
    RS_WorldTask task = _raw->removeRecorder(name);
    _removeOwnership(_recorder_ownership, name, task);
    return task;
}

rsc::RSC_RecorderVariant RS_WorldSessionHandle::findRecorder(const std::string &name) {
    return _raw->findRecorder(name);
}

RIndex RS_WorldSessionHandle::findRecorderGID(const std::string &name) {
    return _raw->findRecorderGID(name);
}

std::string RS_WorldSessionHandle::findRecorderName(RIndex gid) {
    return _raw->findRecorderName(gid);
}

RS_WorldTask RS_WorldSessionHandle::addController(const rsc::RSC_ControllerVariant &controller) {
    RS_WorldTask task = _raw->addController(controller);
    _addOwnership(_controller_ownership, _nameOf(controller), task);
    return task;
}

RS_WorldTask RS_WorldSessionHandle::removeController(const std::string &name) {
    _checkScope(name, _controller_ownership);
    RS_WorldTask task = _raw->removeController(name);
    _removeOwnership(_controller_ownership, name, task);
    return task;
}

rsc::RSC_ControllerVariant RS_WorldSessionHandle::findController(const std::string &name) {
    return _raw->findController(name);
}

RIndex RS_WorldSessionHandle::findControllerGID(const std::string &name) {
    return _raw->findControllerGID(name);
}

std::string RS_WorldSessionHandle::findControllerName(RIndex gid) {
    return _raw->findControllerName(gid);
}

void RS_WorldSessionHandle::_checkScope(
    const std::string &name,
    std::unordered_map<std::string, OwnershipState> &ownership
) {
    if (_scope == RSE_WORLD_SESSION_SCOPE_FULL) return;
    std::lock_guard lock(_ownership_mutex);
    if (!_checkOwnership(ownership, name)) {
        RS_THROW(RS_InvalidAccessException(
            "'{}' was not created by this component, so it cannot be modified or deleted", name
        ));
    }
}

void RS_WorldSessionHandle::_addOwnership(
    std::unordered_map<std::string, OwnershipState> &ownership,
    const std::string &name,
    const RS_WorldTask &task
) {
    std::lock_guard lock(_ownership_mutex);
    OwnershipState &state = ownership[name];
    state.add_task = task;
    state.remove_task = RS_WorldTask();
}

void RS_WorldSessionHandle::_removeOwnership(
    std::unordered_map<std::string, OwnershipState> &ownership,
    const std::string &name,
    const RS_WorldTask &task
) {
    // The name is kept with the command taking it away, so a removal that does not go through
    // leaves the object where it is and still in this handle's hands.
    std::lock_guard lock(_ownership_mutex);
    auto found = ownership.find(name);
    if (found == ownership.end()) return;
    found->second.remove_task = task;
}

void RS_WorldSessionHandle::_grantOwnership(
    std::unordered_map<std::string, OwnershipState> &ownership,
    const std::unordered_set<std::string> &names
) {
    for (const std::string &name : names) ownership[name] = OwnershipState();
}

bool RS_WorldSessionHandle::_checkOwnership(
    std::unordered_map<std::string, OwnershipState> &ownership,
    const std::string &name
) {
    auto found = ownership.find(name);
    if (found == ownership.end()) return false;

    // A name is held from the moment its making went through until its removal does, so one still
    // being made is not held yet and one still being removed is held until it is gone.
    const OwnershipState &state = found->second;
    if (state.add_task.isValid() && state.add_task.state() != RSE_WORLD_TASK_SUCCESS) return false;
    if (state.remove_task.isValid() && state.remove_task.state() == RSE_WORLD_TASK_SUCCESS) {
        // Nothing more will be said about a name that is gone, so it is dropped rather than kept
        // for the life of the handle.
        ownership.erase(found);
        return false;
    }
    return true;
}

std::vector<std::string> RS_WorldSessionHandle::_getOwnershipNames(
    std::unordered_map<std::string, OwnershipState> &ownership
) {
    std::vector<std::string> names;
    for (auto it = ownership.begin(); it != ownership.end();) {
        const std::string name = it->first;
        ++it;
        if (_checkOwnership(ownership, name)) names.push_back(name);
    }
    return names;
}

/*****************************************************************************
 * RS_WorldSessionAccess
 *****************************************************************************/
std::vector<std::reference_wrapper<RS_WorldController>> RS_WorldSessionAccess::controllers() {
    bool is_full = _handle->_scope == RSE_WORLD_SESSION_SCOPE_FULL;
    std::vector<std::reference_wrapper<RS_WorldController>> mine;
    for (auto &controller : _controllers.get()) {
        if (is_full || _handle->checkControllerOwnership(controller.name)) {
            mine.emplace_back(controller);
        }
    }
    return mine;
}

RS_WorldController &RS_WorldSessionAccess::controller(const std::string &name) {
    bool is_full = _handle->_scope == RSE_WORLD_SESSION_SCOPE_FULL;
    if (!is_full && !_handle->checkControllerOwnership(name)) {
        RS_THROW(
            RS_InvalidAccessException("controller '{}' is outside this component's scope", name)
        );
    }
    for (auto &controller : _controllers.get()) {
        if (controller.name == name) return controller;
    }
    RS_THROW(RS_InvalidAccessException(
        "controller '{}' is in this component's scope but absent from the current step", name
    ));
}

/*****************************************************************************
 * RS_WorldSession
 *****************************************************************************/
RS_WorldSession::RS_WorldSession(
    std::shared_ptr<RS_WorldHandle> handle,
    std::shared_ptr<RS_WorldCallback> callback
)
    : _raw(std::move(handle)), _callback(std::move(callback)) {
    _removeEphemeral();
    _core_component = _makeCoreComponent();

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
}

bool RS_WorldSession::hasComponent(const std::string &name) const {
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
    if (hasComponent(name)) {
        RS_THROW(RS_DuplicateException("Session component '{}' is already attached", name));
    }
    component->onAttach(_makeAccess(scope, name));
    _components.emplace(name, std::move(component));
}

void RS_WorldSession::removeComponent(const std::string &name) {
    auto found = _components.find(name);
    if (found == _components.end()) {
        RS_THROW(RS_NotFoundException("Session component '{}' not found", name));
    }
    found->second->onDetach();
    _components.erase(found);
}

std::shared_ptr<RS_WorldSessionComponentGeneric> RS_WorldSession::getCoreComponent() {
    return _core_component;
}

RS_WorldSessionAccess RS_WorldSession::getAccess() { return _makeAccess(); }

std::shared_ptr<RS_WorldSessionHandle> RS_WorldSession::getHandle() {
    return std::make_shared<RS_WorldSessionHandle>(_raw);
}

void RS_WorldSession::run(bool is_blocking) {
    if (is_blocking) {
        _raw->waitForEnd();
        _detachComponents();
    }
}

void RS_WorldSession::_removeEphemeral() {
    // Whatever an earlier session left standing under an ephemeral name is swept before any
    // component attaches, so each one starts on a clean world rather than on its own remains.
    RS_WorldCharacterizationNames owned = _raw->getOwnedCharacterizationNames();

    _raw->beginModificationTransaction();
    for (const std::string &one : owned.recorders) {
        if (isWorldSessionEphemeralName(one)) _raw->removeRecorder(one);
    }
    for (const std::string &one : owned.records) {
        if (isWorldSessionEphemeralName(one)) _raw->removeRecord(one);
    }
    for (const std::string &one : owned.signals) {
        if (isWorldSessionEphemeralName(one)) _raw->removeSignal(one);
    }
    for (const std::string &one : owned.entities) {
        if (isWorldSessionEphemeralName(one)) _raw->removeEntity(one);
    }
    for (const std::string &one : owned.controllers) {
        if (isWorldSessionEphemeralName(one)) _raw->removeController(one);
    }
    for (const std::string &one : owned.essences) {
        if (isWorldSessionEphemeralName(one)) _raw->removeEssence(one);
    }
    for (const std::string &one : owned.resources) {
        if (isWorldSessionEphemeralName(one)) _raw->removeResource(one);
    }
    _raw->endModificationTransaction();
}

RS_WorldSessionAccess
RS_WorldSession::_makeAccess(RSE_WorldSessionScope scope, const std::string &name) {
    // A component owns what this session owns that also stands under the component's own name.
    // Ownership answers whose it is, and the name answers which component's it is, so neither half
    // alone can hand one component another's objects.
    RS_WorldCharacterizationNames owned = _raw->getOwnedCharacterizationNames();
    std::unordered_set<std::string> resources;
    std::unordered_set<std::string> essences;
    std::unordered_set<std::string> entities;
    std::unordered_set<std::string> records;
    std::unordered_set<std::string> signals;
    std::unordered_set<std::string> recorders;
    std::unordered_set<std::string> controllers;
    for (const std::string &one : owned.resources)
        if (isWorldSessionNameOf(one, name)) resources.insert(one);
    for (const std::string &one : owned.essences)
        if (isWorldSessionNameOf(one, name)) essences.insert(one);
    for (const std::string &one : owned.entities)
        if (isWorldSessionNameOf(one, name)) entities.insert(one);
    for (const std::string &one : owned.records)
        if (isWorldSessionNameOf(one, name)) records.insert(one);
    for (const std::string &one : owned.signals)
        if (isWorldSessionNameOf(one, name)) signals.insert(one);
    for (const std::string &one : owned.recorders)
        if (isWorldSessionNameOf(one, name)) recorders.insert(one);
    for (const std::string &one : owned.controllers)
        if (isWorldSessionNameOf(one, name)) controllers.insert(one);

    return RS_WorldSessionAccess(
        std::make_shared<RS_WorldSessionHandle>(
            _raw,
            scope,
            std::move(resources),
            std::move(essences),
            std::move(entities),
            std::move(records),
            std::move(signals),
            std::move(recorders),
            std::move(controllers)
        ),
        _controllers,
        _broker
    );
}

std::shared_ptr<RS_WorldSessionComponentGeneric> RS_WorldSession::_makeCoreComponent() {
    // The core stands for the session itself, so it owns everything the session owns rather than
    // one component's share, which is what lets it clear what a component left behind.
    RS_WorldCharacterizationNames owned = _raw->getOwnedCharacterizationNames();
    auto handle = std::make_shared<RS_WorldSessionHandle>(
        _raw,
        RSE_WORLD_SESSION_SCOPE_OWNED,
        std::unordered_set<std::string>(owned.resources.begin(), owned.resources.end()),
        std::unordered_set<std::string>(owned.essences.begin(), owned.essences.end()),
        std::unordered_set<std::string>(owned.entities.begin(), owned.entities.end()),
        std::unordered_set<std::string>(owned.records.begin(), owned.records.end()),
        std::unordered_set<std::string>(owned.signals.begin(), owned.signals.end()),
        std::unordered_set<std::string>(owned.recorders.begin(), owned.recorders.end()),
        std::unordered_set<std::string>(owned.controllers.begin(), owned.controllers.end())
    );
    auto core = std::make_shared<RS_WorldSessionComponentGeneric>(RS_WORLD_SESSION_CORE_NAME);
    core->onAttach(RS_WorldSessionAccess(std::move(handle), _controllers, _broker));
    return core;
}

void RS_WorldSession::_detachComponents() {
    // Idempotent so run() and the destructor can both call it without detaching twice.
    if (_is_detached) return;
    _is_detached = true;
    _core_component->onDetach();
    for (auto &entry : _components) entry.second->onDetach();
}

void RS_WorldSession::_onCallback(RBigFloat time, std::vector<RS_WorldController> controllers) {
    _controllers = std::move(controllers);

    _core_component->onCallback(time, _pool);
    for (auto &entry : _components) entry.second->onCallback(time, _pool);
    _pool.wait();
}

}  // namespace rise
