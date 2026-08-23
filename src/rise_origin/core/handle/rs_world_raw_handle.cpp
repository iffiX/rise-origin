// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_raw_handle.h"

#include "rise_origin/core/kernel/rs_kernel_manager.h"

using namespace std;
using namespace rise::rsc;

namespace rise {

RS_WorldRawHandle::RS_WorldRawHandle(const std::shared_ptr<RS_World>& world) : _world(world) {}

/*****************************************************************
 * Identity
 *****************************************************************/
std::string RS_WorldRawHandle::name() { return _world->name; }

/*****************************************************************
 * Info
 *****************************************************************/
std::string RS_WorldRawHandle::getInfo(const std::string& info_name) {
    if (_world->waitForLive()) return _world->kernel_manager->getInfo(info_name);
    return "";
}

bool RS_WorldRawHandle::isLocal() { return true; }

/*****************************************************************
 * State
 *****************************************************************/
bool RS_WorldRawHandle::isPending() {
    auto [status, status_info] = _world->getStatusAndStatusInfo();
    return status == RSE_WORLD_UNINITIALIZED || status == RSE_WORLD_INITIALIZING;
}

bool RS_WorldRawHandle::isRunning() {
    auto [status, status_info] = _world->getStatusAndStatusInfo();
    return status == RSE_WORLD_RUNNING;
}

bool RS_WorldRawHandle::isPaused() {
    auto [status, status_info] = _world->getStatusAndStatusInfo();
    return status == RSE_WORLD_PAUSED;
}

bool RS_WorldRawHandle::isEnd() {
    auto [status, status_info] = _world->getStatusAndStatusInfo();
    return isWorldEnd(status);
}

void RS_WorldRawHandle::pause() {
    if (_world->waitForLive()) {
        _world->kernel_manager->pauseKernel();
    }
}

void RS_WorldRawHandle::resume() {
    if (_world->waitForLive()) {
        _world->kernel_manager->resumeKernel();
    }
}

void RS_WorldRawHandle::terminate() {
    if (_world->waitForLive()) {
        _world->kernel_manager->terminateKernel();
    }
}

RSE_WorldStatus RS_WorldRawHandle::getStatus() {
    auto [status, status_info] = _world->getStatusAndStatusInfo();
    return status;
}

bool RS_WorldRawHandle::waitForRunning() { return _world->waitForStatus(RSE_WORLD_RUNNING); }

void RS_WorldRawHandle::waitForEnd() { _world->waitForEnd(); }

RSE_WorldStatus RS_WorldRawHandle::waitForStatusChange(RSE_WorldStatus last_status) {
    return _world->waitForStatusChange(last_status);
}

/*****************************************************************
 * Messages
 *****************************************************************/
RBigIndex RS_WorldRawHandle::getNewestMessageIndex() { return _world->getNewestMessageIndex(); }

RBigIndex RS_WorldRawHandle::getOldestMessageIndex() { return _world->getOldestMessageIndex(); }

std::vector<RS_WorldMessage> RS_WorldRawHandle::getMessagesMatching(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) {
    return _world->getMessagesMatching(max_count, oldest_index, newest_index, level);
}

RS_WorldMessage RS_WorldRawHandle::waitForMessage(RSE_WorldMessageLevel level) {
    return _world->waitForMessage(level);
}

RSize RS_WorldRawHandle::getMessageBufferSize() { return _world->getMessageBufferSize(); }

void RS_WorldRawHandle::setMessageBufferSize(RSize max_messages) {
    _world->setMessageBufferSize(max_messages);
}

/*****************************************************************
 * Modification transactions
 *****************************************************************/
void RS_WorldRawHandle::beginModificationTransaction() {
    // released by endModificationTransaction() so the span stays contiguous
    _world->api_mutex.lock();
    if (_world->waitForLive()) {
        _world->kernel_manager->beginModificationTransaction();
    }
}

void RS_WorldRawHandle::endModificationTransaction() {
    if (_world->waitForLive()) {
        _world->kernel_manager->endModificationTransaction();
    }
    // matches the lock taken in beginModificationTransaction()
    _world->api_mutex.unlock();
}

/*****************************************************************
 * Root
 *****************************************************************/
RSC_World RS_WorldRawHandle::getWorld() {
    if (!_world->waitForLive()) return {};
    RSC_World world = _world->kernel_manager->getWorld();
    world.name = _world->name;
    // Controllers and recorders live on RS_World; merge them in.
    {
        std::lock_guard lock(_world->controllers_mutex);
        for (auto& [_, controller] : _world->controllers) world.controllers.push_back(controller);
    }
    {
        std::lock_guard lock(_world->recorders_mutex);
        for (auto& [_, entry] : _world->recorders) world.recorders.push_back(entry.first);
    }
    return world;
}

RS_WorldCharacterizationNames RS_WorldRawHandle::getWorldCharacterizationNames() {
    if (!_world->waitForLive()) return {};
    RS_WorldCharacterizationNames characterization_names =
        _world->kernel_manager->getWorldCharacterizationNames();
    // Controllers and recorders live on RS_World; merge them in.
    {
        std::lock_guard lock(_world->controllers_mutex);
        characterization_names.controllers.reserve(_world->controllers.size());
        for (auto& [name, _] : _world->controllers)
            characterization_names.controllers.push_back(name);
    }
    {
        std::lock_guard lock(_world->recorders_mutex);
        characterization_names.recorders.reserve(_world->recorders.size());
        for (auto& [name, _] : _world->recorders) characterization_names.recorders.push_back(name);
    }
    return characterization_names;
}

RS_WorldCharacterizationNames RS_WorldRawHandle::getModifiableCharacterizationNames() {
    return getWorldCharacterizationNames();
}

RS_WorldCharacterizationNames RS_WorldRawHandle::getOwnedCharacterizationNames() { return {}; }

RS_WorldTask RS_WorldRawHandle::setSimulation(const RSC_Simulation& simulation) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    return _world->kernel_manager->setSimulationRSC(simulation);
}

