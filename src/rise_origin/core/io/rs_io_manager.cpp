// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_io_manager.h"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <unordered_map>
#include <utility>

#include "rise_origin/utils/rs_exception.h"
#include "rs_io_hdf5_recorder.h"

namespace fs = std::filesystem;

namespace rise {

void RS_IOManager::init(
    std::function<void(RSE_WorldMessageLevel, const std::string &)> message_sink
) {
    if (logging::get("root")) _logger = logging::get("root")->clone("io manager");
    _thread_pool = std::make_shared<RS_ThreadPool>(RS_MIN(std::thread::hardware_concurrency(), 8));
    _message_sink = std::move(message_sink);
}

void RS_IOManager::start() {
    if (_io_commit_thread) return;
    _io_commit_thread = std::make_unique<std::thread>(&RS_IOManager::_ioCommitThreadFunc, this);
}

void RS_IOManager::stop() {
    if (_is_closed.exchange(true)) return;
    // The commit thread waits on the queue or on a decision, so it is woken to see the flag, close
    // the queues and report every transaction still waiting.
    _transaction_queue_cv.notify_one();
    _transaction_decision_cv.notify_one();
}

void RS_IOManager::free() {
    if (!_thread_pool) return;
    stop();
    if (_io_commit_thread) {
        _io_commit_thread->join();
        _io_commit_thread = nullptr;
    }
    _waitForRunningWrites();
    std::vector<std::shared_ptr<RS_IORecorder>> instances;
    for (auto &[name, recorder] : _recorders) instances.push_back(std::move(recorder.instance));
    _thread_pool->submitLoop(0, instances.size(), [&](RIndex i) { instances[i]->finish(); }).wait();
    _recorders.clear();
    _controllers.clear();
    _thread_pool = nullptr;
}

std::vector<RS_WorldCommandReport> RS_IOManager::load(
    const std::vector<RS_WorldCommand> &commands
) {
    CommandExecutionScope execution_scope(this);

    StagingTransaction staging;
    std::vector<RS_WorldCommandReport> reports(commands.size());
    bool is_failed = false;
    for (RIndex i = 0; i < RIndex(commands.size()); ++i) {
        if (is_failed) {
            reports[i].reason = "aborted because of previous unsuccessful command";
            continue;
        }
        try {
            reports[i] = _runCommand(commands[i], staging);
        } catch (const std::exception &e) {
            RS_LOG(
                _logger,
                error,
                "While loading command {}: {}.",
                enumToString(commands[i].type),
                e.what()
            );
            if (_message_sink) _message_sink(RSE_WORLD_MESSAGE_ERROR, e.what());
            reports[i].reason = e.what();
            is_failed = true;
        }
    }

    if (is_failed) {
        _rollbackTransaction(staging);
    } else {
        _flushTransaction(staging);
    }
    return reports;
}

void RS_IOManager::pauseCommandExecution() {
    std::unique_lock lock(_command_execution_mutex);
    _command_execution_cv.wait(lock, [this]() { return _command_execution_depth == 0; });
    ++_command_pause_count;
}

void RS_IOManager::resumeCommandExecution() {
    std::unique_lock lock(_command_execution_mutex);
    if (--_command_pause_count == 0) _command_execution_cv.notify_all();
}

void RS_IOManager::submitTransaction(RS_WorldTransaction transaction) {
    RS_WorldTransactionReport refused;
    {
        std::lock_guard lock(_transaction_queue_mutex);
        // The commit thread has left, so nothing would ever run this one or report it. The check
        // shares the queue's lock with the closing, so a transaction cannot land after the sweep.
        if (!_is_transaction_queue_closed) {
            _transaction_queue.push(std::move(transaction));
            _transaction_queue_cv.notify_one();
            return;
        }
        refused.id = transaction.id;
        refused.reports.resize(transaction.commands.size());
        for (auto &report : refused.reports) report.reason = "world has terminated";
    }
    _pushTransactionReport(std::move(refused));
}

bool RS_IOManager::takeTransactionReport(RS_WorldTransactionReport &report) {
    std::unique_lock lock(_report_queue_mutex);
    _report_queue_cv.wait(lock, [this]() {
        return !_report_queue.empty() || _is_report_queue_closed;
    });
    if (_report_queue.empty()) return false;
    report = std::move(_report_queue.front());
    _report_queue.pop();
    return true;
}

void RS_IOManager::commitTransaction(RBigIndex id) {
    {
        std::lock_guard lock(_transaction_decision_mutex);
        _decided_transaction_id = id;
        _transaction_decision = RSE_WORLD_TRANSACTION_DECISION_COMMIT;
    }
    _transaction_decision_cv.notify_one();
}

void RS_IOManager::rollbackTransaction(RBigIndex id) {
    {
        std::lock_guard lock(_transaction_decision_mutex);
        _decided_transaction_id = id;
        _transaction_decision = RSE_WORLD_TRANSACTION_DECISION_ROLLBACK;
    }
    _transaction_decision_cv.notify_one();
}

std::vector<RBigIndex> RS_IOManager::cancelTransactions(const std::vector<RBigIndex> &ids) {
    std::vector<RBigIndex> cancelled;

    // Queued: taken off the queue and refused, the commit thread never sees them.
    std::vector<RS_WorldTransaction> queued;
    {
        std::lock_guard lock(_transaction_queue_mutex);
        std::queue<RS_WorldTransaction> kept;
        while (!_transaction_queue.empty()) {
            RS_WorldTransaction &transaction = _transaction_queue.front();
            if (std::find(ids.begin(), ids.end(), transaction.id) != ids.end()) {
                queued.push_back(std::move(transaction));
            } else {
                kept.push(std::move(transaction));
            }
            _transaction_queue.pop();
        }
        _transaction_queue.swap(kept);
    }
    for (RS_WorldTransaction &transaction : queued) {
        RS_WorldTransactionReport report;
        report.id = transaction.id;
        report.reports.resize(transaction.commands.size());
        for (auto &command_report : report.reports) {
            command_report.reason = "cancelled by the supervisor";
        }
        _pushTransactionReport(std::move(report));
        cancelled.push_back(transaction.id);
    }

    // Running: a preparing one stops at its next command, a prepared one takes the rollback
    // written into the decision slot. Either way the commit thread leaves it, and that is what is
    // waited for.
    {
        std::unique_lock lock(_transaction_cancel_mutex);
        if (std::find(ids.begin(), ids.end(), _running_transaction_id) == ids.end()) {
            return cancelled;
        }
        RBigIndex running_id = _running_transaction_id;
        _cancelled_transaction_ids.insert(running_id);
        lock.unlock();
        rollbackTransaction(running_id);
        lock.lock();
        _transaction_cancel_cv.wait(lock, [this, running_id]() {
            return _running_transaction_id != running_id;
        });
        cancelled.push_back(running_id);
    }
    return cancelled;
}

std::vector<RS_WorldCharacterizationName> RS_IOManager::purge(
    const std::vector<RS_WorldCharacterizationName> &names
) {
    RS_IOManagerCommandExecutionGuard guard(this);
    _waitForRunningWrites();
    std::vector<RS_WorldCharacterizationName> removed;
    for (const RS_WorldCharacterizationName &name : names) {
        if (name.type == RSE_WORLD_RSC_RECORDER) {
            auto it = _recorders.find(name.name);
            if (it == _recorders.end()) {
                RS_LOG(_logger, error, "Cannot purge recorder '{}': not found.", name.name);
                continue;
            }
            it->second.instance->finish();
            _recorders.erase(it);
        } else if (name.type == RSE_WORLD_RSC_CONTROLLER) {
            if (_controllers.erase(name.name) == 0) {
                RS_LOG(_logger, error, "Cannot purge controller '{}': not found.", name.name);
                continue;
            }
        } else {
            RS_LOG(
                _logger, error, "Cannot purge '{}': the io manager holds no such kind.", name.name
            );
            continue;
        }
        removed.push_back(name);
        RS_LOG(_logger, warn, "Purged {}.", name.name);
    }
    return removed;
}

RS_MultiFuture<void> RS_IOManager::writeRecords(RS_WorldRecordBatch batch) {
    // The batch is shared by every task, so its memory lives until the last one is done.
    auto shared_batch = std::make_shared<RS_WorldRecordBatch>(std::move(batch));
    std::unordered_map<std::string, std::vector<RSize>> entry_indices_by_recorder;
    for (RSize i = 0; i < shared_batch->entries.size(); ++i) {
        entry_indices_by_recorder[shared_batch->entries[i].recorder_name].push_back(i);
    }

    RS_MultiFuture<void> futures;
    RS_IOManagerCommandExecutionGuard guard(this);
    for (auto &[recorder_name, entry_indices] : entry_indices_by_recorder) {
        auto it = _recorders.find(recorder_name);
        if (it == _recorders.end()) continue;
        std::shared_ptr<RS_IORecorder> instance = it->second.instance;
        {
            std::lock_guard lock(_running_write_mutex);
            ++_running_write_num;
        }
        futures.push_back(_thread_pool->submitTask([this, shared_batch, instance, entry_indices]() {
            try {
                for (RSize i : entry_indices) {
                    const RS_WorldRecordBatchEntry &entry = shared_batch->entries[i];
                    instance->writeRecords(entry.name, entry.records);
                }
            } catch (const std::exception &failure) {
                RS_LOG(
                    _logger,
                    error,
                    "Recorder '{}' cannot write its records: {}.",
                    instance->getName(),
                    failure.what()
                );
                if (_message_sink) _message_sink(RSE_WORLD_MESSAGE_ERROR, failure.what());
            }
            {
                std::lock_guard lock(_running_write_mutex);
                --_running_write_num;
            }
            _running_write_cv.notify_all();
        }));
    }
    return futures;
}

std::unordered_map<std::string, RS_DeviceLocation> RS_IOManager::getControllerDevices(
    const RS_DeviceLocation &run_device
) {
    RS_IOManagerCommandExecutionGuard guard(this);
    std::unordered_map<std::string, RS_DeviceLocation> devices;
    devices.reserve(_controllers.size());
    for (const auto &[name, controller] : _controllers) {
        // Only a local controller can ask for a device readout, since a socket cannot carry
        // device memory, so every other controller stays on the CPU.
        bool is_host = true;
        if (controller.rsc.is<rsc::RSC_ControllerLocal>()) {
            is_host = controller.rsc.as<rsc::RSC_ControllerLocal>().is_host;
        }
        devices[name] = is_host ? RS_DeviceLocation(RSE_DEVICE_TYPE_CPU, 0) : run_device;
    }
    return devices;
}

std::unordered_set<std::string> RS_IOManager::getRemoteControllerNames() {
    RS_IOManagerCommandExecutionGuard guard(this);
    std::unordered_set<std::string> names;
    for (const auto &[name, controller] : _controllers) {
        if (controller.rsc.is<rsc::RSC_ControllerRemote>()) names.insert(name);
    }
    return names;
}

void RS_IOManager::_ioCommitThreadFunc() {
    RS_LOG(_logger, debug, "IO manager commit thread running.");
    while (true) {
        std::unique_lock lock(_transaction_queue_mutex);
        _transaction_queue_cv.wait(lock, [this]() {
            return !_transaction_queue.empty() || _is_closed.load();
        });

        if (_is_closed.load()) {
            RS_LOG(_logger, debug, "IO manager commit thread entering termination.");
            lock.unlock();
            _closeTransactionQueue();
            _closeReportQueue();
            RS_LOG(_logger, debug, "IO manager commit thread terminated.");
            break;
        }

        RS_WorldTransaction transaction = std::move(_transaction_queue.front());
        _transaction_queue.pop();
        lock.unlock();

        {
            std::lock_guard cancel_lock(_transaction_cancel_mutex);
            _running_transaction_id = transaction.id;
        }
        _runTransaction(transaction);
        {
            std::lock_guard cancel_lock(_transaction_cancel_mutex);
            _running_transaction_id = RS_NULL_BIG_INDEX;
            _cancelled_transaction_ids.erase(transaction.id);
        }
        _transaction_cancel_cv.notify_all();
    }
}

void RS_IOManager::_runTransaction(const RS_WorldTransaction &transaction) {
    RS_LOG(
        _logger,
        debug,
        "IO manager commit thread fetched transaction {} with {} commands, entering execution "
        "barrier.",
        transaction.id,
        transaction.commands.size()
    );

    // Raise the execution depth for the whole transaction, so no reader sees a table in the middle
    // of it and no recorder is finished under a reader writing it.
    CommandExecutionScope execution_scope(this);

    StagingTransaction staging;
    RS_WorldTransactionReport report;
    report.id = transaction.id;
    report.reports.resize(transaction.commands.size());
    bool is_failed = false;
    bool is_cancelled = false;

    for (RSize i = 0; i < transaction.commands.size(); ++i) {
        // A transaction taken back by the supervisor stops at its next command and rolls back.
        if (!is_failed) {
            std::lock_guard cancel_lock(_transaction_cancel_mutex);
            is_cancelled = _cancelled_transaction_ids.count(transaction.id) > 0;
            is_failed = is_cancelled;
        }
        if (is_failed) {
            report.reports[i].reason = is_cancelled
                                           ? "cancelled by the supervisor"
                                           : "aborted because of previous unsuccessful command";
            continue;
        }
        try {
            report.reports[i] = _runCommand(transaction.commands[i], staging);
        } catch (const std::exception &e) {
            RS_LOG(
                _logger,
                error,
                "While executing command {} of transaction {}: {}.",
                enumToString(transaction.commands[i].type),
                transaction.id,
                e.what()
            );
            if (_message_sink) _message_sink(RSE_WORLD_MESSAGE_ERROR, e.what());
            report.reports[i].reason = e.what();
            is_failed = true;
        }
    }

    // A prepared transaction is reported and held, scope and all, until the supervisor decides.
    report.is_prepared = !is_failed;
    _pushTransactionReport(std::move(report));
    bool is_committed = false;
    if (!is_failed) {
        is_committed =
            _waitForTransactionDecision(transaction.id) == RSE_WORLD_TRANSACTION_DECISION_COMMIT;
    }

    if (is_committed) {
        _flushTransaction(staging);
    } else {
        _rollbackTransaction(staging);
    }
    RS_LOG(
        _logger,
        debug,
        "IO manager commit thread {} transaction {}.",
        is_committed ? "committed" : "rolled back",
        transaction.id
    );
}

RSE_WorldTransactionDecision RS_IOManager::_waitForTransactionDecision(RBigIndex id) {
    std::unique_lock lock(_transaction_decision_mutex);
    _transaction_decision_cv.wait(lock, [this, id]() {
        return (_decided_transaction_id == id &&
                _transaction_decision != RSE_WORLD_TRANSACTION_DECISION_NONE) ||
               _is_closed.load();
    });
    RSE_WorldTransactionDecision decision = _decided_transaction_id == id
                                                ? _transaction_decision
                                                : RSE_WORLD_TRANSACTION_DECISION_ROLLBACK;
    _decided_transaction_id = RS_NULL_BIG_INDEX;
    _transaction_decision = RSE_WORLD_TRANSACTION_DECISION_NONE;
    return decision;
}

void RS_IOManager::_pushTransactionReport(RS_WorldTransactionReport report) {
    {
        std::lock_guard lock(_report_queue_mutex);
        _report_queue.push(std::move(report));
    }
    _report_queue_cv.notify_all();
}

void RS_IOManager::_closeTransactionQueue() {
    std::queue<RS_WorldTransaction> queued;
    {
        std::lock_guard lock(_transaction_queue_mutex);
        _is_transaction_queue_closed = true;
        queued.swap(_transaction_queue);
    }

    // Report every transaction still waiting as rolled back, so nothing waits on a world that is
    // gone.
    while (!queued.empty()) {
        RS_WorldTransactionReport report;
        report.id = queued.front().id;
        report.reports.resize(queued.front().commands.size());
        for (auto &command_report : report.reports) command_report.reason = "world has terminated";
        _pushTransactionReport(std::move(report));
        queued.pop();
    }
}

void RS_IOManager::_closeReportQueue() {
    {
        std::lock_guard lock(_report_queue_mutex);
        _is_report_queue_closed = true;
    }
    _report_queue_cv.notify_all();
}

void RS_IOManager::_acquireCommandExecution() {
    std::unique_lock lock(_command_execution_mutex);
    if (_command_execution_depth == 0) {
        _command_execution_cv.wait(lock, [this]() { return _command_pause_count == 0; });
    }
    ++_command_execution_depth;
}

void RS_IOManager::_releaseCommandExecution() {
    std::unique_lock lock(_command_execution_mutex);
    if (--_command_execution_depth == 0) _command_execution_cv.notify_all();
}

RS_WorldCommandReport
RS_IOManager::_runCommand(const RS_WorldCommand &command, StagingTransaction &staging) {
    switch (command.type) {
        case RSE_WORLD_COMMAND_ADD_RECORDER:
            return _addRecorder(
                command.argument.as<rsc::RSC_RecorderVariant>(), command.gid, staging
            );
        case RSE_WORLD_COMMAND_REMOVE_RECORDER:
            return _removeRecorder(command.argument.as<std::string>(), staging);
        case RSE_WORLD_COMMAND_ADD_CONTROLLER:
            return _addController(
                command.argument.as<rsc::RSC_ControllerVariant>(), command.gid, staging
            );
        case RSE_WORLD_COMMAND_REMOVE_CONTROLLER:
            return _removeController(command.argument.as<std::string>(), staging);
        default:
            break;
    }
    RS_THROW(RS_InvalidArgumentException("Unknown command type {}", RIndex(command.type)));
}

RS_WorldCommandReport RS_IOManager::_addRecorder(
    const rsc::RSC_RecorderVariant &recorder,
    RGid gid,
    StagingTransaction &staging
) {
    RS_WorldCommandReport report;
    recorder.visit([&](auto &cfg) {
        using T = std::decay_t<decltype(cfg)>;
        if (_recorders.count(cfg.name)) {
            RS_THROW(RS_DuplicateException("Recorder name '{}' already in use", cfg.name));
        }

        Recorder entry;
        entry.rsc = recorder;
        if constexpr (std::is_same_v<T, rsc::RSC_RecorderHDF5>) {
            auto parent_dir = fs::path(cfg.path).parent_path();
            if (!parent_dir.empty() && !fs::exists(parent_dir)) {
                fs::create_directories(parent_dir);
            }
            try {
                entry.instance = std::make_shared<RS_IOHDF5Recorder>(cfg.name, cfg.path);
            } catch (const RS_IOException &failure) {
                RS_THROW(RS_InvalidCharacterizationException(
                    "Recorder '{}' cannot record: {}", cfg.name, failure.what()
                ));
            }
        } else {
            RS_THROW(RS_InvalidCharacterizationException(
                "Recorder '{}' carries a variant this build has no recorder for", cfg.name
            ));
        }

        entry.instance->start();
        entry.gid = gid;
        report.rsc_name = {RSE_WORLD_RSC_RECORDER, cfg.name};
        _recorders.emplace(cfg.name, std::move(entry));

        PendingChange change;
        change.type = RSE_WORLD_COMMAND_ADD_RECORDER;
        change.name = cfg.name;
        staging.pending_changes.push_back(std::move(change));
    });
    report.is_success = true;
    return report;
}

RS_WorldCommandReport
RS_IOManager::_removeRecorder(const std::string &name, StagingTransaction &staging) {
    auto it = _recorders.find(name);
    if (it == _recorders.end()) RS_THROW(RS_NotFoundException("Recorder '{}' not found", name));

    PendingChange change;
    change.type = RSE_WORLD_COMMAND_REMOVE_RECORDER;
    change.name = name;
    change.recorder = std::move(it->second);
    _recorders.erase(it);
    staging.pending_changes.push_back(std::move(change));

    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_RECORDER, name};
    return report;
}

