// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_user_handle.h"

#include <utility>

#include "rise_origin/utils/rs_conf.h"

using namespace rise::rsc;

namespace rise {

RS_WorldUserHandle::RS_WorldUserHandle(std::shared_ptr<RS_WorldSupervisorUser> user)
    : _user(std::move(user)) {}

/*****************************************************************
 * Identity
 *****************************************************************/
std::string RS_WorldUserHandle::name() { return _user->getWorldName(); }

/*****************************************************************
 * Info
 *****************************************************************/
std::string RS_WorldUserHandle::getInfo(const std::string &info_name) {
    return _user->getWorldInfo(info_name);
}

bool RS_WorldUserHandle::isLocal() { return _user->getUserName() == RS_WORLD_LOCAL_USER; }

/*****************************************************************
 * State
 *****************************************************************/
bool RS_WorldUserHandle::isPending() {
    RSE_WorldStatus status = _user->getWorldStatus();
    return status == RSE_WORLD_UNINITIALIZED || status == RSE_WORLD_INITIALIZING;
}

bool RS_WorldUserHandle::isRunning() { return _user->getWorldStatus() == RSE_WORLD_RUNNING; }

bool RS_WorldUserHandle::isPaused() { return _user->getWorldStatus() == RSE_WORLD_PAUSED; }

bool RS_WorldUserHandle::isEnd() { return isWorldEnd(_user->getWorldStatus()); }

void RS_WorldUserHandle::pause() { _user->controlWorld(RSE_WORLD_SUPERVISOR_CONTROL_PAUSE); }

void RS_WorldUserHandle::resume() { _user->controlWorld(RSE_WORLD_SUPERVISOR_CONTROL_RESUME); }

void RS_WorldUserHandle::terminate() {
    _user->controlWorld(RSE_WORLD_SUPERVISOR_CONTROL_TERMINATE);
}

RSE_WorldStatus RS_WorldUserHandle::getStatus() { return _user->getWorldStatus(); }

bool RS_WorldUserHandle::waitForRunning() {
    RSE_WorldStatus status = _user->getWorldStatus();
    while (status != RSE_WORLD_RUNNING && !isWorldEnd(status)) {
        status = _user->waitForWorldStatusChange(status);
    }
    return status == RSE_WORLD_RUNNING;
}

void RS_WorldUserHandle::waitForEnd() {
    RSE_WorldStatus status = _user->getWorldStatus();
    while (!isWorldEnd(status)) status = _user->waitForWorldStatusChange(status);
}

RSE_WorldStatus RS_WorldUserHandle::waitForStatusChange(RSE_WorldStatus last_status) {
    return _user->waitForWorldStatusChange(last_status);
}

/*****************************************************************
 * Messages
 *****************************************************************/
RBigIndex RS_WorldUserHandle::getNewestMessageIndex() {
    return _user->getMessageLog().getNewestMessageIndex();
}

RBigIndex RS_WorldUserHandle::getOldestMessageIndex() {
    return _user->getMessageLog().getOldestMessageIndex();
}

std::vector<RS_WorldMessage> RS_WorldUserHandle::getMessagesMatching(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) {
    return _user->getMessageLog().getMessagesMatching(max_count, oldest_index, newest_index, level);
}

RS_WorldMessage RS_WorldUserHandle::waitForMessage(RSE_WorldMessageLevel level) {
    return _user->getMessageLog().waitForMessage(level);
}

RSize RS_WorldUserHandle::getMessageBufferSize() {
    return _user->getMessageLog().getMessageBufferSize();
}

void RS_WorldUserHandle::setMessageBufferSize(RSize max_messages) {
    _user->getMessageLog().setMessageBufferSize(max_messages);
}

/*****************************************************************
 * Modification transactions
 *****************************************************************/
void RS_WorldUserHandle::beginModificationTransaction() {
    // Released by endModificationTransaction(), so the transaction stays one thread's.
    _open_transaction_mutex.lock();
    if (!_open_transaction) _open_transaction = std::make_unique<RS_WorldSupervisorTransaction>();
}

void RS_WorldUserHandle::endModificationTransaction() {
    if (_open_transaction) {
        _user->submitTransaction(std::move(*_open_transaction));
        _open_transaction.reset();
    }
    // Matches the lock taken in beginModificationTransaction().
    _open_transaction_mutex.unlock();
}

/*****************************************************************
 * Root
 *****************************************************************/
RSC_World RS_WorldUserHandle::getWorld() { return _user->getWorldRSC(); }

RS_WorldCharacterizationNames RS_WorldUserHandle::getWorldCharacterizationNames() {
    return _user->getCharacterizationNames(RSE_WORLD_SUPERVISOR_NAME_SCOPE_WORLD);
}

RS_WorldCharacterizationNames RS_WorldUserHandle::getModifiableCharacterizationNames() {
    return _user->getCharacterizationNames(RSE_WORLD_SUPERVISOR_NAME_SCOPE_MODIFIABLE);
}

RS_WorldCharacterizationNames RS_WorldUserHandle::getOwnedCharacterizationNames() {
    return _user->getCharacterizationNames(RSE_WORLD_SUPERVISOR_NAME_SCOPE_OWNED);
}

std::vector<RS_WorldCharacterizationName> RS_WorldUserHandle::findDirectDependencies(
    const RS_WorldCharacterizationName &name
) {
    return _user->findDirectDependencies(name);
}

std::vector<RS_WorldCharacterizationName> RS_WorldUserHandle::findDirectDependents(
    const RS_WorldCharacterizationName &name
) {
    return _user->findDirectDependents(name);
}

RS_WorldTask RS_WorldUserHandle::removeWithDependents(const RS_WorldCharacterizationName &name) {
    std::vector<RS_WorldCharacterizationName> order = _user->findRemovalOrder(name);
    std::lock_guard lock(_open_transaction_mutex);
    const bool is_own_transaction = !_open_transaction;
    if (is_own_transaction) beginModificationTransaction();
    RS_WorldTask task;
    for (const auto &one : order) {
        task = _queueCommand(_getRemoveCommandType(one.type), RS_Any(one.name));
    }
    if (is_own_transaction) endModificationTransaction();
    return task;
}

RS_WorldTask RS_WorldUserHandle::setSimulation(const RSC_Simulation &simulation) {
    return _queueCommand(RSE_WORLD_COMMAND_SET_SIMULATION, RS_Any(simulation));
}

/*****************************************************************
 * Resource
 *****************************************************************/
RS_WorldTask RS_WorldUserHandle::addResource(const RSC_ResourceVariant &resource) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_RESOURCE, RS_Any(resource));
}

