// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_io_manager.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iterator>
#include <memory>
#include <unordered_map>
#include <utility>

#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/time/rs_timer.h"
#include "rs_io_hdf5_recorder.h"

namespace fs = std::filesystem;

namespace rise {

void RS_IOManager::init(
    std::function<void(RSE_WorldMessageLevel, const std::string &)> message_sink,
    RSize max_build_task_num,
    RSize max_active_task_num,
    RSize max_task_threads
) {
    if (logging::get("root")) _logger = logging::get("root")->clone("io manager");
    _max_build_task_num = max_build_task_num;
    _max_active_task_num = max_active_task_num;
    _max_task_threads = max_task_threads;
    // A thread for each running build and the threads of the record writes.
    _thread_pool = std::make_shared<RS_ThreadPool>(_max_build_task_num + _max_task_threads);
    _message_sink = std::move(message_sink);
}

void RS_IOManager::start() {}

void RS_IOManager::stop() {
    if (_is_closed.exchange(true)) return;

    // Every later submit and decision is refused from here on.
    _submitted_transaction_mailbox.close();
    _transaction_decision_mailbox.close();
    {
        std::lock_guard lock(_running_transaction_mutex);
        _takeMailboxes();
        // A stopping manager casts no vote. The supervisor drops what was in flight once the
        // kernel manager's report mailbox is closed.
        while (!_running_transactions.empty()) {
            auto transaction = _running_transactions.begin();
            if (transaction->build_future.valid()) transaction->build_future.wait();
            _rollbackRunningTransaction(transaction);
            _running_transactions.erase(transaction);
        }
    }
    _transaction_report_mailbox.close();
}

void RS_IOManager::free() {
    if (!_thread_pool) return;
    stop();
    _waitForRunningWrites();
    std::vector<std::shared_ptr<RS_IORecorder>> instances;
    for (auto &[name, recorder] : _recorders) instances.push_back(std::move(recorder.instance));
    _thread_pool->submitLoop(0, instances.size(), [&](RIndex i) { instances[i]->finish(); }).wait();
    _committed_recorders.clear();
    _committed_controllers.clear();
    _recorders.clear();
    _controllers.clear();
    _thread_pool = nullptr;
}

std::vector<RS_WorldCommandReport> RS_IOManager::load(
    const std::vector<RS_WorldCommand> &commands
) {
    std::lock_guard lock(_running_transaction_mutex);

    StagingTransaction staging;
    std::vector<RS_WorldCommandReport> reports(commands.size());
    bool is_failed = false;
    for (RIndex i = 0; i < RIndex(commands.size()); ++i) {
        if (is_failed) {
            reports[i].reason = "aborted because of previous unsuccessful command";
            continue;
        }
        try {
            RS_WorldCommandReport command_report = _runCommand(commands[i], staging);
            std::shared_ptr<RS_IORecorder> building_recorder =
                std::exchange(staging.building_recorder, nullptr);
            if (building_recorder != nullptr) _buildRecorder(building_recorder);
            reports[i] = std::move(command_report);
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

void RS_IOManager::step(RBigFloat time_budget) {
    if (_is_closed) return;

    RS_Timer timer;
    do {
        std::lock_guard lock(_running_transaction_mutex);
        _takeMailboxes();
        auto transaction = _findRunnableTransaction();
        if (transaction == _running_transactions.end()) break;
        _stepRunningTransaction(transaction);
    } while (timer.elapsed() < time_budget);
}

void RS_IOManager::submitTransaction(RS_WorldTransaction transaction) {
    // A closed mailbox drops the transaction, and a stopped manager casts no vote on it.
    _submitted_transaction_mailbox.post(std::move(transaction));
}

bool RS_IOManager::takeTransactionReport(RS_WorldTransactionReport &report) {
    return _transaction_report_mailbox.waitAndTakeFirst(report);
}

void RS_IOManager::commitTransaction(RBigIndex id) {
    _transaction_decision_mailbox.post({id, RSE_WORLD_TRANSACTION_DECISION_COMMIT});
}

void RS_IOManager::rollbackTransaction(RBigIndex id) {
    _transaction_decision_mailbox.post({id, RSE_WORLD_TRANSACTION_DECISION_ROLLBACK});
}

std::vector<RBigIndex> RS_IOManager::cancelTransactions(const std::vector<RBigIndex> &ids) {
    std::vector<RBigIndex> cancelled;
    std::lock_guard lock(_running_transaction_mutex);
    _takeMailboxes();
    for (auto transaction = _running_transactions.begin();
         transaction != _running_transactions.end();) {
        auto next_transaction = std::next(transaction);
        const RBigIndex id = transaction->transaction.id;
        if (std::find(ids.begin(), ids.end(), id) != ids.end() &&
            transaction->decision != RSE_WORLD_TRANSACTION_DECISION_COMMIT) {
            // A build reads and writes its own recorder only, so it ends while the mutex is locked.
            if (transaction->build_future.valid()) transaction->build_future.wait();
            _abortRunningTransaction(transaction, "cancelled by the supervisor");
            cancelled.push_back(id);
        }
        transaction = next_transaction;
    }
    return cancelled;
}

std::vector<RS_WorldCharacterizationName> RS_IOManager::purge(
    const std::vector<RS_WorldCharacterizationName> &names
) {
    std::lock_guard lock(_running_transaction_mutex);

    // A transaction decided before the purge is flushed or rolled back first.
    _takeMailboxes();
    for (auto transaction = _running_transactions.begin();
         transaction != _running_transactions.end();) {
        auto next_transaction = std::next(transaction);
        if (transaction->decision != RSE_WORLD_TRANSACTION_DECISION_NONE) {
            _stepRunningTransaction(transaction);
        }
        transaction = next_transaction;
    }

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
            _committed_recorders.erase(name.name);
        } else if (name.type == RSE_WORLD_RSC_CONTROLLER) {
            if (_controllers.erase(name.name) == 0) {
                RS_LOG(_logger, error, "Cannot purge controller '{}': not found.", name.name);
                continue;
            }
            _committed_controllers.erase(name.name);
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
    for (auto &[recorder_name, entry_indices] : entry_indices_by_recorder) {
        auto it = _committed_recorders.find(recorder_name);
        if (it == _committed_recorders.end()) continue;
        std::shared_ptr<RS_IORecorder> instance = it->second;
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
    std::unordered_map<std::string, RS_DeviceLocation> devices;
    devices.reserve(_committed_controllers.size());
    for (const auto &[name, controller_rsc] : _committed_controllers) {
        // Only a local controller can ask for a device readout, since a socket cannot carry
        // device memory, so every other controller stays on the CPU.
        bool is_host = true;
        if (controller_rsc.is<rsc::RSC_ControllerLocal>()) {
            is_host = controller_rsc.as<rsc::RSC_ControllerLocal>().is_host;
        }
        devices[name] = is_host ? RS_DeviceLocation(RSE_DEVICE_TYPE_CPU, 0) : run_device;
    }
    return devices;
}

std::unordered_set<std::string> RS_IOManager::getRemoteControllerNames() {
    std::unordered_set<std::string> names;
    for (const auto &[name, controller_rsc] : _committed_controllers) {
        if (controller_rsc.is<rsc::RSC_ControllerRemote>()) names.insert(name);
    }
    return names;
}

void RS_IOManager::_takeMailboxes() {
    for (const TransactionDecision &decision : _transaction_decision_mailbox.takeAll()) {
        for (RunningTransaction &transaction : _running_transactions) {
            if (transaction.transaction.id == decision.id) transaction.decision = decision.decision;
        }
    }

    for (RS_WorldTransaction &submitted_transaction : _submitted_transaction_mailbox.takeAll()) {
        RunningTransaction transaction;
        transaction.transaction = std::move(submitted_transaction);
        _running_transactions.push_back(std::move(transaction));
    }
}

std::list<RS_IOManager::RunningTransaction>::iterator RS_IOManager::_findRunnableTransaction() {
    for (auto transaction = _running_transactions.begin();
         transaction != _running_transactions.end();
         ++transaction) {
        if (transaction->decision != RSE_WORLD_TRANSACTION_DECISION_NONE) return transaction;
    }
    RSize started_transaction_num = 0;
    RSize build_num = 0;
    for (const RunningTransaction &transaction : _running_transactions) {
        if (transaction.stage != RSE_IO_TRANSACTION_QUEUED) ++started_transaction_num;
        if (transaction.build_future.valid()) ++build_num;
    }
    for (auto transaction = _running_transactions.begin();
         transaction != _running_transactions.end();
         ++transaction) {
        if (transaction->stage == RSE_IO_TRANSACTION_PREPARED) continue;
        if (transaction->stage == RSE_IO_TRANSACTION_PREPARING) return transaction;
        if (transaction->stage == RSE_IO_TRANSACTION_QUEUED) {
            if (started_transaction_num < _max_active_task_num) return transaction;
            continue;
        }
        if (!transaction->build_future.valid()) {
            if (build_num < _max_build_task_num) return transaction;
            continue;
        }
        if (transaction->build_future.wait_for(std::chrono::seconds(0)) ==
            std::future_status::ready) {
            return transaction;
        }
    }
    return _running_transactions.end();
}

void RS_IOManager::_stepRunningTransaction(std::list<RunningTransaction>::iterator transaction) {
    const RBigIndex id = transaction->transaction.id;
    const std::vector<RS_WorldCommand> &commands = transaction->transaction.commands;
    StagingTransaction &staging = transaction->staging;
    RS_WorldTransactionReport &report = transaction->report;

    if (transaction->decision != RSE_WORLD_TRANSACTION_DECISION_NONE) {
        const bool is_committed = transaction->decision == RSE_WORLD_TRANSACTION_DECISION_COMMIT;
        if (is_committed) {
            _flushTransaction(staging);
        } else {
            _rollbackTransaction(staging);
        }
        RS_LOG(
            _logger,
            debug,
            "IO manager {} transaction {}.",
            is_committed ? "committed" : "rolled back",
            id
        );
        _running_transactions.erase(transaction);
        return;
    }

    if (transaction->stage == RSE_IO_TRANSACTION_QUEUED) {
        RS_LOG(
            _logger,
            debug,
            "IO manager starts transaction {} with {} commands.",
            id,
            commands.size()
        );
        report.id = id;
        report.reports.resize(commands.size());
        transaction->stage = RSE_IO_TRANSACTION_PREPARING;
    }

    const RIndex command_index = transaction->next_command_index;
    try {
        if (transaction->stage == RSE_IO_TRANSACTION_PREPARING) {
            if (command_index < RIndex(commands.size())) {
                report.reports[command_index] = _runCommand(commands[command_index], staging);
                if (staging.building_recorder != nullptr) {
                    transaction->stage = RSE_IO_TRANSACTION_BUILDING;
                } else {
                    ++transaction->next_command_index;
                }
            }
        } else if (!transaction->build_future.valid()) {
            std::shared_ptr<RS_IORecorder> building_recorder = staging.building_recorder;
            transaction->build_future = _thread_pool->submitTask([building_recorder]() {
                _buildRecorder(building_recorder);
            });
        } else {
            std::future<void> build_future = std::move(transaction->build_future);
            staging.building_recorder = nullptr;
            build_future.get();
            ++transaction->next_command_index;
            transaction->stage = RSE_IO_TRANSACTION_PREPARING;
        }
    } catch (const std::exception &e) {
        RS_LOG(
            _logger,
            error,
            "While executing command {} of transaction {}: {}.",
            enumToString(commands[command_index].type),
            id,
            e.what()
        );
        if (_message_sink) _message_sink(RSE_WORLD_MESSAGE_ERROR, e.what());
        report.reports[command_index] = RS_WorldCommandReport{};
        report.reports[command_index].reason = e.what();
        ++transaction->next_command_index;
        _abortRunningTransaction(transaction, "aborted because of previous unsuccessful command");
        return;
    }

    // A prepared transaction is reported, then waits for the supervisor's decision.
    if (transaction->stage == RSE_IO_TRANSACTION_PREPARING &&
        transaction->next_command_index == RIndex(commands.size())) {
        report.is_prepared = true;
        _pushTransactionReport(std::move(report));
        transaction->stage = RSE_IO_TRANSACTION_PREPARED;
    }

    // The transaction moves behind the others, so the next slice goes to another one.
    _running_transactions.splice(_running_transactions.end(), _running_transactions, transaction);
}

void RS_IOManager::_rollbackRunningTransaction(
    std::list<RunningTransaction>::iterator transaction
) {
    if (transaction->stage == RSE_IO_TRANSACTION_QUEUED) return;
    _rollbackTransaction(transaction->staging);
}

void RS_IOManager::_abortRunningTransaction(
    std::list<RunningTransaction>::iterator transaction,
    const std::string &reason
) {
    _rollbackRunningTransaction(transaction);

    // A prepared transaction has been reported already.
    if (transaction->stage != RSE_IO_TRANSACTION_PREPARED) {
        RS_WorldTransactionReport &report = transaction->report;
        report.id = transaction->transaction.id;
        report.reports.resize(transaction->transaction.commands.size());
        for (RIndex i = transaction->next_command_index; i < RIndex(report.reports.size()); ++i) {
            report.reports[i] = RS_WorldCommandReport{};
            report.reports[i].reason = reason;
        }
        report.is_prepared = false;
        _pushTransactionReport(std::move(report));
    }
    _running_transactions.erase(transaction);
}

void RS_IOManager::_pushTransactionReport(RS_WorldTransactionReport report) {
    _transaction_report_mailbox.post(std::move(report));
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
            entry.instance = std::make_shared<RS_IOHDF5Recorder>(cfg.name, cfg.path);
        } else {
            RS_THROW(RS_InvalidCharacterizationException(
                "Recorder '{}' carries a variant this build has no recorder for", cfg.name
            ));
        }

        entry.gid = gid;
        report.rsc_name = {RSE_WORLD_RSC_RECORDER, cfg.name};
        staging.building_recorder = entry.instance;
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

void RS_IOManager::_buildRecorder(const std::shared_ptr<RS_IORecorder> &recorder) {
    try {
        recorder->build();
    } catch (const RS_IOException &failure) {
        RS_THROW(RS_InvalidCharacterizationException(
            "Recorder '{}' cannot record: {}", recorder->getName(), failure.what()
        ));
    }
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
    for (auto &change : staging.pending_changes) {
        switch (change.type) {
            case RSE_WORLD_COMMAND_ADD_RECORDER: {
                auto found = _recorders.find(change.name);
                if (found == _recorders.end()) break;
                _committed_recorders[change.name] = found->second.instance;
                break;
            }
            case RSE_WORLD_COMMAND_REMOVE_RECORDER:
                // A recorder is finished only once no write to it is running.
                _committed_recorders.erase(change.name);
                _waitForRunningWrites();
                change.recorder.instance->finish();
                break;
            case RSE_WORLD_COMMAND_ADD_CONTROLLER: {
                auto found = _controllers.find(change.name);
                if (found == _controllers.end()) break;
                _committed_controllers[change.name] = found->second.rsc;
                break;
            }
            case RSE_WORLD_COMMAND_REMOVE_CONTROLLER:
                _committed_controllers.erase(change.name);
                break;
            default:
                break;
        }
    }
    staging.pending_changes.clear();
}

void RS_IOManager::_rollbackTransaction(StagingTransaction &staging) {
    // Reverse of the order the work was done, so an entry removed and added again under one name
    // in one transaction is put back after the added one is taken out.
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