/*****************************************************************
 * Resource
 *****************************************************************/
RS_WorldTask RS_WorldRawHandle::addResource(const RSC_ResourceVariant& resource) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    try {
        resource.visit([&](auto& cfg) { _world->validator.validate(cfg); });
    } catch (const std::exception& failure) {
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{failure.what()});
    }
    return _world->kernel_manager->addResource(resource);
}

RS_WorldTask RS_WorldRawHandle::removeResource(const std::string& name) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    return _world->kernel_manager->removeResource(name);
}

RSC_ResourceVariant RS_WorldRawHandle::findResource(const std::string& name) {
    if (_world->waitForLive()) return _world->kernel_manager->findResource(name);
    return {};
}

RIndex RS_WorldRawHandle::findResourceGID(const std::string& name) {
    if (_world->waitForLive()) return _world->kernel_manager->findResourceGID(name);
    return RS_NULL_INDEX;
}

std::string RS_WorldRawHandle::findResourceName(RIndex gid) {
    if (_world->waitForLive()) return _world->kernel_manager->findResourceName(gid);
    return "";
}

/*****************************************************************
 * Essence
 *****************************************************************/
RS_WorldTask RS_WorldRawHandle::addEssence(const RSC_EssenceVariant& essence) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    try {
        essence.visit([&](auto& cfg) { _world->validator.validate(cfg); });
    } catch (const std::exception& failure) {
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{failure.what()});
    }
    return _world->kernel_manager->addEssence(essence);
}

RS_WorldTask
RS_WorldRawHandle::updateEssence(const std::string& name, const RSC_EssenceVariant& essence) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    try {
        essence.visit([&](auto& cfg) { _world->validator.validate(cfg); });
    } catch (const std::exception& failure) {
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{failure.what()});
    }
    return _world->kernel_manager->updateEssence(name, essence);
}

RS_WorldTask RS_WorldRawHandle::removeEssence(const std::string& name) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    return _world->kernel_manager->removeEssence(name);
}

RSC_EssenceVariant RS_WorldRawHandle::findEssence(const std::string& name) {
    if (_world->waitForLive()) return _world->kernel_manager->findEssence(name);
    return {};
}

RIndex RS_WorldRawHandle::findEssenceGID(const std::string& name) {
    if (_world->waitForLive()) return _world->kernel_manager->findEssenceGID(name);
    return RS_NULL_INDEX;
}

std::string RS_WorldRawHandle::findEssenceName(RIndex gid) {
    if (_world->waitForLive()) return _world->kernel_manager->findEssenceName(gid);
    return "";
}

/*****************************************************************
 * Entity
 *****************************************************************/
RS_WorldTask RS_WorldRawHandle::addEntity(const RSC_EntityVariant& entity) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    try {
        entity.visit([&](auto& cfg) { _world->validator.validate(cfg); });
    } catch (const std::exception& failure) {
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{failure.what()});
    }
    return _world->kernel_manager->addEntity(entity);
}

RS_WorldTask RS_WorldRawHandle::removeEntity(const std::string& name) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    return _world->kernel_manager->removeEntity(name);
}

RS_WorldTask RS_WorldRawHandle::freezeEntity(const std::string& name) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    return _world->kernel_manager->freezeEntity(name);
}

RS_WorldTask RS_WorldRawHandle::unfreezeEntity(const std::string& name) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    return _world->kernel_manager->unfreezeEntity(name);
}

bool RS_WorldRawHandle::isEntityFrozen(const std::string& name) {
    if (_world->waitForLive()) return _world->kernel_manager->isEntityFrozen(name);
    return false;
}

RSC_EntityVariant RS_WorldRawHandle::findEntity(const std::string& name) {
    if (_world->waitForLive()) return _world->kernel_manager->findEntity(name);
    return {};
}

RIndex RS_WorldRawHandle::findEntityGID(const std::string& name) {
    if (_world->waitForLive()) return _world->kernel_manager->findEntityGID(name);
    return RS_NULL_INDEX;
}

