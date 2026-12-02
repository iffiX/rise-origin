// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_local_handle.h"

#include <utility>

#include "rise_origin/core/local/rs_world_local_server.h"
#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/string/rs_format.h"

using namespace rise::rsc;

namespace rise {

RS_WorldLocalHandle::RS_WorldLocalHandle(
    std::weak_ptr<RS_WorldLocalServer> server,
    std::shared_ptr<RS_WorldStatusReceiver> status_receiver,
    std::shared_ptr<RS_WorldMessageLog> message_log,
    std::string world_name
)
    : _server(std::move(server)),
      _status_receiver(std::move(status_receiver)),
      _message_log(std::move(message_log)),
      _world_name(std::move(world_name)) {}

bool RS_WorldLocalHandle::isLocal() { return true; }

bool RS_WorldLocalHandle::isValid() { return _status_receiver->isValid(); }

std::string RS_WorldLocalHandle::name() { return _world_name; }

std::string RS_WorldLocalHandle::getInfo(const std::string &info_name) {
    return _status_receiver->getInfo(info_name);
}

bool RS_WorldLocalHandle::isPending() { return _status_receiver->getStatus() == RSE_WORLD_PENDING; }

bool RS_WorldLocalHandle::isRunning() { return _status_receiver->getStatus() == RSE_WORLD_RUNNING; }

bool RS_WorldLocalHandle::isPaused() { return _status_receiver->getStatus() == RSE_WORLD_PAUSED; }

bool RS_WorldLocalHandle::isEnd() { return isWorldEnd(_status_receiver->getStatus()); }

RS_WorldTask<void> RS_WorldLocalHandle::pause() {
    return _controlWorld(RSE_WORLD_SUPERVISOR_CONTROL_PAUSE);
}

RS_WorldTask<void> RS_WorldLocalHandle::resume() {
    return _controlWorld(RSE_WORLD_SUPERVISOR_CONTROL_RESUME);
}

RS_WorldTask<void> RS_WorldLocalHandle::terminate() {
    try {
        return _controlWorld(RSE_WORLD_SUPERVISOR_CONTROL_TERMINATE);
    } catch (const RS_ClosedException &) {
        // A world that ended and a handle that was closed need no terminate.
        return RS_WorldTask<void>::makeFinished(RS_WorldTaskDataSuccess{});
    }
}

RSE_WorldStatus RS_WorldLocalHandle::getStatus() { return _status_receiver->getStatus(); }

bool RS_WorldLocalHandle::waitForRunning() { return _status_receiver->waitForRunning(); }

bool RS_WorldLocalHandle::waitForEnd() { return _status_receiver->waitForEnd(); }

RSE_WorldStatus RS_WorldLocalHandle::waitForStatusChange(RSE_WorldStatus last_status) {
    return _status_receiver->waitForStatusChange(last_status);
}

RBigIndex RS_WorldLocalHandle::getNewestMessageIndex() {
    return _message_log->getNewestMessageIndex();
}

RBigIndex RS_WorldLocalHandle::getOldestMessageIndex() {
    return _message_log->getOldestMessageIndex();
}

std::vector<RS_WorldMessage> RS_WorldLocalHandle::getMessagesMatching(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) {
    return _message_log->getMessagesMatching(max_count, oldest_index, newest_index, level);
}

RS_WorldMessage RS_WorldLocalHandle::waitForMessage(RSE_WorldMessageLevel level) {
    return _message_log->waitForMessage(level);
}

RSize RS_WorldLocalHandle::getMessageBufferSize() { return _message_log->getMessageBufferSize(); }

void RS_WorldLocalHandle::setMessageBufferSize(RSize max_messages) {
    _message_log->setMessageBufferSize(max_messages);
}

void RS_WorldLocalHandle::beginModificationTransaction() {
    _lockServer()->beginModificationTransaction();
}

void RS_WorldLocalHandle::endModificationTransaction() {
    _lockServer()->endModificationTransaction();
}

RS_WorldTask<RSC_World> RS_WorldLocalHandle::getWorld() {
    ServerCall server = _lockServer();
    try {
        return RS_WorldTask<RSC_World>::makeFinished(
            RS_WorldTaskDataSuccess{RS_Any(server->getWorldRSC())}
        );
    } catch (const RS_InvalidAccessException &refusal) {
        return RS_WorldTask<RSC_World>::makeFinished(
            RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_NOT_PERMITTED, refusal.what()}
        );
    }
}

