// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_remote_server_session.h"

#include <chrono>
#include <cstring>

#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/string/rs_format.h"
#include "rs_world_remote_server.h"

using namespace rise::rsc;

namespace rise {

RS_WorldRemoteServerSession::RS_WorldRemoteServerSession(
    RBigIndex id,
    const rsc::RSC_SimulationRemote &config,
    RS_MemoryProvider *host_provider,
    RS_WorldRemoteServer *server
)
    : _id(id),
      _host_provider(host_provider),
      _server(server),
      _codec(config.codec, host_provider) {}

void RS_WorldRemoteServerSession::init() {
    if (logging::get("root")) {
        _logger = logging::get("root")->clone(format("world remote session {}", _id));
    }
    for (Pack &pack : _send_packs) pack.memory = RS_NdMemory<RByte>(0, _host_provider);
    for (Pack &pack : _recv_packs) pack.memory = RS_NdMemory<RByte>(0, _host_provider);
}

void RS_WorldRemoteServerSession::start(
    const std::string &user_name,
    const std::string &password,
    RS_WorldModuleWeakReference<RS_WorldSupervisor> supervisor
) {
    _supervisor = std::move(supervisor);
    _user_name = user_name;
    RS_WorldUserAdmission admission = RS_MODULE_SYNC(
        _supervisor, admitUser, user_name, password, RSE_WORLD_SERVER_REMOTE, _server->getServerId()
    );
    if (!admission.is_admitted) {
        _supervisor.reset();
        RS_THROW(RS_InvalidAccessException(admission.reason));
    }
    _user_type = admission.user_type;
    deliverMessages(admission.messages);
    deliverWorldStatus(admission.world_status, admission.status_info);
    deliverWorldInfo(admission.info);
    _is_connected = true;
}

void RS_WorldRemoteServerSession::stop() {
    _message_log.close();
    _is_connected = false;

    // The step sleeps under this lock, so it is taken before the wake to make sure the step is
    // either already waiting or has not read the flag yet.
    std::lock_guard lock(_buffer_mutex);
    _buffer_ready_cv.notify_all();
}

void RS_WorldRemoteServerSession::free() {
    // A task encodes into the buffers this gives up, so they stay until it is done.
    {
        std::unique_lock lock(_buffer_mutex);
        _buffer_ready_cv.wait(lock, [this] { return _running_buffer_operation_num == 0; });

        for (Pack &pack : _send_packs) {
            pack.memory = RS_NdMemory<RByte>();
            pack.state = PackState::FREE;
        }
        for (Pack &pack : _recv_packs) {
            pack.memory = RS_NdMemory<RByte>();
            pack.state = PackState::FREE;
        }
    }

    {
        std::lock_guard lock(_transaction_mutex);
        _is_transaction_open = false;
        _transaction_requests.clear();
        _transaction_rsc_names.clear();
    }

    _closePendingPromises();
    if (!_user_name.empty()) {
        try {
            RS_MODULE_SYNC(_supervisor, releaseUser, _user_name);
        } catch (const RS_CommunicationException &) {
        }
    }
    _supervisor.reset();
}

bool RS_WorldRemoteServerSession::isConnected() const { return _is_connected; }

RBigIndex RS_WorldRemoteServerSession::getId() const { return _id; }

const std::string &RS_WorldRemoteServerSession::getUserName() const { return _user_name; }

RSE_WorldUserType RS_WorldRemoteServerSession::getUserType() const { return _user_type; }

std::string RS_WorldRemoteServerSession::name() {
    return RS_MODULE_SYNC(_supervisor, getWorldName, _user_name);
}

RSE_WorldStatus RS_WorldRemoteServerSession::getStatus() {
    std::lock_guard lock(_world_status_mutex);
    return _world_status;
}

std::unordered_map<std::string, std::string> RS_WorldRemoteServerSession::getWorldInfo() {
    std::lock_guard lock(_world_status_mutex);
    return _world_info;
}

void RS_WorldRemoteServerSession::pause() {
    RS_MODULE_SYNC(_supervisor, controlWorld, _user_name, RSE_WORLD_SUPERVISOR_CONTROL_PAUSE);
}

void RS_WorldRemoteServerSession::resume() {
    RS_MODULE_SYNC(_supervisor, controlWorld, _user_name, RSE_WORLD_SUPERVISOR_CONTROL_RESUME);
}

void RS_WorldRemoteServerSession::terminate() {
    RS_MODULE_SYNC(_supervisor, controlWorld, _user_name, RSE_WORLD_SUPERVISOR_CONTROL_TERMINATE);
}

RSC_World RS_WorldRemoteServerSession::getWorld() {
    return RS_MODULE_SYNC(_supervisor, getWorldRSC, _user_name);
}

RS_WorldCharacterizationNames RS_WorldRemoteServerSession::getWorldCharacterizationNames() {
    return RS_MODULE_SYNC(_supervisor, getWorldCharacterizationNames, _user_name);
}

RS_WorldCharacterizationNames RS_WorldRemoteServerSession::getModifiableCharacterizationNames() {
    return RS_MODULE_SYNC(_supervisor, getModifiableCharacterizationNames, _user_name);
}

RS_WorldCharacterizationNames RS_WorldRemoteServerSession::getOwnedCharacterizationNames() {
    return RS_MODULE_SYNC(_supervisor, getOwnedCharacterizationNames, _user_name);
}

std::vector<RS_WorldCharacterizationName> RS_WorldRemoteServerSession::findDirectDependencies(
    const RS_WorldCharacterizationName &name
) {
    return RS_MODULE_SYNC(_supervisor, findDirectDependencies, _user_name, name);
}

std::vector<RS_WorldCharacterizationName> RS_WorldRemoteServerSession::findDirectDependents(
    const RS_WorldCharacterizationName &name
) {
    return RS_MODULE_SYNC(_supervisor, findDirectDependents, _user_name, name);
}

bool RS_WorldRemoteServerSession::isEntityFrozen(const std::string &name) {
    return RS_MODULE_SYNC(_supervisor, isEntityFrozen, _user_name, name);
}

RSC_ResourceVariant RS_WorldRemoteServerSession::findResource(const std::string &name) {
    RS_Any found = _findCharacterization(RSE_WORLD_RSC_RESOURCE, name);
    return found ? found.as<RSC_ResourceVariant>() : RSC_ResourceVariant();
}

RSC_EssenceVariant RS_WorldRemoteServerSession::findEssence(const std::string &name) {
    RS_Any found = _findCharacterization(RSE_WORLD_RSC_ESSENCE, name);
    return found ? found.as<RSC_EssenceVariant>() : RSC_EssenceVariant();
}

RSC_EntityVariant RS_WorldRemoteServerSession::findEntity(const std::string &name) {
    RS_Any found = _findCharacterization(RSE_WORLD_RSC_ENTITY, name);
    return found ? found.as<RSC_EntityVariant>() : RSC_EntityVariant();
}

RSC_RecordVariant RS_WorldRemoteServerSession::findRecord(const std::string &name) {
    RS_Any found = _findCharacterization(RSE_WORLD_RSC_RECORD, name);
    return found ? found.as<RSC_RecordVariant>() : RSC_RecordVariant();
}

RSC_SignalVariant RS_WorldRemoteServerSession::findSignal(const std::string &name) {
    RS_Any found = _findCharacterization(RSE_WORLD_RSC_SIGNAL, name);
    return found ? found.as<RSC_SignalVariant>() : RSC_SignalVariant();
}

RSC_RecorderVariant RS_WorldRemoteServerSession::findRecorder(const std::string &name) {
    RS_Any found = _findCharacterization(RSE_WORLD_RSC_RECORDER, name);
    return found ? found.as<RSC_RecorderVariant>() : RSC_RecorderVariant();
}

RSC_ControllerVariant RS_WorldRemoteServerSession::findController(const std::string &name) {
    RS_Any found = _findCharacterization(RSE_WORLD_RSC_CONTROLLER, name);
    return found ? found.as<RSC_ControllerVariant>() : RSC_ControllerVariant();
}

RGid RS_WorldRemoteServerSession::findResourceGID(const std::string &name) {
    return _findCharacterizationGID(RSE_WORLD_RSC_RESOURCE, name);
}

RGid RS_WorldRemoteServerSession::findEssenceGID(const std::string &name) {
    return _findCharacterizationGID(RSE_WORLD_RSC_ESSENCE, name);
}

RGid RS_WorldRemoteServerSession::findEntityGID(const std::string &name) {
    return _findCharacterizationGID(RSE_WORLD_RSC_ENTITY, name);
}

RGid RS_WorldRemoteServerSession::findRecordGID(const std::string &name) {
    return _findCharacterizationGID(RSE_WORLD_RSC_RECORD, name);
}

RGid RS_WorldRemoteServerSession::findSignalGID(const std::string &name) {
    return _findCharacterizationGID(RSE_WORLD_RSC_SIGNAL, name);
}

RGid RS_WorldRemoteServerSession::findRecorderGID(const std::string &name) {
    return _findCharacterizationGID(RSE_WORLD_RSC_RECORDER, name);
}

RGid RS_WorldRemoteServerSession::findControllerGID(const std::string &name) {
    return _findCharacterizationGID(RSE_WORLD_RSC_CONTROLLER, name);
}

std::string RS_WorldRemoteServerSession::findResourceName(RGid gid) {
    return _findCharacterizationName(RSE_WORLD_RSC_RESOURCE, gid);
}

std::string RS_WorldRemoteServerSession::findEssenceName(RGid gid) {
    return _findCharacterizationName(RSE_WORLD_RSC_ESSENCE, gid);
}

std::string RS_WorldRemoteServerSession::findEntityName(RGid gid) {
    return _findCharacterizationName(RSE_WORLD_RSC_ENTITY, gid);
}

std::string RS_WorldRemoteServerSession::findRecordName(RGid gid) {
    return _findCharacterizationName(RSE_WORLD_RSC_RECORD, gid);
}

std::string RS_WorldRemoteServerSession::findSignalName(RGid gid) {
    return _findCharacterizationName(RSE_WORLD_RSC_SIGNAL, gid);
}

std::string RS_WorldRemoteServerSession::findRecorderName(RGid gid) {
    return _findCharacterizationName(RSE_WORLD_RSC_RECORDER, gid);
}

std::string RS_WorldRemoteServerSession::findControllerName(RGid gid) {
    return _findCharacterizationName(RSE_WORLD_RSC_CONTROLLER, gid);
}

void RS_WorldRemoteServerSession::beginModificationTransaction() {
    // Released by endModificationTransaction(), so the transaction stays one thread's.
    _open_transaction_mutex.lock();
    if (!_open_transaction) {
        _open_transaction = std::make_unique<RS_WorldTransaction>(_createTransaction());
    }
}

void RS_WorldRemoteServerSession::endModificationTransaction() {
    if (_open_transaction) {
        RS_WorldTransaction transaction = std::move(*_open_transaction);
        _open_transaction.reset();
        _submitTransaction(std::move(transaction));
    }
    // Matches the lock taken in beginModificationTransaction().
    _open_transaction_mutex.unlock();
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::removeWithDependents(
    const RS_WorldCharacterizationName &name
) {
    std::vector<RS_WorldCharacterizationName> order =
        RS_MODULE_SYNC(_supervisor, findRemovalOrder, _user_name, name);
    std::lock_guard lock(_open_transaction_mutex);
    const bool is_own_transaction = !_open_transaction;
    if (is_own_transaction) beginModificationTransaction();
    std::shared_future<RS_WorldTaskData> future;
    for (const RS_WorldCharacterizationName &removed : order) {
        future = _queueCommand(getWorldRemoveCommandType(removed.type), RS_Any(removed.name));
    }
    if (is_own_transaction) endModificationTransaction();
    return future;
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::setSimulation(
    const RSC_Simulation &simulation
) {
    return _queueCommand(RSE_WORLD_COMMAND_SET_SIMULATION, RS_Any(simulation));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::addResource(
    const RSC_ResourceVariant &resource
) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_RESOURCE, RS_Any(resource));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::removeResource(
    const std::string &name
) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_RESOURCE, RS_Any(name));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::addEssence(
    const RSC_EssenceVariant &essence
) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_ESSENCE, RS_Any(essence));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::updateEssence(
    const std::string &name,
    const RSC_EssenceVariant &essence
) {
    return _queueCommand(RSE_WORLD_COMMAND_UPDATE_ESSENCE, RS_Any(std::make_pair(name, essence)));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::removeEssence(
    const std::string &name
) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_ESSENCE, RS_Any(name));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::addEntity(
    const RSC_EntityVariant &entity
) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_ENTITY, RS_Any(entity));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::removeEntity(
    const std::string &name
) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_ENTITY, RS_Any(name));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::freezeEntity(
    const std::string &name
) {
    return _queueCommand(RSE_WORLD_COMMAND_FREEZE_ENTITY, RS_Any(name));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::unfreezeEntity(
    const std::string &name
) {
    return _queueCommand(RSE_WORLD_COMMAND_UNFREEZE_ENTITY, RS_Any(name));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::addRecord(
    const RSC_RecordVariant &record
) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_RECORD, RS_Any(record));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::removeRecord(
    const std::string &name
) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_RECORD, RS_Any(name));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::addSignal(
    const RSC_SignalVariant &signal
) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_SIGNAL, RS_Any(signal));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::removeSignal(
    const std::string &name
) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_SIGNAL, RS_Any(name));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::addRecorder(
    const RSC_RecorderVariant &recorder
) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_RECORDER, RS_Any(recorder));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::removeRecorder(
    const std::string &name
) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_RECORDER, RS_Any(name));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::addController(
    const RSC_ControllerVariant &controller
) {
    return _queueCommand(RSE_WORLD_COMMAND_ADD_CONTROLLER, RS_Any(controller));
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::removeController(
    const std::string &name
) {
    return _queueCommand(RSE_WORLD_COMMAND_REMOVE_CONTROLLER, RS_Any(name));
}

std::vector<RS_WorldMessage> RS_WorldRemoteServerSession::getMessagesMatching(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) {
    return _message_log.getMessagesMatching(max_count, oldest_index, newest_index, level);
}

void RS_WorldRemoteServerSession::deliverTransactionResult(
    const RS_WorldTransactionResult &result
) {
    std::vector<std::promise<RS_WorldTaskData>> promises = _takePendingPromises(result.id);
    for (RIndex i = 0; i < RIndex(promises.size()); ++i) {
        promises[i].set_value(
            i < RIndex(result.results.size())
                ? result.results[i]
                : RS_WorldTaskData(
                      RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_EXECUTION, "no result"}
                  )
        );
    }
}