RS_WorldCommandReport RS_IOManager::_addController(
    const rsc::RSC_ControllerVariant &controller,
    RGid gid,
    StagingTransaction &staging
) {
    RS_WorldCommandReport report;
    controller.visit([&](auto &cfg) {
        if (_controllers.count(cfg.name)) {
            RS_THROW(RS_DuplicateException("Controller name '{}' already in use", cfg.name));
        }

        Controller entry;
        entry.rsc = controller;
        entry.gid = gid;
        report.rsc_name = {RSE_WORLD_RSC_CONTROLLER, cfg.name};
        _controllers.emplace(cfg.name, std::move(entry));

        PendingChange change;
        change.type = RSE_WORLD_COMMAND_ADD_CONTROLLER;
        change.name = cfg.name;
        staging.pending_changes.push_back(std::move(change));
    });
    report.is_success = true;
    return report;
}

RS_WorldCommandReport
RS_IOManager::_removeController(const std::string &name, StagingTransaction &staging) {
    auto it = _controllers.find(name);
    if (it == _controllers.end()) RS_THROW(RS_NotFoundException("Controller '{}' not found", name));

    PendingChange change;
    change.type = RSE_WORLD_COMMAND_REMOVE_CONTROLLER;
    change.name = name;
    change.controller = std::move(it->second);
    _controllers.erase(it);
    staging.pending_changes.push_back(std::move(change));

    RS_WorldCommandReport report;
    report.is_success = true;
    report.rsc_name = {RSE_WORLD_RSC_CONTROLLER, name};
    return report;
}