RS_WorldTask<RS_WorldCharacterizationNames> RS_WorldLocalHandle::getWorldCharacterizationNames() {
    return RS_WorldTask<RS_WorldCharacterizationNames>::makeFinished(
        RS_WorldTaskDataSuccess{RS_Any(_lockServer()->getWorldCharacterizationNames())}
    );
}

RS_WorldTask<RS_WorldCharacterizationNames>
RS_WorldLocalHandle::getModifiableCharacterizationNames() {
    return RS_WorldTask<RS_WorldCharacterizationNames>::makeFinished(
        RS_WorldTaskDataSuccess{RS_Any(_lockServer()->getModifiableCharacterizationNames())}
    );
}

RS_WorldTask<RS_WorldCharacterizationNames> RS_WorldLocalHandle::getOwnedCharacterizationNames() {
    return RS_WorldTask<RS_WorldCharacterizationNames>::makeFinished(
        RS_WorldTaskDataSuccess{RS_Any(_lockServer()->getOwnedCharacterizationNames())}
    );
}

RS_WorldTask<std::vector<RS_WorldCharacterizationName>> RS_WorldLocalHandle::findDirectDependencies(
    const RS_WorldCharacterizationName &name
) {
    using Task = RS_WorldTask<std::vector<RS_WorldCharacterizationName>>;
    ServerCall server = _lockServer();
    try {
        return Task::makeFinished(
            RS_WorldTaskDataSuccess{RS_Any(server->findDirectDependencies(name))}
        );
    } catch (const RS_NotFoundException &refusal) {
        return Task::makeFinished(
            RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_NOT_FOUND, refusal.what()}
        );
    } catch (const RS_InvalidAccessException &refusal) {
        return Task::makeFinished(
            RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_NOT_HELD, refusal.what()}
        );
    }
}

RS_WorldTask<std::vector<RS_WorldCharacterizationName>> RS_WorldLocalHandle::findDirectDependents(
    const RS_WorldCharacterizationName &name
) {
    using Task = RS_WorldTask<std::vector<RS_WorldCharacterizationName>>;
    ServerCall server = _lockServer();
    try {
        return Task::makeFinished(
            RS_WorldTaskDataSuccess{RS_Any(server->findDirectDependents(name))}
        );
    } catch (const RS_NotFoundException &refusal) {
        return Task::makeFinished(
            RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_NOT_FOUND, refusal.what()}
        );
    } catch (const RS_InvalidAccessException &refusal) {
        return Task::makeFinished(
            RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_NOT_HELD, refusal.what()}
        );
    }
}

RS_WorldTask<void> RS_WorldLocalHandle::removeWithDependents(
    const RS_WorldCharacterizationName &name
) {
    ServerCall server = _lockServer();
    try {
        return RS_WorldTask<void>(server->removeWithDependents(name));
    } catch (const RS_NotFoundException &refusal) {
        return RS_WorldTask<void>::makeFinished(
            RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_NOT_FOUND, refusal.what()}
        );
    } catch (const RS_InvalidAccessException &refusal) {
        return RS_WorldTask<void>::makeFinished(
            RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_NOT_HELD, refusal.what()}
        );
    }
}

RS_WorldTask<void> RS_WorldLocalHandle::setSimulation(const RSC_Simulation &simulation) {
    return RS_WorldTask<void>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_SET_SIMULATION, RS_Any(simulation))
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::addResource(const RSC_ResourceVariant &resource) {
    return RS_WorldTask<RGid>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_RESOURCE, RS_Any(resource))
    );
}