void RS_WorldRemoteServerSession::deliverMessages(const std::vector<RS_WorldMessage> &messages) {
    for (const RS_WorldMessage &message : messages) _message_log.postMessage(message);
}

void RS_WorldRemoteServerSession::deliverWorldStatus(
    RSE_WorldStatus status,
    const std::string &status_info
) {
    {
        std::lock_guard lock(_world_status_mutex);
        _world_status = status;
        _world_status_info = status_info;
    }
    if (!isWorldEnd(status)) return;
    _message_log.close();

    // An ended world answers no task. The end status is the answer to every task still waiting.
    _closePendingPromises();
}

void RS_WorldRemoteServerSession::deliverWorldInfo(
    const std::unordered_map<std::string, std::string> &info
) {
    std::lock_guard lock(_world_status_mutex);
    _world_info = info;
}

std::future<RSE_RemoteServerSessionSendControlState> RS_WorldRemoteServerSession::sendControl(
    RBigFloat time,
    const std::vector<RS_WorldController> &controllers,
    bool is_snapshot_needed
) {
    auto answer = std::make_shared<std::promise<RSE_RemoteServerSessionSendControlState>>();
    std::future<RSE_RemoteServerSessionSendControlState> send_state = answer->get_future();
    // In asynchronous mode the answer goes out before the encode, so an encode that failed is
    // reported on the step that follows instead of never.
    std::unique_lock lock(_buffer_mutex);
    if (!_is_connected || _has_encoding_failure) {
        answer->set_value(RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_FAILED);
        return send_state;
    }

    // The task needs the buffers, so it holds an operation to prevent a free.
    auto operation = std::make_shared<BufferOperation>(this);
    lock.unlock();

    _server->submitControlTask([this, time, &controllers, is_snapshot_needed, answer, operation] {
        if (!is_snapshot_needed) {
            // The caller waits on the answer, so the codec reads the engine's memory right here.
            answer->set_value(_encodeControl(time, controllers));
        } else {
            // A session has one codec, so it encodes one step at a time. A step that finds the
            // last encode still running is dropped, which leaves the client the newest step this
            // encoder can keep up with.
            bool is_encoding = false;
            {
                std::lock_guard lock(_buffer_mutex);
                is_encoding = _is_encoding;
                if (!is_encoding) _is_encoding = true;
            }

            if (is_encoding) {
                RS_LOG(_logger, warn, "Encoding not finished, this step is dropped.");
                answer->set_value(RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_DROPPED);
            } else {
                StagingControllers staging;
                bool is_taken = _copyControl(time, controllers, staging);

                // The answer covers taking the step out of the engine's memory and nothing more,
                // since the caller is let go before the encode. What the encode makes of the step
                // is written to the log rather than answered.
                answer->set_value(
                    is_taken ? RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_SUCCESS
                             : RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_FAILED
                );
                if (is_taken) _encodeControl(staging.time, staging.controllers);

                std::lock_guard lock(_buffer_mutex);
                _is_encoding = false;
            }
        }
        operation->finish();
    });
    return send_state;
}

