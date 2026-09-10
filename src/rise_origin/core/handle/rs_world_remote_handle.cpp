// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_remote_handle.h"

#include <chrono>
#include <utility>

#include "rise_origin/utils/string/rs_format.h"

namespace rise {

RS_WorldRemoteHandle::RS_WorldRemoteHandle(std::shared_ptr<RS_WorldRemoteClient> client)
    : _client(std::move(client)) {}

/*****************************************************************
 * Identity
 *****************************************************************/
std::string RS_WorldRemoteHandle::name() {
    return _getResult<RS_WorldRemoteHandleStringResult>(_call("name")).value;
}

/*****************************************************************
 * Info
 *****************************************************************/
std::string RS_WorldRemoteHandle::getInfo(const std::string &info_name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = info_name;
    return _getResult<RS_WorldRemoteHandleStringResult>(_call("getInfo", argument)).value;
}

bool RS_WorldRemoteHandle::isLocal() { return false; }

/*****************************************************************
 * State
 *****************************************************************/
bool RS_WorldRemoteHandle::isPending() {
    RSE_WorldStatus status = _client->getWorldStatus();
    return status == RSE_WORLD_UNINITIALIZED || status == RSE_WORLD_INITIALIZING;
}

bool RS_WorldRemoteHandle::isRunning() { return _client->getWorldStatus() == RSE_WORLD_RUNNING; }

bool RS_WorldRemoteHandle::isPaused() { return _client->getWorldStatus() == RSE_WORLD_PAUSED; }

bool RS_WorldRemoteHandle::isEnd() { return isWorldEnd(_client->getWorldStatus()); }

void RS_WorldRemoteHandle::pause() { _call("pause"); }

void RS_WorldRemoteHandle::resume() { _call("resume"); }

void RS_WorldRemoteHandle::terminate() { _call("terminate"); }

RSE_WorldStatus RS_WorldRemoteHandle::getStatus() { return _client->getWorldStatus(); }

bool RS_WorldRemoteHandle::waitForRunning() {
    RSE_WorldStatus status = _client->getWorldStatus();
    while (status != RSE_WORLD_RUNNING && !isWorldEnd(status) && _client->isConnected()) {
        status = _client->waitForWorldStatusChange(status);
    }
    return status == RSE_WORLD_RUNNING;
}

void RS_WorldRemoteHandle::waitForEnd() {
    RSE_WorldStatus status = _client->getWorldStatus();
    while (!isWorldEnd(status) && _client->isConnected()) {
        status = _client->waitForWorldStatusChange(status);
    }
}

RSE_WorldStatus RS_WorldRemoteHandle::waitForStatusChange(RSE_WorldStatus last_status) {
    return _client->waitForWorldStatusChange(last_status);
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
 * Root
 *****************************************************************/
rsc::RSC_World RS_WorldRemoteHandle::getWorld() {
    RS_WorldRemoteHandleRSCResult result =
        _getResult<RS_WorldRemoteHandleRSCResult>(_call("getWorld"));
    return rsc::RS_RSCArchive::fromBytes<rsc::RSC_World>(result.rsc.toView());
}

RS_WorldCharacterizationNames RS_WorldRemoteHandle::getWorldCharacterizationNames() {
    return _getResult<RS_WorldCharacterizationNames>(_call("getWorldCharacterizationNames"));
}

RS_WorldCharacterizationNames RS_WorldRemoteHandle::getModifiableCharacterizationNames() {
    return _getResult<RS_WorldCharacterizationNames>(_call("getModifiableCharacterizationNames"));
}

RS_WorldCharacterizationNames RS_WorldRemoteHandle::getOwnedCharacterizationNames() {
    return _getResult<RS_WorldCharacterizationNames>(_call("getOwnedCharacterizationNames"));
}

std::vector<RS_WorldCharacterizationName> RS_WorldRemoteHandle::findDirectDependencies(
    const RS_WorldCharacterizationName &name
) {
    RS_WorldRemoteHandleCharacterizationNameArgument argument;
    argument.name = name;
    return _getResult<RS_WorldRemoteHandleCharacterizationNameListResult>(
               _call("findDirectDependencies", argument)
    )
        .names;
}

std::vector<RS_WorldCharacterizationName> RS_WorldRemoteHandle::findDirectDependents(
    const RS_WorldCharacterizationName &name
) {
    RS_WorldRemoteHandleCharacterizationNameArgument argument;
    argument.name = name;
    return _getResult<RS_WorldRemoteHandleCharacterizationNameListResult>(
               _call("findDirectDependents", argument)
    )
        .names;
}

RS_WorldTask RS_WorldRemoteHandle::removeWithDependents(const RS_WorldCharacterizationName &name) {
    RS_WorldRemoteHandleCharacterizationNameArgument argument;
    argument.name = name;
    return _callTask("removeWithDependents", argument);
}

RS_WorldTask RS_WorldRemoteHandle::setSimulation(const rsc::RSC_Simulation &simulation) {
    RS_WorldRemoteHandleRSCArgument argument;
    argument.rsc = rsc::RS_RSCArchive::toBytesAny(simulation);
    return _callTask("setSimulation", argument);
}

/*****************************************************************
 * Resource
 *****************************************************************/
RS_WorldTask RS_WorldRemoteHandle::addResource(const rsc::RSC_ResourceVariant &resource) {
    return _callAddTask("addResource", resource);
}

RS_WorldTask RS_WorldRemoteHandle::removeResource(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return _callTask("removeResource", argument);
}

rsc::RSC_ResourceVariant RS_WorldRemoteHandle::findResource(const std::string &name) {
    return _callFind<rsc::RSC_ResourceVariant>("findResource", name);
}

RIndex RS_WorldRemoteHandle::findResourceGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RIndex(
        _getResult<RS_WorldRemoteHandleIndexResult>(_call("findResourceGID", argument)).value
    );
}

std::string RS_WorldRemoteHandle::findResourceName(RIndex gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return _getResult<RS_WorldRemoteHandleStringResult>(_call("findResourceName", argument)).value;
}

/*****************************************************************
 * Essence
 *****************************************************************/
RS_WorldTask RS_WorldRemoteHandle::addEssence(const rsc::RSC_EssenceVariant &essence) {
    return _callAddTask("addEssence", essence);
}

RS_WorldTask RS_WorldRemoteHandle::updateEssence(
    const std::string &name,
    const rsc::RSC_EssenceVariant &essence
) {
    RS_WorldRemoteHandleNameAndRSCArgument argument;
    argument.name = name;
    argument.rsc = rsc::RS_RSCArchive::toBytesVariant(essence);
    return _callTask("updateEssence", argument);
}

RS_WorldTask RS_WorldRemoteHandle::removeEssence(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return _callTask("removeEssence", argument);
}

rsc::RSC_EssenceVariant RS_WorldRemoteHandle::findEssence(const std::string &name) {
    return _callFind<rsc::RSC_EssenceVariant>("findEssence", name);
}

RIndex RS_WorldRemoteHandle::findEssenceGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RIndex(
        _getResult<RS_WorldRemoteHandleIndexResult>(_call("findEssenceGID", argument)).value
    );
}

