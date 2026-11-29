// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_local_handle.h"

#include <utility>

#include "rise_origin/core/local/rs_world_local_server.h"
#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_exception.h"

using namespace rise::rsc;

namespace rise {

RS_WorldLocalHandle::RS_WorldLocalHandle(std::weak_ptr<RS_WorldLocalServer> server)
    : _server(std::move(server)) {}

std::string RS_WorldLocalHandle::name() { return _lockServer()->getWorldName(); }

std::string RS_WorldLocalHandle::getInfo(const std::string &info_name) {
    return _lockServer()->getWorldInfo(info_name);
}

bool RS_WorldLocalHandle::isLocal() { return true; }

bool RS_WorldLocalHandle::isPending() {
    RSE_WorldStatus status = _lockServer()->getWorldStatus();
    return status == RSE_WORLD_PENDING;
}

bool RS_WorldLocalHandle::isRunning() {
    return _lockServer()->getWorldStatus() == RSE_WORLD_RUNNING;
}

bool RS_WorldLocalHandle::isPaused() { return _lockServer()->getWorldStatus() == RSE_WORLD_PAUSED; }

bool RS_WorldLocalHandle::isEnd() { return isWorldEnd(_lockServer()->getWorldStatus()); }

void RS_WorldLocalHandle::pause() {
    _lockServer()->controlWorld(RSE_WORLD_SUPERVISOR_CONTROL_PAUSE);
}

void RS_WorldLocalHandle::resume() {
    _lockServer()->controlWorld(RSE_WORLD_SUPERVISOR_CONTROL_RESUME);
}

void RS_WorldLocalHandle::terminate() {
    _lockServer()->controlWorld(RSE_WORLD_SUPERVISOR_CONTROL_TERMINATE);
}

RSE_WorldStatus RS_WorldLocalHandle::getStatus() { return _lockServer()->getWorldStatus(); }

bool RS_WorldLocalHandle::waitForRunning() {
    std::shared_ptr<RS_WorldLocalServer> server = _lockServer();
    RSE_WorldStatus status = server->getWorldStatus();
    while (status != RSE_WORLD_RUNNING && !isWorldEnd(status)) {
        status = server->waitForWorldStatusChange(status);
    }
    return status == RSE_WORLD_RUNNING;
}

void RS_WorldLocalHandle::waitForEnd() {
    std::shared_ptr<RS_WorldLocalServer> server = _lockServer();
    RSE_WorldStatus status = server->getWorldStatus();
    while (!isWorldEnd(status)) status = server->waitForWorldStatusChange(status);
}

RSE_WorldStatus RS_WorldLocalHandle::waitForStatusChange(RSE_WorldStatus last_status) {
    return _lockServer()->waitForWorldStatusChange(last_status);
}

RBigIndex RS_WorldLocalHandle::getNewestMessageIndex() {
    return _lockServer()->getNewestMessageIndex();
}

RBigIndex RS_WorldLocalHandle::getOldestMessageIndex() {
    return _lockServer()->getOldestMessageIndex();
}

std::vector<RS_WorldMessage> RS_WorldLocalHandle::getMessagesMatching(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) {
    return _lockServer()->getMessagesMatching(max_count, oldest_index, newest_index, level);
}

RS_WorldMessage RS_WorldLocalHandle::waitForMessage(RSE_WorldMessageLevel level) {
    return _lockServer()->waitForMessage(level);
}

RSize RS_WorldLocalHandle::getMessageBufferSize() { return _lockServer()->getMessageBufferSize(); }

void RS_WorldLocalHandle::setMessageBufferSize(RSize max_messages) {
    _lockServer()->setMessageBufferSize(max_messages);
}

void RS_WorldLocalHandle::beginModificationTransaction() {
    _lockServer()->beginModificationTransaction();
}

void RS_WorldLocalHandle::endModificationTransaction() {
    _lockServer()->endModificationTransaction();
}

RSC_World RS_WorldLocalHandle::getWorld() { return _lockServer()->getWorldRSC(); }

RS_WorldCharacterizationNames RS_WorldLocalHandle::getWorldCharacterizationNames() {
    return _lockServer()->getWorldCharacterizationNames();
}

RS_WorldCharacterizationNames RS_WorldLocalHandle::getModifiableCharacterizationNames() {
    return _lockServer()->getModifiableCharacterizationNames();
}

RS_WorldCharacterizationNames RS_WorldLocalHandle::getOwnedCharacterizationNames() {
    return _lockServer()->getOwnedCharacterizationNames();
}

std::vector<RS_WorldCharacterizationName> RS_WorldLocalHandle::findDirectDependencies(
    const RS_WorldCharacterizationName &name
) {
    return _lockServer()->findDirectDependencies(name);
}

std::vector<RS_WorldCharacterizationName> RS_WorldLocalHandle::findDirectDependents(
    const RS_WorldCharacterizationName &name
) {
    return _lockServer()->findDirectDependents(name);
}

RS_WorldTask RS_WorldLocalHandle::removeWithDependents(const RS_WorldCharacterizationName &name) {
    return _lockServer()->removeWithDependents(name);
}

RS_WorldTask RS_WorldLocalHandle::setSimulation(const RSC_Simulation &simulation) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_SET_SIMULATION, RS_Any(simulation));
}