bool RS_WorldRemoteServerSession::waitControl(RFloat timeout_seconds) {
    std::unique_lock lock(_buffer_mutex);
    _buffer_ready_cv.wait_for(lock, std::chrono::duration<RFloat>(timeout_seconds), [this] {
        return _findFirstPackIndexWithState(_recv_packs, PackState::READY) != RS_NULL_INDEX ||
               !_is_connected;
    });
    return _findFirstPackIndexWithState(_recv_packs, PackState::READY) != RS_NULL_INDEX;
}

std::future<bool> RS_WorldRemoteServerSession::recvControl(
    std::vector<RS_WorldController> &controllers
) {
    auto answer = std::make_shared<std::promise<bool>>();
    std::future<bool> is_read = answer->get_future();
    std::unique_lock lock(_buffer_mutex);
    if (!_is_connected) {
        answer->set_value(false);
        return is_read;
    }

    // The task needs the buffers, so it holds an operation to prevent a free.
    auto operation = std::make_shared<BufferOperation>(this);
    lock.unlock();

    _server->submitControlTask([this, &controllers, answer, operation] {
        answer->set_value(_decodeControl(controllers));

        operation->finish();
    });
    return is_read;
}

RIndex RS_WorldRemoteServerSession::takeSendPack(RS_NdMemory<RByte> &pack) {
    std::lock_guard lock(_buffer_mutex);
    RIndex index = _takeNewestReadyPackIndex(_send_packs);
    if (index == RS_NULL_INDEX) return RS_NULL_INDEX;

    // The memory is shared rather than copied, so the caller keeps the bytes alive for as long as
    // it holds them, and the state keeps the encoder off them.
    pack = _send_packs[index].memory;
    return index;
}