RS_WorldTask<void> RS_WorldLocalHandle::removeResource(const std::string &name) {
    return RS_WorldTask<void>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_RESOURCE, RS_Any(name))
    );
}

RS_WorldTask<RSC_ResourceVariant> RS_WorldLocalHandle::findResource(const std::string &name) {
    return RS_WorldTask<RSC_ResourceVariant>::makeFinished(
        _findCharacterization({RSE_WORLD_RSC_RESOURCE, name})
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::findResourceGID(const std::string &name) {
    return RS_WorldTask<RGid>::makeFinished(
        _findCharacterizationGID({RSE_WORLD_RSC_RESOURCE, name})
    );
}

RS_WorldTask<std::string> RS_WorldLocalHandle::findResourceName(RGid gid) {
    return RS_WorldTask<std::string>::makeFinished(
        _findCharacterizationName(RSE_WORLD_RSC_RESOURCE, gid)
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::addEssence(const RSC_EssenceVariant &essence) {
    return RS_WorldTask<RGid>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_ESSENCE, RS_Any(essence))
    );
}

RS_WorldTask<RGid>
RS_WorldLocalHandle::updateEssence(const std::string &name, const RSC_EssenceVariant &essence) {
    return RS_WorldTask<RGid>(_lockServer()->queueCommand(
        RSE_WORLD_COMMAND_UPDATE_ESSENCE, RS_Any(std::make_pair(name, essence))
    ));
}

RS_WorldTask<void> RS_WorldLocalHandle::removeEssence(const std::string &name) {
    return RS_WorldTask<void>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_ESSENCE, RS_Any(name))
    );
}

RS_WorldTask<RSC_EssenceVariant> RS_WorldLocalHandle::findEssence(const std::string &name) {
    return RS_WorldTask<RSC_EssenceVariant>::makeFinished(
        _findCharacterization({RSE_WORLD_RSC_ESSENCE, name})
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::findEssenceGID(const std::string &name) {
    return RS_WorldTask<RGid>::makeFinished(
        _findCharacterizationGID({RSE_WORLD_RSC_ESSENCE, name})
    );
}

RS_WorldTask<std::string> RS_WorldLocalHandle::findEssenceName(RGid gid) {
    return RS_WorldTask<std::string>::makeFinished(
        _findCharacterizationName(RSE_WORLD_RSC_ESSENCE, gid)
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::addEntity(const RSC_EntityVariant &entity) {
    return RS_WorldTask<RGid>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_ENTITY, RS_Any(entity))
    );
}

RS_WorldTask<void> RS_WorldLocalHandle::removeEntity(const std::string &name) {
    return RS_WorldTask<void>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_ENTITY, RS_Any(name))
    );
}

RS_WorldTask<void> RS_WorldLocalHandle::freezeEntity(const std::string &name) {
    return RS_WorldTask<void>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_FREEZE_ENTITY, RS_Any(name))
    );
}

RS_WorldTask<void> RS_WorldLocalHandle::unfreezeEntity(const std::string &name) {
    return RS_WorldTask<void>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_UNFREEZE_ENTITY, RS_Any(name))
    );
}

RS_WorldTask<bool> RS_WorldLocalHandle::isEntityFrozen(const std::string &name) {
    ServerCall server = _lockServer();
    if (server->findCharacterizationGID({RSE_WORLD_RSC_ENTITY, name}) == RS_NULL_GID) {
        return RS_WorldTask<bool>::makeFinished(
            RS_WorldTaskDataFailed{
                RSE_WORLD_TASK_FAIL_NOT_FOUND, format("Name [{}] not found", name)
            }
        );
    }
    return RS_WorldTask<bool>::makeFinished(
        RS_WorldTaskDataSuccess{RS_Any(server->isEntityFrozen(name))}
    );
}