RS_WorldTask RS_WorldUserHandle::removeResource(const std::string &name) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_RESOURCE, RS_Any(name));
}

RSC_ResourceVariant RS_WorldUserHandle::findResource(const std::string &name) {
    RS_Any found = _user->findCharacterization({RSE_WORLD_RSC_RESOURCE, name});
    return found ? found.as<RSC_ResourceVariant>() : RSC_ResourceVariant();
}

RIndex RS_WorldUserHandle::findResourceGID(const std::string &name) {
    return _user->findCharacterizationGID({RSE_WORLD_RSC_RESOURCE, name});
}

std::string RS_WorldUserHandle::findResourceName(RIndex gid) {
    return _user->findCharacterizationName(RSE_WORLD_RSC_RESOURCE, gid);
}

/*****************************************************************
 * Essence
 *****************************************************************/
RS_WorldTask RS_WorldUserHandle::addEssence(const RSC_EssenceVariant &essence) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_ESSENCE, RS_Any(essence));
}

RS_WorldTask
RS_WorldUserHandle::updateEssence(const std::string &name, const RSC_EssenceVariant &essence) {
    return _queueCommand(
        RSE_WORLD_COMMAND_UPDATE_ESSENCE, RS_Any(std::make_pair(name, essence))
    );
}

RS_WorldTask RS_WorldUserHandle::removeEssence(const std::string &name) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_ESSENCE, RS_Any(name));
}