void RS_WorldRemoteServerSession::freeSendPack(RIndex index) {
    if (index == RS_NULL_INDEX) return;
    std::lock_guard lock(_buffer_mutex);
    _send_packs[index].state = PackState::FREE;
}

void RS_WorldRemoteServerSession::putRecvPack(const RByte *data, RBigSize size) {
    std::unique_lock lock(_buffer_mutex);
    RIndex index = _takeWritablePackIndex(_recv_packs);
    if (index == RS_NULL_INDEX) {
        RS_LOG(_logger, warn, "Both control packs are being read, this one is dropped.");
        return;
    }
    BufferOperation operation(this);
    lock.unlock();

    _recv_packs[index].memory.resize(size, false);
    if (size > 0) std::memcpy(_recv_packs[index].memory.toMemoryPtr().as<RByte>(), data, size);

    lock.lock();
    _recv_packs[index].state = PackState::READY;
    _recv_packs[index].ready_order = _next_ready_order++;
    operation.finishWithoutLock();
}

void RS_WorldRemoteServerSession::putHandleRequest(
    RBigIndex request_id,
    const RS_WorldRemoteHandleParsedRequest &request
) {
    if (request.method == "beginModificationTransaction") {
        // A begin inside an open transaction keeps the calls the transaction already holds.
        {
            std::lock_guard lock(_transaction_mutex);
            _is_transaction_open = true;
        }
        _server->answerHandleRequest(_id, request_id, "");
        return;
    }

    if (request.method == "endModificationTransaction") {
        std::deque<std::pair<RBigIndex, RS_WorldRemoteHandleParsedRequest>> transaction_requests;
        {
            std::lock_guard lock(_transaction_mutex);
            _is_transaction_open = false;
            transaction_requests.swap(_transaction_requests);
            _transaction_rsc_names.clear();
        }
        _server->submitHandleTransaction(_id, request_id, std::move(transaction_requests));
        return;
    }

    bool is_full = false;
    bool is_in_transaction = false;
    bool is_name_in_transaction = false;
    {
        std::lock_guard lock(_transaction_mutex);
        if (_is_transaction_open) {
            std::string name = RS_WorldRemoteServer::getHandleRequestRSCName(request);
            if (RS_WorldRemoteServer::isHandleRequestWorldChangingCommand(request.method)) {
                is_full = _transaction_requests.size() >= RS_WORLD_TRANSACTION_MAX_SIZE;
                is_in_transaction = !is_full;
                if (is_in_transaction) {
                    _transaction_requests.emplace_back(request_id, request);
                    if (!name.empty()) _transaction_rsc_names.insert(std::move(name));
                }
            } else {
                // A read goes through, since holding it would leave the client waiting for an
                // answer it must send the end to get. What the transaction is changing reads as
                // not there, the way a staged name reads on the world itself.
                is_name_in_transaction = !name.empty() && _transaction_rsc_names.count(name) > 0;
            }
        }
    }

    if (is_name_in_transaction) {
        _server->answerHandleRequestAbsent(_id, request_id, request);
        return;
    }
    if (is_full) {
        _server->answerHandleRequest(
            _id,
            request_id,
            format("A transaction holds at most {} calls", RS_WORLD_TRANSACTION_MAX_SIZE)
        );
        return;
    }
    if (is_in_transaction) return;

    _server->submitHandleRequest(_id, request_id, request);
}