void RS_IOManager::_flushTransaction(StagingTransaction &staging) {
    _waitForRunningWrites();
    for (auto &change : staging.pending_changes) {
        if (change.type == RSE_WORLD_COMMAND_REMOVE_RECORDER) change.recorder.instance->finish();
    }
    staging.pending_changes.clear();
}

void RS_IOManager::_rollbackTransaction(StagingTransaction &staging) {
    // Reverse of the order the work was done, so an entry removed and added again under one name
    // in one transaction is put back after the added one is taken out.
    _waitForRunningWrites();
    for (auto it = staging.pending_changes.rbegin(); it != staging.pending_changes.rend(); ++it) {
        switch (it->type) {
            case RSE_WORLD_COMMAND_ADD_RECORDER: {
                auto found = _recorders.find(it->name);
                if (found == _recorders.end()) break;
                found->second.instance->finish();
                _recorders.erase(found);
                break;
            }
            case RSE_WORLD_COMMAND_REMOVE_RECORDER:
                _recorders.emplace(it->name, std::move(it->recorder));
                break;
            case RSE_WORLD_COMMAND_ADD_CONTROLLER:
                _controllers.erase(it->name);
                break;
            case RSE_WORLD_COMMAND_REMOVE_CONTROLLER:
                _controllers.emplace(it->name, std::move(it->controller));
                break;
            default:
                break;
        }
    }
    staging.pending_changes.clear();
}

void RS_IOManager::_waitForRunningWrites() {
    std::unique_lock lock(_running_write_mutex);
    _running_write_cv.wait(lock, [this]() { return _running_write_num == 0; });
}

}  // namespace rise