RSC_EssenceVariant RS_WorldUserHandle::findEssence(const std::string &name) {
    RS_Any found = _user->findCharacterization({RSE_WORLD_RSC_ESSENCE, name});
    return found ? found.as<RSC_EssenceVariant>() : RSC_EssenceVariant();
}

RIndex RS_WorldUserHandle::findEssenceGID(const std::string &name) {
    return _user->findCharacterizationGID({RSE_WORLD_RSC_ESSENCE, name});
}

std::string RS_WorldUserHandle::findEssenceName(RIndex gid) {
    return _user->findCharacterizationName(RSE_WORLD_RSC_ESSENCE, gid);
}

/*****************************************************************
 * Entity
 *****************************************************************/
RS_WorldTask RS_WorldUserHandle::addEntity(const RSC_EntityVariant &entity) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_ENTITY, RS_Any(entity));
}

RS_WorldTask RS_WorldUserHandle::removeEntity(const std::string &name) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_ENTITY, RS_Any(name));
}

RS_WorldTask RS_WorldUserHandle::freezeEntity(const std::string &name) {
    return _queueCommand(RSE_WORLD_COMMAND_FREEZE_ENTITY, RS_Any(name));
}

RS_WorldTask RS_WorldUserHandle::unfreezeEntity(const std::string &name) {
    return _queueCommand(RSE_WORLD_COMMAND_UNFREEZE_ENTITY, RS_Any(name));
}

bool RS_WorldUserHandle::isEntityFrozen(const std::string &name) {
    return _user->isEntityFrozen(name);
}

RSC_EntityVariant RS_WorldUserHandle::findEntity(const std::string &name) {
    RS_Any found = _user->findCharacterization({RSE_WORLD_RSC_ENTITY, name});
    return found ? found.as<RSC_EntityVariant>() : RSC_EntityVariant();
}

RIndex RS_WorldUserHandle::findEntityGID(const std::string &name) {
    return _user->findCharacterizationGID({RSE_WORLD_RSC_ENTITY, name});
}

std::string RS_WorldUserHandle::findEntityName(RIndex gid) {
    return _user->findCharacterizationName(RSE_WORLD_RSC_ENTITY, gid);
}

/*****************************************************************
 * Record
 *****************************************************************/
RS_WorldTask RS_WorldUserHandle::addRecord(const RSC_RecordVariant &record) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_RECORD, RS_Any(record));
}

RS_WorldTask RS_WorldUserHandle::removeRecord(const std::string &name) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_RECORD, RS_Any(name));
}

RSC_RecordVariant RS_WorldUserHandle::findRecord(const std::string &name) {
    RS_Any found = _user->findCharacterization({RSE_WORLD_RSC_RECORD, name});
    return found ? found.as<RSC_RecordVariant>() : RSC_RecordVariant();
}

RIndex RS_WorldUserHandle::findRecordGID(const std::string &name) {
    return _user->findCharacterizationGID({RSE_WORLD_RSC_RECORD, name});
}

std::string RS_WorldUserHandle::findRecordName(RIndex gid) {
    return _user->findCharacterizationName(RSE_WORLD_RSC_RECORD, gid);
}

/*****************************************************************
 * Signal
 *****************************************************************/
RS_WorldTask RS_WorldUserHandle::addSignal(const RSC_SignalVariant &signal) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_SIGNAL, RS_Any(signal));
}

RS_WorldTask RS_WorldUserHandle::removeSignal(const std::string &name) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_SIGNAL, RS_Any(name));
}

RSC_SignalVariant RS_WorldUserHandle::findSignal(const std::string &name) {
    RS_Any found = _user->findCharacterization({RSE_WORLD_RSC_SIGNAL, name});
    return found ? found.as<RSC_SignalVariant>() : RSC_SignalVariant();
}

RIndex RS_WorldUserHandle::findSignalGID(const std::string &name) {
    return _user->findCharacterizationGID({RSE_WORLD_RSC_SIGNAL, name});
}