RS_WorldRemoteServerSession::BufferOperation::BufferOperation(RS_WorldRemoteServerSession *session)
    : session(session) {
    session->_running_buffer_operation_num++;
}

RS_WorldRemoteServerSession::BufferOperation::~BufferOperation() { finish(); }

void RS_WorldRemoteServerSession::BufferOperation::finish() {
    if (is_finished) return;
    std::lock_guard lock(session->_buffer_mutex);
    finishWithoutLock();
}

void RS_WorldRemoteServerSession::BufferOperation::finishWithoutLock() {
    if (is_finished) return;
    is_finished = true;
    session->_running_buffer_operation_num--;
    session->_buffer_ready_cv.notify_all();
}

bool RS_WorldRemoteServerSession::_copyControl(
    RBigFloat time,
    const std::vector<RS_WorldController> &controllers,
    StagingControllers &staging
) {
    staging.time = time;

    RBigSize staging_size = 0;
    for (const RS_WorldController &controller : controllers) {
        for (const RS_WorldRecordVariant &record : controller.records) {
            staging_size += getObjectGroupSize(record, RS_WORLD_RECORD_ALIGN_SIZE);
        }
        for (const RS_WorldSignalVariant &signal : controller.signals) {
            staging_size += getObjectGroupSize(signal, RS_WORLD_SIGNAL_ALIGN_SIZE);
        }
    }

    try {
        staging.memory = RS_NdMemory<RByte>(staging_size, _host_provider);

        RBigSize offset = 0;
        staging.controllers.reserve(controllers.size());
        for (const RS_WorldController &controller : controllers) {
            RS_WorldController copy;
            copy.name = controller.name;
            copy.records.reserve(controller.records.size());
            copy.signals.reserve(controller.signals.size());

            for (const RS_WorldRecordVariant &record : controller.records) {
                RS_WorldRecordVariant target;
                copyObjectGroup(record, target, staging.memory.toMemoryPtr() + offset);
                offset += getObjectGroupSize(record, RS_WORLD_RECORD_ALIGN_SIZE);
                copy.records.push_back(std::move(target));
            }
            for (const RS_WorldSignalVariant &signal : controller.signals) {
                RS_WorldSignalVariant target;
                copyObjectGroup(signal, target, staging.memory.toMemoryPtr() + offset);
                offset += getObjectGroupSize(signal, RS_WORLD_SIGNAL_ALIGN_SIZE);
                copy.signals.push_back(std::move(target));
            }
            staging.controllers.push_back(std::move(copy));
        }
    } catch (const std::exception &error) {
        RS_LOG(_logger, warn, "Cannot take the step out: {}.", error.what());
        return false;
    }
    return true;
}

