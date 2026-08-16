// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include <memory>
#include <utility>

#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_exception.h"
#include "rs_world_local_handle.h"
#include "rs_world_raw_handle.h"

namespace rise {

RS_WorldLocalHandle::RS_WorldLocalHandle(const std::shared_ptr<RS_World> &world)
    : RS_WorldLocalHandle(world, _getOwnership(world)) {}

RS_WorldLocalHandle::RS_WorldLocalHandle(
    const std::shared_ptr<RS_World> &world,
    const RS_WorldUserOwnership &ownership
)
    : RS_WorldSessionHandle(
          std::make_shared<RS_WorldRawHandle>(world),
          RSE_WORLD_SESSION_SCOPE_FULL,
          ownership.resources,
          ownership.essences,
          ownership.entities,
          ownership.records,
          ownership.signals,
          ownership.recorders,
          ownership.controllers
      ),
      _world(world) {}

RS_WorldTask RS_WorldLocalHandle::addResource(const rsc::RSC_ResourceVariant &resource) {
    _takeOwnership(RSE_WORLD_USER_OBJECT_TYPE_RESOURCE, _nameOf(resource));
    return RS_WorldSessionHandle::addResource(resource);
}

RS_WorldTask RS_WorldLocalHandle::removeResource(const std::string &name) {
    _dropOwnership(RSE_WORLD_USER_OBJECT_TYPE_RESOURCE, name);
    return RS_WorldSessionHandle::removeResource(name);
}

RS_WorldTask RS_WorldLocalHandle::addEssence(const rsc::RSC_EssenceVariant &essence) {
    _takeOwnership(RSE_WORLD_USER_OBJECT_TYPE_ESSENCE, _nameOf(essence));
    return RS_WorldSessionHandle::addEssence(essence);
}

RS_WorldTask RS_WorldLocalHandle::removeEssence(const std::string &name) {
    _dropOwnership(RSE_WORLD_USER_OBJECT_TYPE_ESSENCE, name);
    return RS_WorldSessionHandle::removeEssence(name);
}

RS_WorldTask RS_WorldLocalHandle::addEntity(const rsc::RSC_EntityVariant &entity) {
    _takeOwnership(RSE_WORLD_USER_OBJECT_TYPE_ENTITY, _nameOf(entity));
    return RS_WorldSessionHandle::addEntity(entity);
}

RS_WorldTask RS_WorldLocalHandle::removeEntity(const std::string &name) {
    _dropOwnership(RSE_WORLD_USER_OBJECT_TYPE_ENTITY, name);
    return RS_WorldSessionHandle::removeEntity(name);
}

RS_WorldTask RS_WorldLocalHandle::addRecord(const rsc::RSC_RecordVariant &record) {
    _takeOwnership(RSE_WORLD_USER_OBJECT_TYPE_RECORD, _nameOf(record));
    return RS_WorldSessionHandle::addRecord(record);
}

RS_WorldTask RS_WorldLocalHandle::removeRecord(const std::string &name) {
    _dropOwnership(RSE_WORLD_USER_OBJECT_TYPE_RECORD, name);
    return RS_WorldSessionHandle::removeRecord(name);
}

RS_WorldTask RS_WorldLocalHandle::addSignal(const rsc::RSC_SignalVariant &signal) {
    _takeOwnership(RSE_WORLD_USER_OBJECT_TYPE_SIGNAL, _nameOf(signal));
    return RS_WorldSessionHandle::addSignal(signal);
}

RS_WorldTask RS_WorldLocalHandle::removeSignal(const std::string &name) {
    _dropOwnership(RSE_WORLD_USER_OBJECT_TYPE_SIGNAL, name);
    return RS_WorldSessionHandle::removeSignal(name);
}

RS_WorldTask RS_WorldLocalHandle::addRecorder(const rsc::RSC_RecorderVariant &recorder) {
    _takeOwnership(RSE_WORLD_USER_OBJECT_TYPE_RECORDER, _nameOf(recorder));
    return RS_WorldSessionHandle::addRecorder(recorder);
}

RS_WorldTask RS_WorldLocalHandle::removeRecorder(const std::string &name) {
    _dropOwnership(RSE_WORLD_USER_OBJECT_TYPE_RECORDER, name);
    return RS_WorldSessionHandle::removeRecorder(name);
}

RS_WorldTask RS_WorldLocalHandle::addController(const rsc::RSC_ControllerVariant &controller) {
    _takeOwnership(RSE_WORLD_USER_OBJECT_TYPE_CONTROLLER, _nameOf(controller));
    return RS_WorldSessionHandle::addController(controller);
}

RS_WorldTask RS_WorldLocalHandle::removeController(const std::string &name) {
    _dropOwnership(RSE_WORLD_USER_OBJECT_TYPE_CONTROLLER, name);
    return RS_WorldSessionHandle::removeController(name);
}

void RS_WorldLocalHandle::_takeOwnership(RSE_WorldUserObjectType type, const std::string &name) {
    if (!_world->user_database) return;
    std::string owner = _world->user_database->findOwner(type, name);
    if (!owner.empty() && owner != RS_WORLD_LOCAL_ACCOUNT) {
        RS_THROW(RS_InvalidAccessException("Name [{}] is held by another account", name));
    }
    _world->user_database->setOwner(type, name, RS_WORLD_LOCAL_ACCOUNT);
}

void RS_WorldLocalHandle::_dropOwnership(RSE_WorldUserObjectType type, const std::string &name) {
    if (!_world->user_database) return;
    _world->user_database->clearOwner(type, name);
}

RS_WorldUserOwnership RS_WorldLocalHandle::_getOwnership(const std::shared_ptr<RS_World> &world) {
    if (!world->user_database) return {};
    return world->user_database->findOwnership(RS_WORLD_LOCAL_ACCOUNT);
}

}  // namespace rise