RS_WorldTask RS_WorldLocalHandle::addResource(const RSC_ResourceVariant &resource) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_RESOURCE, RS_Any(resource));
}

RS_WorldTask RS_WorldLocalHandle::removeResource(const std::string &name) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_RESOURCE, RS_Any(name));
}

RSC_ResourceVariant RS_WorldLocalHandle::findResource(const std::string &name) {
    RS_Any found = _lockServer()->findCharacterization({RSE_WORLD_RSC_RESOURCE, name});
    return found ? found.as<RSC_ResourceVariant>() : RSC_ResourceVariant();
}

RGid RS_WorldLocalHandle::findResourceGID(const std::string &name) {
    return _lockServer()->findCharacterizationGID({RSE_WORLD_RSC_RESOURCE, name});
}

std::string RS_WorldLocalHandle::findResourceName(RGid gid) {
    return _lockServer()->findCharacterizationName(RSE_WORLD_RSC_RESOURCE, gid);
}

RS_WorldTask RS_WorldLocalHandle::addEssence(const RSC_EssenceVariant &essence) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_ESSENCE, RS_Any(essence));
}

RS_WorldTask
RS_WorldLocalHandle::updateEssence(const std::string &name, const RSC_EssenceVariant &essence) {
    return _lockServer()->queueCommand(
        RSE_WORLD_COMMAND_UPDATE_ESSENCE, RS_Any(std::make_pair(name, essence))
    );
}

RS_WorldTask RS_WorldLocalHandle::removeEssence(const std::string &name) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_ESSENCE, RS_Any(name));
}

RSC_EssenceVariant RS_WorldLocalHandle::findEssence(const std::string &name) {
    RS_Any found = _lockServer()->findCharacterization({RSE_WORLD_RSC_ESSENCE, name});
    return found ? found.as<RSC_EssenceVariant>() : RSC_EssenceVariant();
}

RGid RS_WorldLocalHandle::findEssenceGID(const std::string &name) {
    return _lockServer()->findCharacterizationGID({RSE_WORLD_RSC_ESSENCE, name});
}

std::string RS_WorldLocalHandle::findEssenceName(RGid gid) {
    return _lockServer()->findCharacterizationName(RSE_WORLD_RSC_ESSENCE, gid);
}

RS_WorldTask RS_WorldLocalHandle::addEntity(const RSC_EntityVariant &entity) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_ENTITY, RS_Any(entity));
}

RS_WorldTask RS_WorldLocalHandle::removeEntity(const std::string &name) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_ENTITY, RS_Any(name));
}

RS_WorldTask RS_WorldLocalHandle::freezeEntity(const std::string &name) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_FREEZE_ENTITY, RS_Any(name));
}

RS_WorldTask RS_WorldLocalHandle::unfreezeEntity(const std::string &name) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_UNFREEZE_ENTITY, RS_Any(name));
}

bool RS_WorldLocalHandle::isEntityFrozen(const std::string &name) {
    return _lockServer()->isEntityFrozen(name);
}

RSC_EntityVariant RS_WorldLocalHandle::findEntity(const std::string &name) {
    RS_Any found = _lockServer()->findCharacterization({RSE_WORLD_RSC_ENTITY, name});
    return found ? found.as<RSC_EntityVariant>() : RSC_EntityVariant();
}

RGid RS_WorldLocalHandle::findEntityGID(const std::string &name) {
    return _lockServer()->findCharacterizationGID({RSE_WORLD_RSC_ENTITY, name});
}