std::string RS_WorldRemoteHandle::findEssenceName(RIndex gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return _getResult<RS_WorldRemoteHandleStringResult>(_call("findEssenceName", argument)).value;
}

/*****************************************************************
 * Entity
 *****************************************************************/
RS_WorldTask RS_WorldRemoteHandle::addEntity(const rsc::RSC_EntityVariant &entity) {
    return _callAddTask("addEntity", entity);
}

RS_WorldTask RS_WorldRemoteHandle::removeEntity(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return _callTask("removeEntity", argument);
}

RS_WorldTask RS_WorldRemoteHandle::freezeEntity(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return _callTask("freezeEntity", argument);
}

RS_WorldTask RS_WorldRemoteHandle::unfreezeEntity(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return _callTask("unfreezeEntity", argument);
}

bool RS_WorldRemoteHandle::isEntityFrozen(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return _getResult<RS_WorldRemoteHandleBoolResult>(_call("isEntityFrozen", argument)).value;
}

rsc::RSC_EntityVariant RS_WorldRemoteHandle::findEntity(const std::string &name) {
    return _callFind<rsc::RSC_EntityVariant>("findEntity", name);
}

RIndex RS_WorldRemoteHandle::findEntityGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RIndex(
        _getResult<RS_WorldRemoteHandleIndexResult>(_call("findEntityGID", argument)).value
    );
}

std::string RS_WorldRemoteHandle::findEntityName(RIndex gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return _getResult<RS_WorldRemoteHandleStringResult>(_call("findEntityName", argument)).value;
}

/*****************************************************************
 * Record
 *****************************************************************/
RS_WorldTask RS_WorldRemoteHandle::addRecord(const rsc::RSC_RecordVariant &record) {
    return _callAddTask("addRecord", record);
}

RS_WorldTask RS_WorldRemoteHandle::removeRecord(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return _callTask("removeRecord", argument);
}

rsc::RSC_RecordVariant RS_WorldRemoteHandle::findRecord(const std::string &name) {
    return _callFind<rsc::RSC_RecordVariant>("findRecord", name);
}

RIndex RS_WorldRemoteHandle::findRecordGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RIndex(
        _getResult<RS_WorldRemoteHandleIndexResult>(_call("findRecordGID", argument)).value
    );
}

std::string RS_WorldRemoteHandle::findRecordName(RIndex gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return _getResult<RS_WorldRemoteHandleStringResult>(_call("findRecordName", argument)).value;
}

/*****************************************************************
 * Signal
 *****************************************************************/