RSE_RemoteServerSessionSendControlState RS_WorldRemoteServerSession::_encodeControl(
    RBigFloat time,
    const std::vector<RS_WorldController> &controllers
) {
    RIndex index = RS_NULL_INDEX;
    {
        std::lock_guard lock(_buffer_mutex);
        index = _takeWritablePackIndex(_send_packs);
        if (index == RS_NULL_INDEX) {
            RS_LOG(_logger, warn, "Both outgoing packs are being sent, this step is dropped.");
            return RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_DROPPED;
        }
    }

    try {
        _codec.encodeServer(time, controllers, _send_packs[index].memory);
    } catch (const std::exception &error) {
        std::lock_guard lock(_buffer_mutex);
        _send_packs[index].state = PackState::FREE;
        _has_encoding_failure = true;
        RS_LOG(_logger, warn, "Cannot encode the control {}.", error.what());
        return RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_FAILED;
    }

    {
        std::lock_guard lock(_buffer_mutex);
        _send_packs[index].state = PackState::READY;
        _send_packs[index].ready_order = _next_ready_order++;
    }
    _server->notifySendPackReady(_id);
    return RSE_REMOTE_SERVER_SESSION_SEND_CONTROL_SUCCESS;
}

bool RS_WorldRemoteServerSession::_decodeControl(std::vector<RS_WorldController> &controllers) {
    RIndex index = RS_NULL_INDEX;
    {
        std::lock_guard lock(_buffer_mutex);
        index = _takeNewestReadyPackIndex(_recv_packs);
        if (index == RS_NULL_INDEX) return false;
    }

    bool is_read = true;
    if (!controllers.empty()) {
        try {
            _codec.decodeServer(_recv_packs[index].memory, controllers);
        } catch (const std::exception &error) {
            RS_LOG(_logger, warn, "Cannot decode the control: {}.", error.what());
            is_read = false;
        }
    }

    std::lock_guard lock(_buffer_mutex);
    _recv_packs[index].state = PackState::FREE;
    return is_read;
}