RS_WorldTask<RSC_EntityVariant> RS_WorldLocalHandle::findEntity(const std::string &name) {
    return RS_WorldTask<RSC_EntityVariant>::makeFinished(
        _findCharacterization({RSE_WORLD_RSC_ENTITY, name})
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::findEntityGID(const std::string &name) {
    return RS_WorldTask<RGid>::makeFinished(_findCharacterizationGID({RSE_WORLD_RSC_ENTITY, name}));
}

RS_WorldTask<std::string> RS_WorldLocalHandle::findEntityName(RGid gid) {
    return RS_WorldTask<std::string>::makeFinished(
        _findCharacterizationName(RSE_WORLD_RSC_ENTITY, gid)
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::addRecord(const RSC_RecordVariant &record) {
    return RS_WorldTask<RGid>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_RECORD, RS_Any(record))
    );
}

RS_WorldTask<void> RS_WorldLocalHandle::removeRecord(const std::string &name) {
    return RS_WorldTask<void>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_RECORD, RS_Any(name))
    );
}

RS_WorldTask<RSC_RecordVariant> RS_WorldLocalHandle::findRecord(const std::string &name) {
    return RS_WorldTask<RSC_RecordVariant>::makeFinished(
        _findCharacterization({RSE_WORLD_RSC_RECORD, name})
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::findRecordGID(const std::string &name) {
    return RS_WorldTask<RGid>::makeFinished(_findCharacterizationGID({RSE_WORLD_RSC_RECORD, name}));
}

RS_WorldTask<std::string> RS_WorldLocalHandle::findRecordName(RGid gid) {
    return RS_WorldTask<std::string>::makeFinished(
        _findCharacterizationName(RSE_WORLD_RSC_RECORD, gid)
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::addSignal(const RSC_SignalVariant &signal) {
    return RS_WorldTask<RGid>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_SIGNAL, RS_Any(signal))
    );
}

RS_WorldTask<void> RS_WorldLocalHandle::removeSignal(const std::string &name) {
    return RS_WorldTask<void>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_SIGNAL, RS_Any(name))
    );
}

RS_WorldTask<RSC_SignalVariant> RS_WorldLocalHandle::findSignal(const std::string &name) {
    return RS_WorldTask<RSC_SignalVariant>::makeFinished(
        _findCharacterization({RSE_WORLD_RSC_SIGNAL, name})
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::findSignalGID(const std::string &name) {
    return RS_WorldTask<RGid>::makeFinished(_findCharacterizationGID({RSE_WORLD_RSC_SIGNAL, name}));
}

RS_WorldTask<std::string> RS_WorldLocalHandle::findSignalName(RGid gid) {
    return RS_WorldTask<std::string>::makeFinished(
        _findCharacterizationName(RSE_WORLD_RSC_SIGNAL, gid)
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::addRecorder(const RSC_RecorderVariant &recorder) {
    return RS_WorldTask<RGid>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_RECORDER, RS_Any(recorder))
    );
}

RS_WorldTask<void> RS_WorldLocalHandle::removeRecorder(const std::string &name) {
    return RS_WorldTask<void>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_RECORDER, RS_Any(name))
    );
}

