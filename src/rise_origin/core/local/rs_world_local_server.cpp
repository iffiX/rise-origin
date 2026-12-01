// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_local_server.h"

#include <utility>

#include "rise_origin/core/handle/rs_world_local_handle.h"
#include "rise_origin/core/worker/rs_world_worker.h"
#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_exception.h"

namespace rise {

void RS_WorldLocalServer::init(std::string world_name) {
    if (logging::get("root")) _logger = logging::get("root")->clone("world local server");
    _world_name = std::move(world_name);
    _callback = std::make_shared<RS_WorldCallback>(_world_name);
}

void RS_WorldLocalServer::start(RS_WorldModuleWeakReference<RS_WorldSupervisor> supervisor) {
    _supervisor = std::move(supervisor);
    RS_WorldUserAdmission admission = RS_MODULE_SYNC(
        _supervisor, admitUser, RS_WORLD_ROOT_USER, "", RSE_WORLD_SERVER_LOCAL, RS_NULL_INDEX
    );
    if (!admission.is_admitted) {
        _supervisor.reset();
        RS_THROW(RS_InvalidAccessException(admission.reason));
    }
    _user_type = admission.user_type;
    deliverMessages(admission.messages);
    deliverWorldStatus(admission.world_status, admission.status_info);
    RS_MODULE_SYNC(_supervisor, registerLocalServer, self());
    _handle = std::make_shared<RS_WorldLocalHandle>(this->weak_from_this());
}

void RS_WorldLocalServer::stop() {
    _message_log.close();
    {
        std::lock_guard lock(_world_status_mutex);
        _is_stopped = true;
    }
    _world_status_cv.notify_all();
    _supervisor.reset();
}

void RS_WorldLocalServer::free() {
    // A task still pending is finished as failed. A promise destroyed without a value makes its
    // task throw.
    std::unordered_map<RBigIndex, std::vector<std::promise<RS_WorldTaskData>>> pending_promises;
    {
        std::lock_guard lock(_pending_promise_mutex);
        pending_promises.swap(_pending_promises);
    }
    for (auto &entry : pending_promises) {
        for (auto &promise : entry.second) {
            promise.set_value(RS_WorldTaskDataFailed{"world has terminated"});
        }
    }
    _handle.reset();
    _callback.reset();
}

const std::shared_ptr<RS_WorldLocalHandle> &RS_WorldLocalServer::getHandle() const {
    return _handle;
}

const std::shared_ptr<RS_WorldCallback> &RS_WorldLocalServer::getCallback() const {
    return _callback;
}

const std::string &RS_WorldLocalServer::getUserName() const {
    static const std::string user_name = RS_WORLD_ROOT_USER;
    return user_name;
}

RSE_WorldUserType RS_WorldLocalServer::getUserType() const { return _user_type; }

bool RS_WorldLocalServer::isAdministrator() const {
    return _user_type == RSE_WORLD_USER_TYPE_ADMINISTRATOR;
}

std::string RS_WorldLocalServer::getWorldName() {
    return RS_MODULE_SYNC(_supervisor, getWorldName, RS_WORLD_ROOT_USER);
}

std::string RS_WorldLocalServer::getWorldInfo(const std::string &info_name) {
    return RS_MODULE_SYNC(_supervisor, getWorldInfo, RS_WORLD_ROOT_USER, info_name);
}

void RS_WorldLocalServer::controlWorld(RSE_WorldSupervisorControlType control_type) {
    RS_MODULE_SYNC(_supervisor, controlWorld, RS_WORLD_ROOT_USER, control_type);
}

rsc::RSC_World RS_WorldLocalServer::getWorldRSC() {
    return RS_MODULE_SYNC(_supervisor, getWorldRSC, RS_WORLD_ROOT_USER);
}

RS_WorldCharacterizationNames RS_WorldLocalServer::getWorldCharacterizationNames() {
    return RS_MODULE_SYNC(_supervisor, getWorldCharacterizationNames, RS_WORLD_ROOT_USER);
}

RS_WorldCharacterizationNames RS_WorldLocalServer::getModifiableCharacterizationNames() {
    return RS_MODULE_SYNC(_supervisor, getModifiableCharacterizationNames, RS_WORLD_ROOT_USER);
}

RS_WorldCharacterizationNames RS_WorldLocalServer::getOwnedCharacterizationNames() {
    return RS_MODULE_SYNC(_supervisor, getOwnedCharacterizationNames, RS_WORLD_ROOT_USER);
}

std::vector<RS_WorldCharacterizationName> RS_WorldLocalServer::findDirectDependencies(
    const RS_WorldCharacterizationName &characterization_name
) {
    return RS_MODULE_SYNC(
        _supervisor, findDirectDependencies, RS_WORLD_ROOT_USER, characterization_name
    );
}

std::vector<RS_WorldCharacterizationName> RS_WorldLocalServer::findDirectDependents(
    const RS_WorldCharacterizationName &characterization_name
) {
    return RS_MODULE_SYNC(
        _supervisor, findDirectDependents, RS_WORLD_ROOT_USER, characterization_name
    );
}

RS_Any RS_WorldLocalServer::findCharacterization(
    const RS_WorldCharacterizationName &characterization_name
) {
    return RS_MODULE_SYNC(
        _supervisor, findCharacterization, RS_WORLD_ROOT_USER, characterization_name
    );
}

RGid RS_WorldLocalServer::findCharacterizationGID(
    const RS_WorldCharacterizationName &characterization_name
) {
    return RS_MODULE_SYNC(
        _supervisor, findCharacterizationGID, RS_WORLD_ROOT_USER, characterization_name
    );
}

std::string RS_WorldLocalServer::findCharacterizationName(RSE_WorldRSCType rsc_type, RGid gid) {
    return RS_MODULE_SYNC(_supervisor, findCharacterizationName, RS_WORLD_ROOT_USER, rsc_type, gid);
}

bool RS_WorldLocalServer::isEntityFrozen(const std::string &name) {
    return RS_MODULE_SYNC(_supervisor, isEntityFrozen, RS_WORLD_ROOT_USER, name);
}

void RS_WorldLocalServer::beginModificationTransaction() {
    // Released by endModificationTransaction(), so the transaction stays one thread's.
    _open_transaction_mutex.lock();
    if (!_open_transaction) {
        _open_transaction = std::make_unique<RS_WorldTransaction>(_createTransaction());
    }
}

void RS_WorldLocalServer::endModificationTransaction() {
    if (_open_transaction) {
        RS_WorldTransaction transaction = std::move(*_open_transaction);
        _open_transaction.reset();
        _submitTransaction(std::move(transaction));
    }
    // Matches the lock taken in beginModificationTransaction().
    _open_transaction_mutex.unlock();
}

RS_WorldTask RS_WorldLocalServer::queueCommand(RSE_WorldCommandType type, RS_Any argument) {
    std::lock_guard lock(_open_transaction_mutex);
    RS_WorldCommand command;
    command.type = type;
    command.argument = std::move(argument);
    if (_open_transaction) return _addCommand(*_open_transaction, std::move(command));

    RS_WorldTransaction transaction = _createTransaction();
    RS_WorldTask task = _addCommand(transaction, std::move(command));
    _submitTransaction(std::move(transaction));
    return task;
}

RS_WorldTask RS_WorldLocalServer::removeWithDependents(
    const RS_WorldCharacterizationName &characterization_name
) {
    std::vector<RS_WorldCharacterizationName> order =
        RS_MODULE_SYNC(_supervisor, findRemovalOrder, RS_WORLD_ROOT_USER, characterization_name);
    std::lock_guard lock(_open_transaction_mutex);
    const bool is_own_transaction = !_open_transaction;
    if (is_own_transaction) beginModificationTransaction();
    RS_WorldTask task;
    for (const RS_WorldCharacterizationName &removed : order) {
        task = queueCommand(getWorldRemoveCommandType(removed.type), RS_Any(removed.name));
    }
    if (is_own_transaction) endModificationTransaction();
    return task;
}

RBigIndex RS_WorldLocalServer::getNewestMessageIndex() {
    return _message_log.getNewestMessageIndex();
}

RBigIndex RS_WorldLocalServer::getOldestMessageIndex() {
    return _message_log.getOldestMessageIndex();
}

std::vector<RS_WorldMessage> RS_WorldLocalServer::getMessagesMatching(
    RSize max_count,
    RBigIndex oldest_index,
    RBigIndex newest_index,
    RSE_WorldMessageLevel level
) {
    return _message_log.getMessagesMatching(max_count, oldest_index, newest_index, level);
}

RS_WorldMessage RS_WorldLocalServer::waitForMessage(RSE_WorldMessageLevel level) {
    return _message_log.waitForMessage(level);
}

RSize RS_WorldLocalServer::getMessageBufferSize() { return _message_log.getMessageBufferSize(); }

void RS_WorldLocalServer::setMessageBufferSize(RSize max_messages) {
    _message_log.setMessageBufferSize(max_messages);
}

RSE_WorldStatus RS_WorldLocalServer::getWorldStatus() {
    std::lock_guard lock(_world_status_mutex);
    return _world_status;
}

RSE_WorldStatus RS_WorldLocalServer::waitForWorldStatusChange(RSE_WorldStatus last_status) {
    std::unique_lock lock(_world_status_mutex);
    _world_status_cv.wait(lock, [this, last_status] {
        return _world_status != last_status || isWorldEnd(_world_status) || _is_stopped;
    });
    return _world_status;
}

void RS_WorldLocalServer::reportControllers(
    RBigFloat time,
    std::vector<RS_WorldController> controllers,
    RS_WorldModuleWeakReference<RS_WorldWorker> worker
) {
    if (_callback) (*_callback)(time, controllers);

    std::vector<RS_WorldControllerSignals> signals;
    signals.reserve(controllers.size());
    for (RS_WorldController &controller : controllers) {
        RS_WorldControllerSignals controller_signals;
        controller_signals.name = controller.name;
        controller_signals.signals = std::move(controller.signals);
        signals.push_back(std::move(controller_signals));
    }
    try {
        RS_MODULE_SYNC(worker, deliverControllerSignals, time, signals);
    } catch (const RS_CommunicationException &) {
    }
}

void RS_WorldLocalServer::deliverTransactionResult(
    const std::string &user_name,
    const RS_WorldTransactionResult &result
) {
    if (user_name != RS_WORLD_ROOT_USER) return;
    std::vector<std::promise<RS_WorldTaskData>> promises = _takePendingPromises(result.id);
    for (RIndex i = 0; i < RIndex(promises.size()); ++i) {
        promises[i].set_value(
            i < RIndex(result.results.size())
                ? result.results[i]
                : RS_WorldTaskData(RS_WorldTaskDataFailed{"no result"})
        );
    }
}

void RS_WorldLocalServer::deliverMessages(const std::vector<RS_WorldMessage> &messages) {
    for (const RS_WorldMessage &message : messages) _message_log.postMessage(message);
}

void RS_WorldLocalServer::deliverWorldStatus(
    RSE_WorldStatus status,
    const std::string &status_info
) {
    {
        std::lock_guard lock(_world_status_mutex);
        _world_status = status;
        _world_status_info = status_info;
    }
    _world_status_cv.notify_all();
    if (isWorldEnd(status)) _message_log.close();
}

RS_WorldTransaction RS_WorldLocalServer::_createTransaction() {
    RS_WorldTransaction transaction;
    std::lock_guard lock(_pending_promise_mutex);
    transaction.id = _next_transaction_id++;
    _pending_promises[transaction.id];
    return transaction;
}

RS_WorldTask
RS_WorldLocalServer::_addCommand(RS_WorldTransaction &transaction, RS_WorldCommand command) {
    transaction.commands.push_back(std::move(command));
    std::lock_guard lock(_pending_promise_mutex);
    std::vector<std::promise<RS_WorldTaskData>> &promises = _pending_promises[transaction.id];
    promises.emplace_back();
    return RS_WorldTask(promises.back().get_future().share());
}

void RS_WorldLocalServer::_submitTransaction(RS_WorldTransaction transaction) {
    const RBigIndex transaction_id = transaction.id;
    try {
        RS_MODULE_SYNC(_supervisor, submitTransaction, RS_WORLD_ROOT_USER, std::move(transaction));
    } catch (const RS_CommunicationException &) {
        for (auto &promise : _takePendingPromises(transaction_id)) {
            promise.set_value(RS_WorldTaskDataFailed{"world has terminated"});
        }
    }
}

std::vector<std::promise<RS_WorldTaskData>> RS_WorldLocalServer::_takePendingPromises(
    RBigIndex transaction_id
) {
    std::lock_guard lock(_pending_promise_mutex);
    auto it = _pending_promises.find(transaction_id);
    if (it == _pending_promises.end()) return {};
    std::vector<std::promise<RS_WorldTaskData>> promises = std::move(it->second);
    _pending_promises.erase(it);
    return promises;
}

}  // namespace rise