RIndex
RS_WorldRemoteServerSession::_findFirstPackIndexWithState(Pack (&packs)[2], PackState state) {
    for (RIndex i = 0; i < 2; i++) {
        if (packs[i].state == state) return i;
    }
    return RS_NULL_INDEX;
}

RIndex RS_WorldRemoteServerSession::_findNewestReadyPackIndex(Pack (&packs)[2]) {
    RIndex index = RS_NULL_INDEX;
    for (RIndex i = 0; i < 2; i++) {
        if (packs[i].state != PackState::READY) continue;
        if (index == RS_NULL_INDEX || packs[i].ready_order > packs[index].ready_order) index = i;
    }
    return index;
}

RIndex RS_WorldRemoteServerSession::_takeNewestReadyPackIndex(Pack (&packs)[2]) {
    RIndex index = _findNewestReadyPackIndex(packs);
    if (index == RS_NULL_INDEX) return RS_NULL_INDEX;

    // Taking the newest is what makes every older one stale, so they are given up here rather than
    // read after it and put the reader back in time.
    for (RIndex i = 0; i < 2; i++) {
        if (i != index && packs[i].state == PackState::READY) packs[i].state = PackState::FREE;
    }
    packs[index].state = PackState::TAKEN;
    return index;
}

RIndex RS_WorldRemoteServerSession::_takeWritablePackIndex(Pack (&packs)[2]) {
    RIndex index = _findFirstPackIndexWithState(packs, PackState::FREE);
    if (index == RS_NULL_INDEX) {
        for (RIndex i = 0; i < 2; i++) {
            if (packs[i].state != PackState::READY) continue;
            if (index == RS_NULL_INDEX || packs[i].ready_order < packs[index].ready_order) {
                index = i;
            }
        }
    }
    if (index != RS_NULL_INDEX) packs[index].state = PackState::FILLING;
    return index;
}

