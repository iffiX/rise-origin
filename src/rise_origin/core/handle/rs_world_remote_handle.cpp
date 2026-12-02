// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_remote_handle.h"

#include <chrono>
#include <utility>

#include "rise_origin/utils/string/rs_format.h"

namespace rise {

RS_WorldRemoteHandle::RS_WorldRemoteHandle(std::shared_ptr<RS_WorldRemoteClient> client)
    : _client(std::move(client)), _status_receiver(_client->getStatusReceiver()) {}

/*****************************************************************
 * Handle
 *****************************************************************/
bool RS_WorldRemoteHandle::isLocal() { return false; }

bool RS_WorldRemoteHandle::isValid() { return _status_receiver->isValid(); }

/*****************************************************************
 * World info
 *****************************************************************/
std::string RS_WorldRemoteHandle::name() { return _client->getWorldName(); }

std::string RS_WorldRemoteHandle::getInfo(const std::string &info_name) {
    return _status_receiver->getInfo(info_name);
}

/*****************************************************************
 * State
 *****************************************************************/
bool RS_WorldRemoteHandle::isPending() {
    return _status_receiver->getStatus() == RSE_WORLD_PENDING;
}

bool RS_WorldRemoteHandle::isRunning() {
    return _status_receiver->getStatus() == RSE_WORLD_RUNNING;
}

bool RS_WorldRemoteHandle::isPaused() { return _status_receiver->getStatus() == RSE_WORLD_PAUSED; }

bool RS_WorldRemoteHandle::isEnd() { return isWorldEnd(_status_receiver->getStatus()); }

RS_WorldTask<void> RS_WorldRemoteHandle::pause() { return RS_WorldTask<void>(_callTask("pause")); }

RS_WorldTask<void> RS_WorldRemoteHandle::resume() {
    return RS_WorldTask<void>(_callTask("resume"));
}

RS_WorldTask<void> RS_WorldRemoteHandle::terminate() {
    try {
        return RS_WorldTask<void>(_callTask("terminate"));
    } catch (const RS_ClosedException &) {
        // A world that ended and a handle that was closed need no terminate.
        return RS_WorldTask<void>::makeFinished(RS_WorldTaskDataSuccess{});
    }
}

RSE_WorldStatus RS_WorldRemoteHandle::getStatus() { return _status_receiver->getStatus(); }

bool RS_WorldRemoteHandle::waitForRunning() { return _status_receiver->waitForRunning(); }

bool RS_WorldRemoteHandle::waitForEnd() { return _status_receiver->waitForEnd(); }

RSE_WorldStatus RS_WorldRemoteHandle::waitForStatusChange(RSE_WorldStatus last_status) {
    return _status_receiver->waitForStatusChange(last_status);
}

/*****************************************************************
 * Messages
 *****************************************************************/
RBigIndex RS_WorldRemoteHandle::getNewestMessageIndex() {
    return _client->getNewestWorldMessageIndex();
}

RBigIndex RS_WorldRemoteHandle::getOldestMessageIndex() {
    return _client->getOldestWorldMessageIndex();
}

std::vector<RS_WorldMessage> RS_WorldRemoteHandle::getMessagesMatching(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) {
    return _client->getWorldMessages(max_count, oldest_index, newest_index, level);
}

RS_WorldMessage RS_WorldRemoteHandle::waitForMessage(RSE_WorldMessageLevel level) {
    return _client->waitForWorldMessage(level);
}

RSize RS_WorldRemoteHandle::getMessageBufferSize() { return _client->getWorldMessageBufferSize(); }

void RS_WorldRemoteHandle::setMessageBufferSize(RSize max_messages) {
    _client->setWorldMessageBufferSize(max_messages);
}

/*****************************************************************
 * Modification transactions
 *****************************************************************/
void RS_WorldRemoteHandle::beginModificationTransaction() { _call("beginModificationTransaction"); }

void RS_WorldRemoteHandle::endModificationTransaction() { _call("endModificationTransaction"); }

/*****************************************************************
 * Whole world
 *****************************************************************/
RS_WorldTask<rsc::RSC_World> RS_WorldRemoteHandle::getWorld() {
    return RS_WorldTask<rsc::RSC_World>(_callTask("getWorld"));
}

RS_WorldTask<RS_WorldCharacterizationNames> RS_WorldRemoteHandle::getWorldCharacterizationNames() {
    return RS_WorldTask<RS_WorldCharacterizationNames>(_callTask("getWorldCharacterizationNames"));
}

RS_WorldTask<RS_WorldCharacterizationNames>
RS_WorldRemoteHandle::getModifiableCharacterizationNames() {
    return RS_WorldTask<RS_WorldCharacterizationNames>(
        _callTask("getModifiableCharacterizationNames")
    );
}

RS_WorldTask<RS_WorldCharacterizationNames> RS_WorldRemoteHandle::getOwnedCharacterizationNames() {
    return RS_WorldTask<RS_WorldCharacterizationNames>(_callTask("getOwnedCharacterizationNames"));
}

RS_WorldTask<std::vector<RS_WorldCharacterizationName>>
RS_WorldRemoteHandle::findDirectDependencies(const RS_WorldCharacterizationName &name) {
    RS_WorldRemoteHandleCharacterizationNameArgument argument;
    argument.name = name;
    return RS_WorldTask<std::vector<RS_WorldCharacterizationName>>(
        _callTask("findDirectDependencies", argument)
    );
}

RS_WorldTask<std::vector<RS_WorldCharacterizationName>> RS_WorldRemoteHandle::findDirectDependents(
    const RS_WorldCharacterizationName &name
) {
    RS_WorldRemoteHandleCharacterizationNameArgument argument;
    argument.name = name;
    return RS_WorldTask<std::vector<RS_WorldCharacterizationName>>(
        _callTask("findDirectDependents", argument)
    );
}

RS_WorldTask<void> RS_WorldRemoteHandle::removeWithDependents(
    const RS_WorldCharacterizationName &name
) {
    RS_WorldRemoteHandleCharacterizationNameArgument argument;
    argument.name = name;
    return RS_WorldTask<void>(_callTask("removeWithDependents", argument));
}

RS_WorldTask<void> RS_WorldRemoteHandle::setSimulation(const rsc::RSC_Simulation &simulation) {
    RS_WorldRemoteHandleRSCArgument argument;
    argument.rsc = rsc::RS_RSCArchive::toBytesAny(simulation);
    return RS_WorldTask<void>(_callTask("setSimulation", argument));
}

/*****************************************************************
 * Resource
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldRemoteHandle::addResource(const rsc::RSC_ResourceVariant &resource) {
    return _callAddTask("addResource", resource);
}

RS_WorldTask<void> RS_WorldRemoteHandle::removeResource(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<void>(_callTask("removeResource", argument));
}

RS_WorldTask<rsc::RSC_ResourceVariant> RS_WorldRemoteHandle::findResource(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<rsc::RSC_ResourceVariant>(_callTask("findResource", argument));
}

RS_WorldTask<RGid> RS_WorldRemoteHandle::findResourceGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<RGid>(_callTask("findResourceGID", argument));
}

RS_WorldTask<std::string> RS_WorldRemoteHandle::findResourceName(RGid gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return RS_WorldTask<std::string>(_callTask("findResourceName", argument));
}

/*****************************************************************
 * Essence
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldRemoteHandle::addEssence(const rsc::RSC_EssenceVariant &essence) {
    return _callAddTask("addEssence", essence);
}

RS_WorldTask<RGid> RS_WorldRemoteHandle::updateEssence(
    const std::string &name,
    const rsc::RSC_EssenceVariant &essence
) {
    RS_WorldRemoteHandleNameAndRSCArgument argument;
    argument.name = name;
    argument.rsc = rsc::RS_RSCArchive::toBytesVariant(essence);
    return RS_WorldTask<RGid>(_callTask("updateEssence", argument));
}

RS_WorldTask<void> RS_WorldRemoteHandle::removeEssence(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<void>(_callTask("removeEssence", argument));
}

RS_WorldTask<rsc::RSC_EssenceVariant> RS_WorldRemoteHandle::findEssence(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<rsc::RSC_EssenceVariant>(_callTask("findEssence", argument));
}

RS_WorldTask<RGid> RS_WorldRemoteHandle::findEssenceGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<RGid>(_callTask("findEssenceGID", argument));
}

RS_WorldTask<std::string> RS_WorldRemoteHandle::findEssenceName(RGid gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return RS_WorldTask<std::string>(_callTask("findEssenceName", argument));
}

/*****************************************************************
 * Entity
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldRemoteHandle::addEntity(const rsc::RSC_EntityVariant &entity) {
    return _callAddTask("addEntity", entity);
}

RS_WorldTask<void> RS_WorldRemoteHandle::removeEntity(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<void>(_callTask("removeEntity", argument));
}

RS_WorldTask<void> RS_WorldRemoteHandle::freezeEntity(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<void>(_callTask("freezeEntity", argument));
}

RS_WorldTask<void> RS_WorldRemoteHandle::unfreezeEntity(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<void>(_callTask("unfreezeEntity", argument));
}

RS_WorldTask<bool> RS_WorldRemoteHandle::isEntityFrozen(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<bool>(_callTask("isEntityFrozen", argument));
}

RS_WorldTask<rsc::RSC_EntityVariant> RS_WorldRemoteHandle::findEntity(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<rsc::RSC_EntityVariant>(_callTask("findEntity", argument));
}

RS_WorldTask<RGid> RS_WorldRemoteHandle::findEntityGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<RGid>(_callTask("findEntityGID", argument));
}

RS_WorldTask<std::string> RS_WorldRemoteHandle::findEntityName(RGid gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return RS_WorldTask<std::string>(_callTask("findEntityName", argument));
}

/*****************************************************************
 * Record
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldRemoteHandle::addRecord(const rsc::RSC_RecordVariant &record) {
    return _callAddTask("addRecord", record);
}

RS_WorldTask<void> RS_WorldRemoteHandle::removeRecord(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<void>(_callTask("removeRecord", argument));
}

RS_WorldTask<rsc::RSC_RecordVariant> RS_WorldRemoteHandle::findRecord(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<rsc::RSC_RecordVariant>(_callTask("findRecord", argument));
}

RS_WorldTask<RGid> RS_WorldRemoteHandle::findRecordGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<RGid>(_callTask("findRecordGID", argument));
}

RS_WorldTask<std::string> RS_WorldRemoteHandle::findRecordName(RGid gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return RS_WorldTask<std::string>(_callTask("findRecordName", argument));
}

/*****************************************************************
 * Signal
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldRemoteHandle::addSignal(const rsc::RSC_SignalVariant &signal) {
    return _callAddTask("addSignal", signal);
}

RS_WorldTask<void> RS_WorldRemoteHandle::removeSignal(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<void>(_callTask("removeSignal", argument));
}

RS_WorldTask<rsc::RSC_SignalVariant> RS_WorldRemoteHandle::findSignal(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<rsc::RSC_SignalVariant>(_callTask("findSignal", argument));
}

RS_WorldTask<RGid> RS_WorldRemoteHandle::findSignalGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<RGid>(_callTask("findSignalGID", argument));
}

RS_WorldTask<std::string> RS_WorldRemoteHandle::findSignalName(RGid gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return RS_WorldTask<std::string>(_callTask("findSignalName", argument));
}

/*****************************************************************
 * Recorder
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldRemoteHandle::addRecorder(const rsc::RSC_RecorderVariant &recorder) {
    return _callAddTask("addRecorder", recorder);
}

RS_WorldTask<void> RS_WorldRemoteHandle::removeRecorder(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<void>(_callTask("removeRecorder", argument));
}

RS_WorldTask<rsc::RSC_RecorderVariant> RS_WorldRemoteHandle::findRecorder(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<rsc::RSC_RecorderVariant>(_callTask("findRecorder", argument));
}

RS_WorldTask<RGid> RS_WorldRemoteHandle::findRecorderGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<RGid>(_callTask("findRecorderGID", argument));
}

RS_WorldTask<std::string> RS_WorldRemoteHandle::findRecorderName(RGid gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return RS_WorldTask<std::string>(_callTask("findRecorderName", argument));
}

/*****************************************************************
 * Controller
 *****************************************************************/
RS_WorldTask<RGid> RS_WorldRemoteHandle::addController(
    const rsc::RSC_ControllerVariant &controller
) {
    return _callAddTask("addController", controller);
}

RS_WorldTask<void> RS_WorldRemoteHandle::removeController(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<void>(_callTask("removeController", argument));
}

RS_WorldTask<rsc::RSC_ControllerVariant> RS_WorldRemoteHandle::findController(
    const std::string &name
) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<rsc::RSC_ControllerVariant>(_callTask("findController", argument));
}

RS_WorldTask<RGid> RS_WorldRemoteHandle::findControllerGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RS_WorldTask<RGid>(_callTask("findControllerGID", argument));
}

RS_WorldTask<std::string> RS_WorldRemoteHandle::findControllerName(RGid gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return RS_WorldTask<std::string>(_callTask("findControllerName", argument));
}

/*****************************************************************
 * Calls
 *****************************************************************/
void RS_WorldRemoteHandle::_call(const std::string &method) {
    _status_receiver->requireValid();
    RS_WorldRemoteHandleRequest request;
    request.method = method;
    RS_WorldRemoteHandleResponse response;
    _client->callHandle(request, response);
    if (response.is_ok) return;
    RS_THROW(RS_CommunicationException(
        "Handle method [{}] failed on the server: {}", method, response.error
    ));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteHandle::_callTask(const std::string &method) {
    _status_receiver->requireValid();
    RS_WorldRemoteHandleRequest request;
    request.method = method;
    return _client->callHandleTask(request);
}

}  // namespace rise
