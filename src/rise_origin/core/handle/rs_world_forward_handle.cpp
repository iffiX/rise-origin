// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_forward_handle.h"

#include <utility>

namespace rise {

RS_WorldForwardHandle::RS_WorldForwardHandle(std::shared_ptr<RS_WorldHandle> raw)
    : _raw(std::move(raw)) {}

/*****************************************************************
 * Handle
 *****************************************************************/
bool RS_WorldForwardHandle::isLocal() { return _raw->isLocal(); }

bool RS_WorldForwardHandle::isValid() { return _raw->isValid(); }

/*****************************************************************
 * World info
 *****************************************************************/
std::string RS_WorldForwardHandle::name() { return _raw->name(); }

std::string RS_WorldForwardHandle::getInfo(const std::string &info_name) {
    return _raw->getInfo(info_name);
}

/*****************************************************************
 * State
 *****************************************************************/
bool RS_WorldForwardHandle::isPending() { return _raw->isPending(); }

bool RS_WorldForwardHandle::isRunning() { return _raw->isRunning(); }

bool RS_WorldForwardHandle::isPaused() { return _raw->isPaused(); }

bool RS_WorldForwardHandle::isEnd() { return _raw->isEnd(); }

RS_WorldTask<void> RS_WorldForwardHandle::pause() { return _raw->pause(); }

RS_WorldTask<void> RS_WorldForwardHandle::resume() { return _raw->resume(); }

RS_WorldTask<void> RS_WorldForwardHandle::terminate() { return _raw->terminate(); }

RSE_WorldStatus RS_WorldForwardHandle::getStatus() { return _raw->getStatus(); }

bool RS_WorldForwardHandle::waitForRunning() { return _raw->waitForRunning(); }

bool RS_WorldForwardHandle::waitForEnd() { return _raw->waitForEnd(); }

RSE_WorldStatus RS_WorldForwardHandle::waitForStatusChange(RSE_WorldStatus last_status) {
    return _raw->waitForStatusChange(last_status);
}

/*****************************************************************
 * Messages
 *****************************************************************/
RBigIndex RS_WorldForwardHandle::getNewestMessageIndex() { return _raw->getNewestMessageIndex(); }

RBigIndex RS_WorldForwardHandle::getOldestMessageIndex() { return _raw->getOldestMessageIndex(); }

std::vector<RS_WorldMessage> RS_WorldForwardHandle::getMessagesMatching(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) {
    return _raw->getMessagesMatching(max_count, oldest_index, newest_index, level);
}

RS_WorldMessage RS_WorldForwardHandle::waitForMessage(RSE_WorldMessageLevel level) {
    return _raw->waitForMessage(level);
}

RSize RS_WorldForwardHandle::getMessageBufferSize() { return _raw->getMessageBufferSize(); }

void RS_WorldForwardHandle::setMessageBufferSize(RSize max_messages) {
    _raw->setMessageBufferSize(max_messages);
}

/*****************************************************************
 * Modification transactions
 *****************************************************************/
void RS_WorldForwardHandle::beginModificationTransaction() { _raw->beginModificationTransaction(); }

void RS_WorldForwardHandle::endModificationTransaction() { _raw->endModificationTransaction(); }

/*****************************************************************
 * Whole world
 *****************************************************************/
RS_WorldTask<rsc::RSC_World> RS_WorldForwardHandle::getWorld() { return _raw->getWorld(); }

RS_WorldTask<RS_WorldCharacterizationNames> RS_WorldForwardHandle::getWorldCharacterizationNames() {
    return _raw->getWorldCharacterizationNames();
}

RS_WorldTask<RS_WorldCharacterizationNames>
RS_WorldForwardHandle::getModifiableCharacterizationNames() {
    return _raw->getModifiableCharacterizationNames();
}

RS_WorldTask<RS_WorldCharacterizationNames> RS_WorldForwardHandle::getOwnedCharacterizationNames() {
    return _raw->getOwnedCharacterizationNames();
}

RS_WorldTask<std::vector<RS_WorldCharacterizationName>>
RS_WorldForwardHandle::findDirectDependencies(const RS_WorldCharacterizationName &name) {
    return _raw->findDirectDependencies(name);
}

RS_WorldTask<std::vector<RS_WorldCharacterizationName>> RS_WorldForwardHandle::findDirectDependents(
    const RS_WorldCharacterizationName &name
) {
    return _raw->findDirectDependents(name);
}

RS_WorldTask<void> RS_WorldForwardHandle::removeWithDependents(
    const RS_WorldCharacterizationName &name
) {
    return _raw->removeWithDependents(name);
}

RS_WorldTask<void> RS_WorldForwardHandle::setSimulation(const rsc::RSC_Simulation &simulation) {
    return _raw->setSimulation(simulation);
}

/*****************************************************************
 * Resource
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldForwardHandle::addResource(const rsc::RSC_ResourceVariant &resource) {
    return _raw->addResource(resource);
}

RS_WorldTask<void> RS_WorldForwardHandle::removeResource(const std::string &name) {
    return _raw->removeResource(name);
}

RS_WorldTask<rsc::RSC_ResourceVariant> RS_WorldForwardHandle::findResource(
    const std::string &name
) {
    return _raw->findResource(name);
}

RS_WorldTask<RGid> RS_WorldForwardHandle::findResourceGID(const std::string &name) {
    return _raw->findResourceGID(name);
}

RS_WorldTask<std::string> RS_WorldForwardHandle::findResourceName(RGid gid) {
    return _raw->findResourceName(gid);
}

/*****************************************************************
 * Essence
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldForwardHandle::addEssence(const rsc::RSC_EssenceVariant &essence) {
    return _raw->addEssence(essence);
}

RS_WorldTask<RGid> RS_WorldForwardHandle::updateEssence(
    const std::string &name,
    const rsc::RSC_EssenceVariant &essence
) {
    return _raw->updateEssence(name, essence);
}

RS_WorldTask<void> RS_WorldForwardHandle::removeEssence(const std::string &name) {
    return _raw->removeEssence(name);
}

RS_WorldTask<rsc::RSC_EssenceVariant> RS_WorldForwardHandle::findEssence(const std::string &name) {
    return _raw->findEssence(name);
}

RS_WorldTask<RGid> RS_WorldForwardHandle::findEssenceGID(const std::string &name) {
    return _raw->findEssenceGID(name);
}

RS_WorldTask<std::string> RS_WorldForwardHandle::findEssenceName(RGid gid) {
    return _raw->findEssenceName(gid);
}

/*****************************************************************
 * Entity
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldForwardHandle::addEntity(const rsc::RSC_EntityVariant &entity) {
    return _raw->addEntity(entity);
}

RS_WorldTask<void> RS_WorldForwardHandle::removeEntity(const std::string &name) {
    return _raw->removeEntity(name);
}

RS_WorldTask<void> RS_WorldForwardHandle::freezeEntity(const std::string &name) {
    return _raw->freezeEntity(name);
}

RS_WorldTask<void> RS_WorldForwardHandle::unfreezeEntity(const std::string &name) {
    return _raw->unfreezeEntity(name);
}

RS_WorldTask<bool> RS_WorldForwardHandle::isEntityFrozen(const std::string &name) {
    return _raw->isEntityFrozen(name);
}

RS_WorldTask<rsc::RSC_EntityVariant> RS_WorldForwardHandle::findEntity(const std::string &name) {
    return _raw->findEntity(name);
}

RS_WorldTask<RGid> RS_WorldForwardHandle::findEntityGID(const std::string &name) {
    return _raw->findEntityGID(name);
}

RS_WorldTask<std::string> RS_WorldForwardHandle::findEntityName(RGid gid) {
    return _raw->findEntityName(gid);
}

/*****************************************************************
 * Record
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldForwardHandle::addRecord(const rsc::RSC_RecordVariant &record) {
    return _raw->addRecord(record);
}

RS_WorldTask<void> RS_WorldForwardHandle::removeRecord(const std::string &name) {
    return _raw->removeRecord(name);
}

RS_WorldTask<rsc::RSC_RecordVariant> RS_WorldForwardHandle::findRecord(const std::string &name) {
    return _raw->findRecord(name);
}

RS_WorldTask<RGid> RS_WorldForwardHandle::findRecordGID(const std::string &name) {
    return _raw->findRecordGID(name);
}

RS_WorldTask<std::string> RS_WorldForwardHandle::findRecordName(RGid gid) {
    return _raw->findRecordName(gid);
}

/*****************************************************************
 * Signal
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldForwardHandle::addSignal(const rsc::RSC_SignalVariant &signal) {
    return _raw->addSignal(signal);
}

RS_WorldTask<void> RS_WorldForwardHandle::removeSignal(const std::string &name) {
    return _raw->removeSignal(name);
}

RS_WorldTask<rsc::RSC_SignalVariant> RS_WorldForwardHandle::findSignal(const std::string &name) {
    return _raw->findSignal(name);
}

RS_WorldTask<RGid> RS_WorldForwardHandle::findSignalGID(const std::string &name) {
    return _raw->findSignalGID(name);
}

RS_WorldTask<std::string> RS_WorldForwardHandle::findSignalName(RGid gid) {
    return _raw->findSignalName(gid);
}

/*****************************************************************
 * Recorder
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldForwardHandle::addRecorder(const rsc::RSC_RecorderVariant &recorder) {
    return _raw->addRecorder(recorder);
}

RS_WorldTask<void> RS_WorldForwardHandle::removeRecorder(const std::string &name) {
    return _raw->removeRecorder(name);
}

RS_WorldTask<rsc::RSC_RecorderVariant> RS_WorldForwardHandle::findRecorder(
    const std::string &name
) {
    return _raw->findRecorder(name);
}

RS_WorldTask<RGid> RS_WorldForwardHandle::findRecorderGID(const std::string &name) {
    return _raw->findRecorderGID(name);
}

RS_WorldTask<std::string> RS_WorldForwardHandle::findRecorderName(RGid gid) {
    return _raw->findRecorderName(gid);
}

/*****************************************************************
 * Controller
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldForwardHandle::addController(
    const rsc::RSC_ControllerVariant &controller
) {
    return _raw->addController(controller);
}

RS_WorldTask<void> RS_WorldForwardHandle::removeController(const std::string &name) {
    return _raw->removeController(name);
}

RS_WorldTask<rsc::RSC_ControllerVariant> RS_WorldForwardHandle::findController(
    const std::string &name
) {
    return _raw->findController(name);
}

RS_WorldTask<RGid> RS_WorldForwardHandle::findControllerGID(const std::string &name) {
    return _raw->findControllerGID(name);
}

RS_WorldTask<std::string> RS_WorldForwardHandle::findControllerName(RGid gid) {
    return _raw->findControllerName(gid);
}

}  // namespace rise