RS_WorldTransaction RS_WorldRemoteServerSession::_createTransaction() {
    RS_WorldTransaction transaction;
    std::lock_guard lock(_pending_promise_mutex);
    transaction.id = _next_transaction_id++;
    _pending_promises[transaction.id];
    return transaction;
}

std::shared_future<RS_WorldTaskData> RS_WorldRemoteServerSession::_addCommand(
    RS_WorldTransaction &transaction,
    RS_WorldCommand command
) {
    transaction.commands.push_back(std::move(command));
    std::lock_guard lock(_pending_promise_mutex);
    std::vector<std::promise<RS_WorldTaskData>> &promises = _pending_promises[transaction.id];
    promises.emplace_back();
    return promises.back().get_future().share();
}

void RS_WorldRemoteServerSession::_submitTransaction(RS_WorldTransaction transaction) {
    const RBigIndex transaction_id = transaction.id;
    try {
        RS_MODULE_SYNC(_supervisor, submitTransaction, _user_name, std::move(transaction));
    } catch (const RS_ClosedException &) {
        for (auto &promise : _takePendingPromises(transaction_id)) {
            promise.set_exception(std::current_exception());
        }
    } catch (const RS_CommunicationException &) {
        // The supervisor is gone.
        for (auto &promise : _takePendingPromises(transaction_id)) {
            promise.set_exception(
                std::make_exception_ptr(RS_ClosedException("The world has ended"))
            );
        }
    }
}

void RS_WorldRemoteServerSession::_closePendingPromises() {
    // A promise destroyed without a result makes its task throw std::future_error.
    std::unordered_map<RBigIndex, std::vector<std::promise<RS_WorldTaskData>>> pending_promises;
    {
        std::lock_guard lock(_pending_promise_mutex);
        pending_promises.swap(_pending_promises);
    }
    for (auto &entry : pending_promises) {
        for (auto &promise : entry.second) {
            promise.set_exception(
                std::make_exception_ptr(RS_ClosedException("The world has ended"))
            );
        }
    }
}

std::shared_future<RS_WorldTaskData>
RS_WorldRemoteServerSession::_queueCommand(RSE_WorldCommandType type, RS_Any argument) {
    std::lock_guard lock(_open_transaction_mutex);
    RS_WorldCommand command;
    command.type = type;
    command.argument = std::move(argument);
    if (_open_transaction) return _addCommand(*_open_transaction, std::move(command));

    RS_WorldTransaction transaction = _createTransaction();
    std::shared_future<RS_WorldTaskData> future = _addCommand(transaction, std::move(command));
    _submitTransaction(std::move(transaction));
    return future;
}

std::vector<std::promise<RS_WorldTaskData>> RS_WorldRemoteServerSession::_takePendingPromises(
    RBigIndex transaction_id
) {
    std::lock_guard lock(_pending_promise_mutex);
    auto it = _pending_promises.find(transaction_id);
    if (it == _pending_promises.end()) return {};
    std::vector<std::promise<RS_WorldTaskData>> promises = std::move(it->second);
    _pending_promises.erase(it);
    return promises;
}

RS_Any RS_WorldRemoteServerSession::_findCharacterization(
    RSE_WorldRSCType rsc_type,
    const std::string &name
) {
    return RS_MODULE_SYNC(_supervisor, findCharacterization, _user_name, {rsc_type, name});
}

RGid RS_WorldRemoteServerSession::_findCharacterizationGID(
    RSE_WorldRSCType rsc_type,
    const std::string &name
) {
    return RS_MODULE_SYNC(_supervisor, findCharacterizationGID, _user_name, {rsc_type, name});
}

std::string
RS_WorldRemoteServerSession::_findCharacterizationName(RSE_WorldRSCType rsc_type, RGid gid) {
    return RS_MODULE_SYNC(_supervisor, findCharacterizationName, _user_name, rsc_type, gid);
}

}  // namespace rise