std::string RS_WorldUserHandle::findSignalName(RIndex gid) {
    return _user->findCharacterizationName(RSE_WORLD_RSC_SIGNAL, gid);
}

/*****************************************************************
 * Recorder
 *****************************************************************/
RS_WorldTask RS_WorldUserHandle::addRecorder(const RSC_RecorderVariant &recorder) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_RECORDER, RS_Any(recorder));
}

RS_WorldTask RS_WorldUserHandle::removeRecorder(const std::string &name) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_RECORDER, RS_Any(name));
}

RSC_RecorderVariant RS_WorldUserHandle::findRecorder(const std::string &name) {
    RS_Any found = _user->findCharacterization({RSE_WORLD_RSC_RECORDER, name});
    return found ? found.as<RSC_RecorderVariant>() : RSC_RecorderVariant();
}

RIndex RS_WorldUserHandle::findRecorderGID(const std::string &name) {
    return _user->findCharacterizationGID({RSE_WORLD_RSC_RECORDER, name});
}

std::string RS_WorldUserHandle::findRecorderName(RIndex gid) {
    return _user->findCharacterizationName(RSE_WORLD_RSC_RECORDER, gid);
}

/*****************************************************************
 * Controller
 *****************************************************************/
RS_WorldTask RS_WorldUserHandle::addController(const RSC_ControllerVariant &controller) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_CONTROLLER, RS_Any(controller));
}

RS_WorldTask RS_WorldUserHandle::removeController(const std::string &name) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_CONTROLLER, RS_Any(name));
}

RSC_ControllerVariant RS_WorldUserHandle::findController(const std::string &name) {
    RS_Any found = _user->findCharacterization({RSE_WORLD_RSC_CONTROLLER, name});
    return found ? found.as<RSC_ControllerVariant>() : RSC_ControllerVariant();
}

RIndex RS_WorldUserHandle::findControllerGID(const std::string &name) {
    return _user->findCharacterizationGID({RSE_WORLD_RSC_CONTROLLER, name});
}

std::string RS_WorldUserHandle::findControllerName(RIndex gid) {
    return _user->findCharacterizationName(RSE_WORLD_RSC_CONTROLLER, gid);
}

RS_WorldTask
RS_WorldUserHandle::_queueCommand(RSE_WorldCommandType type, RS_Any argument) {
    std::lock_guard lock(_open_transaction_mutex);
    RS_WorldCommand command;
    command.type = type;
    command.argument = std::move(argument);
    if (_open_transaction) return _open_transaction->addCommand(std::move(command));

    RS_WorldSupervisorTransaction transaction;
    RS_WorldTask task = transaction.addCommand(std::move(command));
    _user->submitTransaction(std::move(transaction));
    return task;
}

RSE_WorldCommandType RS_WorldUserHandle::_getRemoveCommandType(RSE_WorldRSCType type) {
    switch (type) {
        case RSE_WORLD_RSC_RESOURCE:
            return RSE_WORLD_COMMAND_REMOVE_RESOURCE;
        case RSE_WORLD_RSC_ESSENCE:
            return RSE_WORLD_COMMAND_REMOVE_ESSENCE;
        case RSE_WORLD_RSC_ENTITY:
            return RSE_WORLD_COMMAND_REMOVE_ENTITY;
        case RSE_WORLD_RSC_RECORD:
            return RSE_WORLD_COMMAND_REMOVE_RECORD;
        case RSE_WORLD_RSC_SIGNAL:
            return RSE_WORLD_COMMAND_REMOVE_SIGNAL;
        case RSE_WORLD_RSC_RECORDER:
            return RSE_WORLD_COMMAND_REMOVE_RECORDER;
        case RSE_WORLD_RSC_CONTROLLER:
            return RSE_WORLD_COMMAND_REMOVE_CONTROLLER;
    }
    return RSE_WORLD_COMMAND_REMOVE_ENTITY;
}

}  // namespace rise
