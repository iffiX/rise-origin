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
    _message_log = std::make_shared<RS_WorldMessageLog>();
    _status_receiver = std::make_shared<RS_WorldStatusReceiver>();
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
    deliverWorldInfo(admission.info);
    RS_MODULE_SYNC(_supervisor, registerLocalServer, self());
    _handle = std::make_shared<RS_WorldLocalHandle>(
        this->weak_from_this(), _status_receiver, _message_log, _world_name
    );
}

void RS_WorldLocalServer::stop() {
    _message_log->close();
    _status_receiver->close();
    {
        std::lock_guard lock(_open_transaction_mutex);
        _is_stopped = true;
        _transaction_owner = std::thread::id();
        _open_transaction.reset();
    }
    _open_transaction_cv.notify_all();

    // The supervisor is given up only after every call of the handle has left this server.
    _status_receiver->waitForCalls();
    _supervisor.reset();
}

void RS_WorldLocalServer::free() {
    _closePendingPromises();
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
    std::unique_lock lock(_open_transaction_mutex);
    if (_transaction_owner == std::this_thread::get_id()) return;
    _open_transaction_cv.wait(lock, [this] {
        return _is_stopped || _transaction_owner == std::thread::id();
    });
    if (_is_stopped) RS_THROW(RS_ClosedException("The world has ended"));
    _transaction_owner = std::this_thread::get_id();
    _open_transaction = std::make_unique<RS_WorldTransaction>(_createTransaction());
}

void RS_WorldLocalServer::endModificationTransaction() {
    RS_WorldTransaction transaction;
    {
        std::lock_guard lock(_open_transaction_mutex);
        if (_is_stopped) RS_THROW(RS_ClosedException("The world has ended"));
        if (_transaction_owner != std::this_thread::get_id()) return;
        transaction = std::move(*_open_transaction);
        _open_transaction.reset();
        _transaction_owner = std::thread::id();
    }
    _open_transaction_cv.notify_all();
    _submitTransaction(std::move(transaction));
}

std::shared_future<RS_WorldTaskData>
RS_WorldLocalServer::queueCommand(RSE_WorldCommandType type, RS_Any argument) {
    RS_WorldCommand command;
    command.type = type;
    command.argument = std::move(argument);

    RS_WorldTransaction transaction;
    std::shared_future<RS_WorldTaskData> future;
    {
        std::unique_lock lock(_open_transaction_mutex);
        _open_transaction_cv.wait(lock, [this] {
            return _is_stopped || _transaction_owner == std::thread::id() ||
                   _transaction_owner == std::this_thread::get_id();
        });
        if (_is_stopped) RS_THROW(RS_ClosedException("The world has ended"));
        if (_open_transaction) return _addCommand(*_open_transaction, std::move(command));
        transaction = _createTransaction();
        future = _addCommand(transaction, std::move(command));
    }
    _submitTransaction(std::move(transaction));
    return future;
}

std::shared_future<RS_WorldTaskData> RS_WorldLocalServer::removeWithDependents(
    const RS_WorldCharacterizationName &characterization_name
) {
    std::vector<RS_WorldCharacterizationName> order =
        RS_MODULE_SYNC(_supervisor, findRemovalOrder, RS_WORLD_ROOT_USER, characterization_name);
    bool is_own_transaction = false;
    {
        std::lock_guard lock(_open_transaction_mutex);
        is_own_transaction = _transaction_owner != std::this_thread::get_id();
    }
    if (is_own_transaction) beginModificationTransaction();
    std::shared_future<RS_WorldTaskData> future;
    for (const RS_WorldCharacterizationName &removed : order) {
        future = queueCommand(getWorldRemoveCommandType(removed.type), RS_Any(removed.name));
    }
    if (is_own_transaction) endModificationTransaction();
    return future;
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
                : RS_WorldTaskData(
                      RS_WorldTaskDataFailed{RSE_WORLD_TASK_FAIL_EXECUTION, "no result"}
                  )
        );
    }
}

void RS_WorldLocalServer::deliverMessages(const std::vector<RS_WorldMessage> &messages) {
    for (const RS_WorldMessage &message : messages) _message_log->postMessage(message);
}

void RS_WorldLocalServer::deliverWorldStatus(
    RSE_WorldStatus status,
    const std::string &status_info
) {
    _status_receiver->deliverStatus(status);
    if (!isWorldEnd(status)) return;
    _message_log->close();

    // An ended world answers no task. The end status is the answer to every task still waiting.
    _closePendingPromises();
}

void RS_WorldLocalServer::deliverWorldInfo(
    const std::unordered_map<std::string, std::string> &info
) {
    _status_receiver->deliverInfo(info);
}

RS_WorldTransaction RS_WorldLocalServer::_createTransaction() {
    RS_WorldTransaction transaction;
    std::lock_guard lock(_pending_promise_mutex);
    transaction.id = _next_transaction_id++;
    _pending_promises[transaction.id];
    return transaction;
}

std::shared_future<RS_WorldTaskData>
RS_WorldLocalServer::_addCommand(RS_WorldTransaction &transaction, RS_WorldCommand command) {
    transaction.commands.push_back(std::move(command));
    std::lock_guard lock(_pending_promise_mutex);
    std::vector<std::promise<RS_WorldTaskData>> &promises = _pending_promises[transaction.id];
    promises.emplace_back();
    return promises.back().get_future().share();
}

void RS_WorldLocalServer::_submitTransaction(RS_WorldTransaction transaction) {
    const RBigIndex transaction_id = transaction.id;
    try {
        RS_MODULE_SYNC(_supervisor, submitTransaction, RS_WORLD_ROOT_USER, std::move(transaction));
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

void RS_WorldLocalServer::_closePendingPromises() {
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