std::string RS_WorldLocalHandle::findEntityName(RGid gid) {
    return _lockServer()->findCharacterizationName(RSE_WORLD_RSC_ENTITY, gid);
}

RS_WorldTask RS_WorldLocalHandle::addRecord(const RSC_RecordVariant &record) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_RECORD, RS_Any(record));
}

RS_WorldTask RS_WorldLocalHandle::removeRecord(const std::string &name) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_RECORD, RS_Any(name));
}

RSC_RecordVariant RS_WorldLocalHandle::findRecord(const std::string &name) {
    RS_Any found = _lockServer()->findCharacterization({RSE_WORLD_RSC_RECORD, name});
    return found ? found.as<RSC_RecordVariant>() : RSC_RecordVariant();
}

RGid RS_WorldLocalHandle::findRecordGID(const std::string &name) {
    return _lockServer()->findCharacterizationGID({RSE_WORLD_RSC_RECORD, name});
}

std::string RS_WorldLocalHandle::findRecordName(RGid gid) {
    return _lockServer()->findCharacterizationName(RSE_WORLD_RSC_RECORD, gid);
}

RS_WorldTask RS_WorldLocalHandle::addSignal(const RSC_SignalVariant &signal) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_SIGNAL, RS_Any(signal));
}

RS_WorldTask RS_WorldLocalHandle::removeSignal(const std::string &name) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_SIGNAL, RS_Any(name));
}

RSC_SignalVariant RS_WorldLocalHandle::findSignal(const std::string &name) {
    RS_Any found = _lockServer()->findCharacterization({RSE_WORLD_RSC_SIGNAL, name});
    return found ? found.as<RSC_SignalVariant>() : RSC_SignalVariant();
}

RGid RS_WorldLocalHandle::findSignalGID(const std::string &name) {
    return _lockServer()->findCharacterizationGID({RSE_WORLD_RSC_SIGNAL, name});
}

std::string RS_WorldLocalHandle::findSignalName(RGid gid) {
    return _lockServer()->findCharacterizationName(RSE_WORLD_RSC_SIGNAL, gid);
}

RS_WorldTask RS_WorldLocalHandle::addRecorder(const RSC_RecorderVariant &recorder) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_RECORDER, RS_Any(recorder));
}

RS_WorldTask RS_WorldLocalHandle::removeRecorder(const std::string &name) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_RECORDER, RS_Any(name));
}

RSC_RecorderVariant RS_WorldLocalHandle::findRecorder(const std::string &name) {
    RS_Any found = _lockServer()->findCharacterization({RSE_WORLD_RSC_RECORDER, name});
    return found ? found.as<RSC_RecorderVariant>() : RSC_RecorderVariant();
}

RGid RS_WorldLocalHandle::findRecorderGID(const std::string &name) {
    return _lockServer()->findCharacterizationGID({RSE_WORLD_RSC_RECORDER, name});
}

std::string RS_WorldLocalHandle::findRecorderName(RGid gid) {
    return _lockServer()->findCharacterizationName(RSE_WORLD_RSC_RECORDER, gid);
}

RS_WorldTask RS_WorldLocalHandle::addController(const RSC_ControllerVariant &controller) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_CONTROLLER, RS_Any(controller));
}

RS_WorldTask RS_WorldLocalHandle::removeController(const std::string &name) {
    return _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_CONTROLLER, RS_Any(name));
}

RSC_ControllerVariant RS_WorldLocalHandle::findController(const std::string &name) {
    RS_Any found = _lockServer()->findCharacterization({RSE_WORLD_RSC_CONTROLLER, name});
    return found ? found.as<RSC_ControllerVariant>() : RSC_ControllerVariant();
}

RGid RS_WorldLocalHandle::findControllerGID(const std::string &name) {
    return _lockServer()->findCharacterizationGID({RSE_WORLD_RSC_CONTROLLER, name});
}

std::string RS_WorldLocalHandle::findControllerName(RGid gid) {
    return _lockServer()->findCharacterizationName(RSE_WORLD_RSC_CONTROLLER, gid);
}

std::shared_ptr<RS_WorldLocalServer> RS_WorldLocalHandle::_lockServer() {
    std::shared_ptr<RS_WorldLocalServer> server = _server.lock();
    if (!server) RS_THROW(RS_CommunicationException("World is gone"));
    return server;
}

}  // namespace rise