RS_WorldTask<RSC_RecorderVariant> RS_WorldLocalHandle::findRecorder(const std::string &name) {
    return RS_WorldTask<RSC_RecorderVariant>::makeFinished(
        _findCharacterization({RSE_WORLD_RSC_RECORDER, name})
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::findRecorderGID(const std::string &name) {
    return RS_WorldTask<RGid>::makeFinished(
        _findCharacterizationGID({RSE_WORLD_RSC_RECORDER, name})
    );
}

RS_WorldTask<std::string> RS_WorldLocalHandle::findRecorderName(RGid gid) {
    return RS_WorldTask<std::string>::makeFinished(
        _findCharacterizationName(RSE_WORLD_RSC_RECORDER, gid)
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::addController(const RSC_ControllerVariant &controller) {
    return RS_WorldTask<RGid>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_ADD_CONTROLLER, RS_Any(controller))
    );
}

RS_WorldTask<void> RS_WorldLocalHandle::removeController(const std::string &name) {
    return RS_WorldTask<void>(
        _lockServer()->queueCommand(RSE_WORLD_COMMAND_REMOVE_CONTROLLER, RS_Any(name))
    );
}

RS_WorldTask<RSC_ControllerVariant> RS_WorldLocalHandle::findController(const std::string &name) {
    return RS_WorldTask<RSC_ControllerVariant>::makeFinished(
        _findCharacterization({RSE_WORLD_RSC_CONTROLLER, name})
    );
}

RS_WorldTask<RGid> RS_WorldLocalHandle::findControllerGID(const std::string &name) {
    return RS_WorldTask<RGid>::makeFinished(
        _findCharacterizationGID({RSE_WORLD_RSC_CONTROLLER, name})
    );
}

RS_WorldTask<std::string> RS_WorldLocalHandle::findControllerName(RGid gid) {
    return RS_WorldTask<std::string>::makeFinished(
        _findCharacterizationName(RSE_WORLD_RSC_CONTROLLER, gid)
    );
}

RS_WorldLocalHandle::ServerCall::ServerCall(
    std::shared_ptr<RS_WorldLocalServer> server,
    std::shared_ptr<RS_WorldStatusReceiver> status_receiver
)
    : _server(std::move(server)), _status_receiver(std::move(status_receiver)) {}

RS_WorldLocalHandle::ServerCall::~ServerCall() { _status_receiver->endCall(); }

RS_WorldLocalServer *RS_WorldLocalHandle::ServerCall::operator->() const { return _server.get(); }

RS_WorldLocalHandle::ServerCall RS_WorldLocalHandle::_lockServer() {
    _status_receiver->beginCall();
    std::shared_ptr<RS_WorldLocalServer> server = _server.lock();
    if (!server) {
        _status_receiver->endCall();
        RS_THROW(RS_ClosedException("The world has ended"));
    }
    return ServerCall(std::move(server), _status_receiver);
}

RS_WorldTask<void> RS_WorldLocalHandle::_controlWorld(RSE_WorldSupervisorControlType control_type) {
    ServerCall server = _lockServer();
    try {
        server->controlWorld(control_type);
        return RS_WorldTask<void>::makeFinished(RS_WorldTaskDataSuccess{});
    } catch (const RS_InvalidAccessException &refusal) {
        return RS_WorldTask<void>::makeFinished(
            RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_NOT_PERMITTED, refusal.what()}
        );
    }
}

RS_WorldTaskData RS_WorldLocalHandle::_findCharacterization(
    const RS_WorldCharacterizationName &name
) {
    ServerCall server = _lockServer();
    try {
        return RS_WorldTaskDataSuccess{server->findCharacterization(name)};
    } catch (const RS_NotFoundException &refusal) {
        return RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_NOT_FOUND, refusal.what()};
    }
}

RS_WorldTaskData RS_WorldLocalHandle::_findCharacterizationGID(
    const RS_WorldCharacterizationName &name
) {
    const RGid gid = _lockServer()->findCharacterizationGID(name);
    if (gid == RS_NULL_GID) {
        return RS_WorldTaskDataFailed{
            RSE_WORLD_TASK_FAIL_NOT_FOUND, format("Name [{}] not found", name.name)
        };
    }
    return RS_WorldTaskDataSuccess{RS_Any(gid)};
}

RS_WorldTaskData
RS_WorldLocalHandle::_findCharacterizationName(RSE_WorldRSCType rsc_type, RGid gid) {
    std::string name = _lockServer()->findCharacterizationName(rsc_type, gid);
    if (name.empty()) {
        return RS_WorldTaskDataFailed{
            RSE_WORLD_TASK_FAIL_NOT_FOUND, format("Gid [{}] not found", gid)
        };
    }
    return RS_WorldTaskDataSuccess{RS_Any(std::move(name))};
}

}  // namespace rise