std::string RS_WorldRawHandle::findEntityName(RIndex gid) {
    if (_world->waitForLive()) return _world->kernel_manager->findEntityName(gid);
    return "";
}

/*****************************************************************
 * Record
 *****************************************************************/
RS_WorldTask RS_WorldRawHandle::addRecord(const RSC_RecordVariant& record) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    try {
        record.visit([&](auto& cfg) { _world->validator.validate(cfg); });
    } catch (const std::exception& failure) {
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{failure.what()});
    }
    return _world->kernel_manager->addRecord(record);
}

RS_WorldTask RS_WorldRawHandle::removeRecord(const std::string& name) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    return _world->kernel_manager->removeRecord(name);
}

RSC_RecordVariant RS_WorldRawHandle::findRecord(const std::string& name) {
    if (_world->waitForLive()) return _world->kernel_manager->findRecord(name);
    return {};
}

RIndex RS_WorldRawHandle::findRecordGID(const std::string& name) {
    if (_world->waitForLive()) return _world->kernel_manager->findRecordGID(name);
    return RS_NULL_INDEX;
}

std::string RS_WorldRawHandle::findRecordName(RIndex gid) {
    if (_world->waitForLive()) return _world->kernel_manager->findRecordName(gid);
    return "";
}

/*****************************************************************
 * Signal
 *****************************************************************/
RS_WorldTask RS_WorldRawHandle::addSignal(const RSC_SignalVariant& signal) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    try {
        signal.visit([&](auto& cfg) { _world->validator.validate(cfg); });
    } catch (const std::exception& failure) {
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{failure.what()});
    }
    return _world->kernel_manager->addSignal(signal);
}

RS_WorldTask RS_WorldRawHandle::removeSignal(const std::string& name) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    return _world->kernel_manager->removeSignal(name);
}

RSC_SignalVariant RS_WorldRawHandle::findSignal(const std::string& name) {
    if (_world->waitForLive()) return _world->kernel_manager->findSignal(name);
    return {};
}

RIndex RS_WorldRawHandle::findSignalGID(const std::string& name) {
    if (_world->waitForLive()) return _world->kernel_manager->findSignalGID(name);
    return RS_NULL_INDEX;
}

std::string RS_WorldRawHandle::findSignalName(RIndex gid) {
    if (_world->waitForLive()) return _world->kernel_manager->findSignalName(gid);
    return "";
}

/*****************************************************************
 * Recorder
 *****************************************************************/
RS_WorldTask RS_WorldRawHandle::addRecorder(const RSC_RecorderVariant& recorder) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    try {
        _world->addRecorder(recorder);
    } catch (const std::exception& failure) {
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{failure.what()});
    }
    return RS_WorldTask::makeFinished(RS_WorldTaskDataSuccess{});
}

RS_WorldTask RS_WorldRawHandle::removeRecorder(const std::string& name) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    try {
        _world->removeRecorder(name);
    } catch (const std::exception& failure) {
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{failure.what()});
    }
    return RS_WorldTask::makeFinished(RS_WorldTaskDataSuccess{});
}

RSC_RecorderVariant RS_WorldRawHandle::findRecorder(const std::string& name) {
    if (_world->waitForLive()) return _world->findRecorder(name);
    return {};
}

RIndex RS_WorldRawHandle::findRecorderGID(const std::string& name) {
    if (_world->waitForLive()) return _world->findRecorderGID(name);
    return RS_NULL_INDEX;
}

std::string RS_WorldRawHandle::findRecorderName(RIndex gid) {
    if (_world->waitForLive()) return _world->findRecorderName(gid);
    return "";
}

/*****************************************************************
 * Controller
 *****************************************************************/
RS_WorldTask RS_WorldRawHandle::addController(const RSC_ControllerVariant& controller) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    try {
        _world->addController(controller);
    } catch (const std::exception& failure) {
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{failure.what()});
    }
    return RS_WorldTask::makeFinished(RS_WorldTaskDataSuccess{});
}

RS_WorldTask RS_WorldRawHandle::removeController(const std::string& name) {
    std::lock_guard api_lock(_world->api_mutex);
    if (!_world->waitForLive())
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{"world is not running"});
    try {
        _world->removeController(name);
    } catch (const std::exception& failure) {
        return RS_WorldTask::makeFinished(RS_WorldTaskDataFailed{failure.what()});
    }
    return RS_WorldTask::makeFinished(RS_WorldTaskDataSuccess{});
}

RSC_ControllerVariant RS_WorldRawHandle::findController(const std::string& name) {
    if (_world->waitForLive()) return _world->findController(name);
    return {};
}

RIndex RS_WorldRawHandle::findControllerGID(const std::string& name) {
    if (_world->waitForLive()) return _world->findControllerGID(name);
    return RS_NULL_INDEX;
}

std::string RS_WorldRawHandle::findControllerName(RIndex gid) {
    if (_world->waitForLive()) return _world->findControllerName(gid);
    return "";
}

}  // namespace rise