RS_WorldTask RS_WorldRemoteHandle::addSignal(const rsc::RSC_SignalVariant &signal) {
    return _callAddTask("addSignal", signal);
}

RS_WorldTask RS_WorldRemoteHandle::removeSignal(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return _callTask("removeSignal", argument);
}

rsc::RSC_SignalVariant RS_WorldRemoteHandle::findSignal(const std::string &name) {
    return _callFind<rsc::RSC_SignalVariant>("findSignal", name);
}

RIndex RS_WorldRemoteHandle::findSignalGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RIndex(
        _getResult<RS_WorldRemoteHandleIndexResult>(_call("findSignalGID", argument)).value
    );
}

std::string RS_WorldRemoteHandle::findSignalName(RIndex gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return _getResult<RS_WorldRemoteHandleStringResult>(_call("findSignalName", argument)).value;
}

/*****************************************************************
 * Recorder
 *****************************************************************/
RS_WorldTask RS_WorldRemoteHandle::addRecorder(const rsc::RSC_RecorderVariant &recorder) {
    return _callAddTask("addRecorder", recorder);
}

RS_WorldTask RS_WorldRemoteHandle::removeRecorder(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return _callTask("removeRecorder", argument);
}

rsc::RSC_RecorderVariant RS_WorldRemoteHandle::findRecorder(const std::string &name) {
    return _callFind<rsc::RSC_RecorderVariant>("findRecorder", name);
}

RIndex RS_WorldRemoteHandle::findRecorderGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RIndex(
        _getResult<RS_WorldRemoteHandleIndexResult>(_call("findRecorderGID", argument)).value
    );
}

std::string RS_WorldRemoteHandle::findRecorderName(RIndex gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return _getResult<RS_WorldRemoteHandleStringResult>(_call("findRecorderName", argument)).value;
}

/*****************************************************************
 * Controller
 *****************************************************************/
RS_WorldTask RS_WorldRemoteHandle::addController(const rsc::RSC_ControllerVariant &controller) {
    return _callAddTask("addController", controller);
}

RS_WorldTask RS_WorldRemoteHandle::removeController(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return _callTask("removeController", argument);
}

rsc::RSC_ControllerVariant RS_WorldRemoteHandle::findController(const std::string &name) {
    return _callFind<rsc::RSC_ControllerVariant>("findController", name);
}

RIndex RS_WorldRemoteHandle::findControllerGID(const std::string &name) {
    RS_WorldRemoteHandleNameArgument argument;
    argument.name = name;
    return RIndex(
        _getResult<RS_WorldRemoteHandleIndexResult>(_call("findControllerGID", argument)).value
    );
}

std::string RS_WorldRemoteHandle::findControllerName(RIndex gid) {
    RS_WorldRemoteHandleGidArgument argument;
    argument.gid = gid;
    return _getResult<RS_WorldRemoteHandleStringResult>(_call("findControllerName", argument))
        .value;
}

/*****************************************************************
 * Calls
 *****************************************************************/
RS_Bytes RS_WorldRemoteHandle::_call(const std::string &method) {
    RS_WorldRemoteHandleRequest request;
    request.method = method;
    return _call(request);
}

RS_WorldTask RS_WorldRemoteHandle::_callTask(const std::string &method) {
    RS_WorldRemoteHandleRequest request;
    request.method = method;
    return _client->callHandleTask(request);
}

RS_Bytes RS_WorldRemoteHandle::_call(const RS_WorldRemoteHandleRequest &request) {
    RS_WorldRemoteHandleResponse response;
    _client->callHandle(request, response);
    if (!response.is_ok) _rethrowHandleException(request.method, response);
    return response.result;
}

void RS_WorldRemoteHandle::_rethrowHandleException(
    const std::string &method,
    const RS_WorldRemoteHandleResponse &response
) {
    const std::string &kind = response.error_kind;
    if (kind == "RS_NotFoundException") RS_THROW(RS_NotFoundException(response.error));
    if (kind == "RS_DuplicateException") RS_THROW(RS_DuplicateException(response.error));
    if (kind == "RS_InvalidAccessException") RS_THROW(RS_InvalidAccessException(response.error));
    if (kind == "RS_InvalidCharacterizationException")
        RS_THROW(RS_InvalidCharacterizationException(response.error));
    if (kind == "RS_InvalidArgumentException")
        RS_THROW(RS_InvalidArgumentException(response.error));
    if (kind == "RS_InvalidOperationException")
        RS_THROW(RS_InvalidOperationException(response.error));
    if (kind == "RS_NotSupportedException") RS_THROW(RS_NotSupportedException(response.error));
    if (kind == "RS_SerializationException") RS_THROW(RS_SerializationException(response.error));
    if (kind == "RS_ExecutionException") RS_THROW(RS_ExecutionException(response.error));
    RS_THROW(RS_CommunicationException(
        "Handle method [{}] failed on the server: {}", method, response.error
    ));
}

}  // namespace rise
