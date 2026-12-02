// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_session_handle.h"

#include <algorithm>
#include <utility>

#include "rise_origin/core/rs_world_session.h"
#include "rise_origin/utils/string/rs_format.h"

namespace rise {

RS_WorldSessionHandle::RS_WorldSessionHandle(
    RS_WorldSession *session,
    std::shared_ptr<RS_WorldHandle> raw,
    std::string component_name,
    RSE_WorldSessionScope scope
)
    : RS_WorldForwardHandle(std::move(raw)),
      _session(session),
      _component_name(std::move(component_name)),
      _scope(scope) {}

/*****************************************************************
 * Whole world
 *****************************************************************/
RS_WorldTask<RS_WorldCharacterizationNames>
RS_WorldSessionHandle::getModifiableCharacterizationNames() {
    if (_scope == RSE_WORLD_SESSION_SCOPE_FULL) {
        return RS_WorldForwardHandle::getModifiableCharacterizationNames();
    }
    return getOwnedCharacterizationNames();
}

RS_WorldTask<RS_WorldCharacterizationNames> RS_WorldSessionHandle::getOwnedCharacterizationNames() {
    return RS_WorldTask<RS_WorldCharacterizationNames>::makeFinished(
        RS_WorldTaskDataSuccess{RS_Any(_session->_findOwnership(_component_name))}
    );
}

RS_WorldTask<void> RS_WorldSessionHandle::removeWithDependents(
    const RS_WorldCharacterizationName &name
) {
    // Every name the removal reaches has to be in scope of the component.
    std::vector<RS_WorldCharacterizationName> names = {name};
    for (RSize i = 0; i < names.size(); i++) {
        RS_WorldTaskData found = RS_WorldForwardHandle::findDirectDependents(names[i]).getData();
        if (found.is<RS_WorldTaskDataFailed>()) {
            return RS_WorldTask<void>::makeFinished(std::move(found));
        }
        const auto &dependents = found.as<RS_WorldTaskDataSuccess>()
                                     .value.as<std::vector<RS_WorldCharacterizationName>>();
        for (const auto &dependent : dependents) {
            if (std::find(names.begin(), names.end(), dependent) == names.end()) {
                names.push_back(dependent);
            }
        }
    }
    for (const auto &one : names) {
        RS_WorldTaskDataFailed refusal = _getScopeRefusal(one.type, one.name);
        if (!refusal.error.empty()) return RS_WorldTask<void>::makeFinished(std::move(refusal));
    }

    RS_WorldTask<void> task = RS_WorldForwardHandle::removeWithDependents(name);
    for (RSize i = names.size(); i-- > 1;) {
        _session->_queueDropOwnership(names[i].type, names[i].name, task);
    }
    return _session->_queueDropOwnership(name.type, name.name, task);
}

/*****************************************************************
 * Resource
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldSessionHandle::addResource(const rsc::RSC_ResourceVariant &resource) {
    std::string name = _nameOf(resource);
    RS_WorldTask<RGid> task = RS_WorldForwardHandle::addResource(resource);
    return _session->_queueTakeOwnership(RSE_WORLD_RSC_RESOURCE, name, _component_name, task);
}

RS_WorldTask<void> RS_WorldSessionHandle::removeResource(const std::string &name) {
    RS_WorldTaskDataFailed refusal = _getScopeRefusal(RSE_WORLD_RSC_RESOURCE, name);
    if (!refusal.error.empty()) return RS_WorldTask<void>::makeFinished(std::move(refusal));

    RS_WorldTask<void> task = RS_WorldForwardHandle::removeResource(name);
    return _session->_queueDropOwnership(RSE_WORLD_RSC_RESOURCE, name, task);
}

/*****************************************************************
 * Essence
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldSessionHandle::addEssence(const rsc::RSC_EssenceVariant &essence) {
    std::string name = _nameOf(essence);
    RS_WorldTask<RGid> task = RS_WorldForwardHandle::addEssence(essence);
    return _session->_queueTakeOwnership(RSE_WORLD_RSC_ESSENCE, name, _component_name, task);
}

RS_WorldTask<RGid> RS_WorldSessionHandle::updateEssence(
    const std::string &name,
    const rsc::RSC_EssenceVariant &essence
) {
    RS_WorldTaskDataFailed refusal = _getScopeRefusal(RSE_WORLD_RSC_ESSENCE, name);
    if (!refusal.error.empty()) return RS_WorldTask<RGid>::makeFinished(std::move(refusal));

    return RS_WorldForwardHandle::updateEssence(name, essence);
}

RS_WorldTask<void> RS_WorldSessionHandle::removeEssence(const std::string &name) {
    RS_WorldTaskDataFailed refusal = _getScopeRefusal(RSE_WORLD_RSC_ESSENCE, name);
    if (!refusal.error.empty()) return RS_WorldTask<void>::makeFinished(std::move(refusal));

    RS_WorldTask<void> task = RS_WorldForwardHandle::removeEssence(name);
    return _session->_queueDropOwnership(RSE_WORLD_RSC_ESSENCE, name, task);
}

/*****************************************************************
 * Entity
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldSessionHandle::addEntity(const rsc::RSC_EntityVariant &entity) {
    std::string name = _nameOf(entity);
    RS_WorldTask<RGid> task = RS_WorldForwardHandle::addEntity(entity);
    return _session->_queueTakeOwnership(RSE_WORLD_RSC_ENTITY, name, _component_name, task);
}

RS_WorldTask<void> RS_WorldSessionHandle::removeEntity(const std::string &name) {
    RS_WorldTaskDataFailed refusal = _getScopeRefusal(RSE_WORLD_RSC_ENTITY, name);
    if (!refusal.error.empty()) return RS_WorldTask<void>::makeFinished(std::move(refusal));

    RS_WorldTask<void> task = RS_WorldForwardHandle::removeEntity(name);
    return _session->_queueDropOwnership(RSE_WORLD_RSC_ENTITY, name, task);
}

RS_WorldTask<void> RS_WorldSessionHandle::freezeEntity(const std::string &name) {
    RS_WorldTaskDataFailed refusal = _getScopeRefusal(RSE_WORLD_RSC_ENTITY, name);
    if (!refusal.error.empty()) return RS_WorldTask<void>::makeFinished(std::move(refusal));

    return RS_WorldForwardHandle::freezeEntity(name);
}

RS_WorldTask<void> RS_WorldSessionHandle::unfreezeEntity(const std::string &name) {
    RS_WorldTaskDataFailed refusal = _getScopeRefusal(RSE_WORLD_RSC_ENTITY, name);
    if (!refusal.error.empty()) return RS_WorldTask<void>::makeFinished(std::move(refusal));

    return RS_WorldForwardHandle::unfreezeEntity(name);
}

/*****************************************************************
 * Record
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldSessionHandle::addRecord(const rsc::RSC_RecordVariant &record) {
    std::string name = _nameOf(record);
    RS_WorldTask<RGid> task = RS_WorldForwardHandle::addRecord(record);
    return _session->_queueTakeOwnership(RSE_WORLD_RSC_RECORD, name, _component_name, task);
}

RS_WorldTask<void> RS_WorldSessionHandle::removeRecord(const std::string &name) {
    RS_WorldTaskDataFailed refusal = _getScopeRefusal(RSE_WORLD_RSC_RECORD, name);
    if (!refusal.error.empty()) return RS_WorldTask<void>::makeFinished(std::move(refusal));

    RS_WorldTask<void> task = RS_WorldForwardHandle::removeRecord(name);
    return _session->_queueDropOwnership(RSE_WORLD_RSC_RECORD, name, task);
}

/*****************************************************************
 * Signal
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldSessionHandle::addSignal(const rsc::RSC_SignalVariant &signal) {
    std::string name = _nameOf(signal);
    RS_WorldTask<RGid> task = RS_WorldForwardHandle::addSignal(signal);
    return _session->_queueTakeOwnership(RSE_WORLD_RSC_SIGNAL, name, _component_name, task);
}

RS_WorldTask<void> RS_WorldSessionHandle::removeSignal(const std::string &name) {
    RS_WorldTaskDataFailed refusal = _getScopeRefusal(RSE_WORLD_RSC_SIGNAL, name);
    if (!refusal.error.empty()) return RS_WorldTask<void>::makeFinished(std::move(refusal));

    RS_WorldTask<void> task = RS_WorldForwardHandle::removeSignal(name);
    return _session->_queueDropOwnership(RSE_WORLD_RSC_SIGNAL, name, task);
}

/*****************************************************************
 * Recorder
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldSessionHandle::addRecorder(const rsc::RSC_RecorderVariant &recorder) {
    std::string name = _nameOf(recorder);
    RS_WorldTask<RGid> task = RS_WorldForwardHandle::addRecorder(recorder);
    return _session->_queueTakeOwnership(RSE_WORLD_RSC_RECORDER, name, _component_name, task);
}

RS_WorldTask<void> RS_WorldSessionHandle::removeRecorder(const std::string &name) {
    RS_WorldTaskDataFailed refusal = _getScopeRefusal(RSE_WORLD_RSC_RECORDER, name);
    if (!refusal.error.empty()) return RS_WorldTask<void>::makeFinished(std::move(refusal));

    RS_WorldTask<void> task = RS_WorldForwardHandle::removeRecorder(name);
    return _session->_queueDropOwnership(RSE_WORLD_RSC_RECORDER, name, task);
}

/*****************************************************************
 * Controller
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldSessionHandle::addController(
    const rsc::RSC_ControllerVariant &controller
) {
    std::string name = _nameOf(controller);
    RS_WorldTask<RGid> task = RS_WorldForwardHandle::addController(controller);
    return _session->_queueTakeOwnership(RSE_WORLD_RSC_CONTROLLER, name, _component_name, task);
}

RS_WorldTask<void> RS_WorldSessionHandle::removeController(const std::string &name) {
    RS_WorldTaskDataFailed refusal = _getScopeRefusal(RSE_WORLD_RSC_CONTROLLER, name);
    if (!refusal.error.empty()) return RS_WorldTask<void>::makeFinished(std::move(refusal));

    RS_WorldTask<void> task = RS_WorldForwardHandle::removeController(name);
    return _session->_queueDropOwnership(RSE_WORLD_RSC_CONTROLLER, name, task);
}

/*****************************************************************
 * Scope
 *****************************************************************/
RS_WorldTaskDataFailed
RS_WorldSessionHandle::_getScopeRefusal(RSE_WorldRSCType type, const std::string &name) {
    if (_scope == RSE_WORLD_SESSION_SCOPE_FULL) return {};
    if (_session->_findOwner(type, name) == _component_name) return {};
    return {
        RSE_WORLD_TASK_FAIL_NOT_HELD,
        format("'{}' was not created by this component, so it cannot be modified or deleted", name)
    };
}

}  // namespace rise
