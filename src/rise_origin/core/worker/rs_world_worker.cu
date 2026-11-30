// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>

#include "rise_origin/core/executor/rs_world_executor.h"
#include "rise_origin/core/io/rs_io_manager.h"
#include "rise_origin/core/kernel/rs_kernel_manager.h"
#include "rise_origin/core/local/rs_world_local_server.h"
#include "rise_origin/core/remote/rs_world_remote_server.h"
#include "rise_origin/core/sentinel/rs_world_sentinel.h"
#include "rise_origin/core/supervisor/rs_world_supervisor.h"
#include "rise_origin/device/platform/rs_platform.h"
#include "rise_origin/utils/rs_conf.h"
#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/string/rs_format.h"
#include "rise_origin/utils/time/rs_timer.h"
#include "rs_world_worker.h"

using namespace std;
using namespace rise::device;
using namespace rise::rsc;

namespace rise {

RS_WorldWorker::RS_WorldWorker() = default;

RS_WorldWorker::~RS_WorldWorker() = default;

void RS_WorldWorker::init(
    RIndex id,
    const RS_DeviceLocation &device,
    const RS_WorldWorkerConfig &config
) {
    std::string error;
    if (!isDeviceValid(device, error)) {
        RS_THROW(RS_InvalidArgumentException("Device is not valid: " + error));
    }
    _id = id;
    _device = device;
    _config = config;

    if (logging::get("root")) _logger = logging::get("root")->clone("world worker");
    _host_provider = getMemoryProvider({RSE_DEVICE_TYPE_CPU, 0});
    _device_provider = getMemoryProvider(_device);

    _world = make_shared<RS_WorldWorkerPartition>();
    _world->kernel_manager = make_shared<RS_KernelManager>();
    _world->io_manager = make_shared<RS_IOManager>();
    _world->name = _config.name;
    _world->simulation_memory_accuracy = _config.simulation.runtime.memory_accuracy;

    RS_LOG(
        _logger,
        debug,
        _getLogFormatter(_config.name),
        format(
            "Runtime settings:\n"
            "record_buffer_size: {}\n"
            "max_time: {}\n"
            "memory_accuracy: {}",
            _config.simulation.runtime.record_buffer_size,
            _config.simulation.runtime.max_time,
            enumToString(_config.simulation.runtime.memory_accuracy)
        )
    );

    auto message_sink = [world_ptr = _world.get()](
                            RSE_WorldMessageLevel level, const std::string &text
                        ) { world_ptr->message_log.postMessage(level, text); };
    _world->kernel_manager->init(
        _host_provider.get(), _device_provider.get(), _config.simulation, message_sink
    );
    _world->io_manager->init(message_sink);

    _local_callback = make_shared<RS_WorldCallback>(_config.name);
    _remote_callback = make_shared<RS_WorldCallback>(_config.name);
    _executor = make_unique<RS_WorldExecutor>();
    _executor->init(
        _world.get(),
        _config.simulation,
        _device_provider.get(),
        _host_provider.get(),
        _local_callback.get(),
        _remote_callback.get()
    );

    RS_LOG(_logger, info, "World worker initialized.");
}

void RS_WorldWorker::start(
    RS_WorldModuleWeakReference<RS_WorldSupervisor> supervisor,
    RS_WorldModuleWeakReference<RS_WorldSentinel> sentinel
) {
    if (_executor_thread) {
        RS_THROW(RS_ExecutionException("A world is already run by the world worker."));
    }
    _supervisor = std::move(supervisor);
    _sentinel = std::move(sentinel);

    _local_callback->setCallback(
        [this](RBigFloat time, std::vector<RS_WorldController> controllers) {
            _reportControllersToLocalServer(time, std::move(controllers));
        }
    );
    _remote_callback->setCallback(
        [this](RBigFloat time, std::vector<RS_WorldController> controllers) {
            _reportControllersToRemoteServers(time, std::move(controllers));
        }
    );

    _world->kernel_manager->start();
    _world->io_manager->start();

    _is_running = true;
    _kernel_vote_thread = make_unique<thread>(
        &RS_WorldWorker::_voteThreadFunc, this, RSE_WORLD_TRANSACTION_PARTICIPANT_KERNEL_MANAGER
    );
    _io_vote_thread = make_unique<thread>(
        &RS_WorldWorker::_voteThreadFunc, this, RSE_WORLD_TRANSACTION_PARTICIPANT_IO_MANAGER
    );
    _message_thread = make_unique<thread>(&RS_WorldWorker::_messageThreadFunc, this);
    _executor_thread = make_unique<thread>(&RS_WorldWorker::_executeThreadFunc, this);

    try {
        RS_MODULE_POST(_sentinel, registerWorker, _id, self());
    } catch (const RS_CommunicationException &) {
    }
    try {
        RS_MODULE_POST(_supervisor, registerWorker, _id, self(), _config);
    } catch (const RS_CommunicationException &) {
    }
}

void RS_WorldWorker::stop() {
    {
        std::lock_guard lock(_run_mutex);
        if (!_is_terminated) {
            _is_terminated = true;
            _end_status = RSE_WORLD_END_TERMINATED;
            _end_reason = "stopped by the engine";
        }
    }
    _is_running = false;
    _run_cv.notify_all();
    _verdict_cv.notify_all();
    if (_world && _world->kernel_manager) {
        _world->kernel_manager->stop();
        _world->io_manager->stop();
        _world->message_log.close();
    }
    if (_local_callback) _local_callback->resetCallback();
    if (_remote_callback) _remote_callback->resetCallback();
}

void RS_WorldWorker::free() {
    if (!_world) return;
    stop();
    if (_executor_thread) {
        _executor_thread->join();
        _executor_thread = nullptr;
    }
    if (_message_thread) {
        _message_thread->join();
        _message_thread = nullptr;
    }
    if (_io_vote_thread) {
        _io_vote_thread->join();
        _io_vote_thread = nullptr;
    }
    if (_kernel_vote_thread) {
        _kernel_vote_thread->join();
        _kernel_vote_thread = nullptr;
    }

    // The threads post up until they are joined, so the modules are given up only here.
    _sentinel.reset();
    _supervisor.reset();

    if (_executor) {
        _executor->free();
        _executor = nullptr;
    }
    _remote_callback = nullptr;
    _local_callback = nullptr;
    if (_world->io_manager) {
        _world->io_manager->free();
        RS_LOG(_logger, debug, _getLogFormatter(_world->name), "io manager freed.");
    }
    if (_world->kernel_manager) {
        _world->kernel_manager->free();
        RS_LOG(_logger, debug, _getLogFormatter(_world->name), "kernel manager freed.");
    }
    _world->io_manager = nullptr;
    _world->kernel_manager = nullptr;
    _world = nullptr;
    _device_provider = nullptr;
    _host_provider = nullptr;
    if (_logger) RS_LOG(_logger, info, "World worker freed.");
}

void RS_WorldWorker::submitTransaction(
    RSE_WorldTransactionParticipantType participant_type,
    RS_WorldTransaction transaction
) {
    _getParticipant(participant_type).submitTransaction(std::move(transaction));
}

void RS_WorldWorker::commitTransaction(
    RSE_WorldTransactionParticipantType participant_type,
    RBigIndex id
) {
    _getParticipant(participant_type).commitTransaction(id);
}

void RS_WorldWorker::rollbackTransaction(
    RSE_WorldTransactionParticipantType participant_type,
    RBigIndex id
) {
    _getParticipant(participant_type).rollbackTransaction(id);
}

std::vector<RBigIndex> RS_WorldWorker::cancelTransactions(
    RSE_WorldTransactionParticipantType participant_type,
    const std::vector<RBigIndex> &ids
) {
    return _getParticipant(participant_type).cancelTransactions(ids);
}

std::vector<RS_WorldCharacterizationName> RS_WorldWorker::purge(
    RSE_WorldTransactionParticipantType participant_type,
    const std::vector<RS_WorldCharacterizationName> &names
) {
    return _getParticipant(participant_type).purge(names);
}

RS_WorldWorkerSyncResult RS_WorldWorker::sync(const RS_WorldWorkerSync &sync) {
    std::vector<RS_WorldCommand> kernel_commands;
    std::vector<RS_WorldCommand> io_commands;
    std::vector<RIndex> kernel_places;
    std::vector<RIndex> io_places;
    for (RIndex i = 0; i < RIndex(sync.commands.size()); ++i) {
        const RS_WorldCommand &command = sync.commands[i];
        if (getWorldCommandParticipantType(command.type) ==
            RSE_WORLD_TRANSACTION_PARTICIPANT_KERNEL_MANAGER) {
            kernel_commands.push_back(command);
            kernel_places.push_back(i);
        } else {
            io_commands.push_back(command);
            io_places.push_back(i);
        }
    }

    RS_WorldWorkerSyncResult result;
    result.reports.resize(sync.commands.size());
    std::vector<RS_WorldCommandReport> kernel_reports =
        _world->kernel_manager->load(kernel_commands);
    for (RIndex i = 0; i < RIndex(kernel_reports.size()); ++i) {
        result.reports[kernel_places[i]] = std::move(kernel_reports[i]);
    }
    std::vector<RS_WorldCommandReport> io_reports = _world->io_manager->load(io_commands);
    for (RIndex i = 0; i < RIndex(io_reports.size()); ++i) {
        result.reports[io_places[i]] = std::move(io_reports[i]);
    }

    result.is_success = true;
    for (const RS_WorldCommandReport &report : result.reports) {
        if (report.is_success) continue;
        result.is_success = false;
        if (result.reason.empty()) result.reason = report.reason;
    }
    if (!result.is_success) return result;

    if (sync.is_paused) _world->kernel_manager->pauseKernel();
    {
        std::lock_guard lock(_run_mutex);
        _is_synced = true;
    }
    _run_cv.notify_all();
    return result;
}

void RS_WorldWorker::pause() { _world->kernel_manager->pauseKernel(); }

void RS_WorldWorker::resume() { _world->kernel_manager->resumeKernel(); }

void RS_WorldWorker::terminate(RSE_WorldStatus end_status, const std::string &reason) {
    {
        std::lock_guard lock(_run_mutex);
        if (_is_terminated) return;
        _is_terminated = true;
        _end_status = end_status;
        _end_reason = reason;
    }
    _is_running = false;
    _world->kernel_manager->stop();
    _run_cv.notify_all();
}

void RS_WorldWorker::permitExit() {
    {
        std::lock_guard lock(_run_mutex);
        _is_exit_permitted = true;
    }
    _run_cv.notify_all();
}

void RS_WorldWorker::deliverVerdict(const RS_WorldFaultVerdict &verdict) {
    {
        std::lock_guard lock(_verdict_mutex);
        _verdict = verdict;
    }
    _verdict_cv.notify_all();
}

void RS_WorldWorker::deliverControllerSignals(
    RBigFloat time,
    const std::vector<RS_WorldControllerSignals> &signals
) {
    if (!_isWorldLive()) return;
    _world->kernel_manager->setControllerSignals(
        signals, _world->io_manager->getControllerDevices(_device_provider->device)
    );
}

void RS_WorldWorker::deliverRouteOfController(const RS_WorldRouteOfController &route) {
    std::lock_guard lock(_route_mutex);
    _route_of_controller = route;
}

void RS_WorldWorker::_executeThreadFunc() {
    {
        std::unique_lock lock(_run_mutex);
        _run_cv.wait(lock, [this]() { return _is_synced || _is_terminated; });
    }

    auto &kernel = _world->kernel_manager->kernel;
    const RSize record_buffer_size =
        _config.simulation.runtime.is_save_record
            ? RS_MAX(RSize(1), RSize(_config.simulation.runtime.record_buffer_size))
            : 0;
    bool is_run_to_end = false;
    std::vector<RS_WorldFault> faults;

    // A manager may use as much time in a round as the executor's last step took.
    RBigFloat step_time = 0;

    // A pause requested at the sync is applied here, so the first status is the right one.
    _world->kernel_manager->step(0);
    if (_is_running) {
        _setWorldStatus(kernel.isPaused() ? RSE_WORLD_PAUSED : RSE_WORLD_RUNNING, "");
    }
    while (_is_running) {
        _world->kernel_manager->step(step_time);
        _world->io_manager->step(step_time);

        _reportWorldInfo();
        if (kernel.getHostTime() >= _config.simulation.runtime.max_time ||
            kernel.isStopConditionMet()) {
            is_run_to_end = true;
            break;
        }

        // A corrupted context is a fault like any other. The sentinel decides, and the end comes
        // down as a terminate.
        const std::string &broken_reason = _world->kernel_manager->getBrokenReason();
        if (!broken_reason.empty()) {
            RS_WorldFaultVerdict verdict = _raiseFaults(
                {{RSE_WORLD_FAULT_WORKER_BROKEN, RS_WorldCharacterizationName{}, broken_reason}}
            );
            std::lock_guard lock(_run_mutex);
            if (!_is_terminated) {
                _is_terminated = true;
                _end_status = RSE_WORLD_END_FAILED_WITH_SIMULATION_EXCEPTION;
                _end_reason = verdict.reason.empty() ? broken_reason : verdict.reason;
            }
            break;
        }
        if (kernel.isTerminated()) break;

        if (kernel.isPaused()) {
            if (_world->status != RSE_WORLD_PAUSED) {
                _setWorldStatus(RSE_WORLD_PAUSED, "");
                RS_LOG(_logger, info, _getLogFormatter(_world->name), "paused.");
            }
            _executor->stepPaused();
            step_time = 0;
            _stepManagersUntil(chrono::steady_clock::now() + chrono::milliseconds(10));
            continue;
        } else if (_world->status == RSE_WORLD_PAUSED) {
            _setWorldStatus(RSE_WORLD_RUNNING, "");
            RS_LOG(_logger, info, _getLogFormatter(_world->name), "resumed.");
        }

        faults.clear();
        const RSize callback_num = kernel.getExecutionCountOfEvent("callback");
        RS_Timer step_timer;
        _executor->step(faults);
        step_time = step_timer.elapsed();
        if (!faults.empty()) {
            // The stepping thread stays in this call until the verdict is delivered, so no
            // transaction runs a slice while the sentinel takes the transactions back and purges.
            RS_WorldFaultVerdict verdict = _raiseFaults(std::move(faults));
            faults.clear();
            if (verdict.verdict == RSE_WORLD_SENTINEL_VERDICT_TERMINATE) {
                std::lock_guard lock(_run_mutex);
                if (!_is_terminated) {
                    _is_terminated = true;
                    _end_status = RSE_WORLD_END_FAILED_WITH_SIMULATION_EXCEPTION;
                    _end_reason = verdict.reason;
                }
                break;
            }
        }

        if (record_buffer_size != 0 &&
            kernel.getExecutionCountOfEvent("record") == record_buffer_size) {
            kernel.clearExecutionCountOfEvent("record");
            _writeWorldRecorders();
        }

        // The world is paced after each control step.
        if (kernel.getExecutionCountOfEvent("callback") != callback_num) _paceToWallclock();
    }

    RS_LOG(
        _logger, info, _getLogFormatter(_world->name), format("ended at {}s.", kernel.getHostTime())
    );
    bool is_synced = false;
    {
        std::lock_guard lock(_run_mutex);
        is_synced = _is_synced;
    }
    if (is_synced && _world->kernel_manager->getBrokenReason().empty()) _flushWorldRecorders();

    RSE_WorldStatus end_status = RSE_WORLD_END_TERMINATED;
    std::string end_status_info;
    if (is_run_to_end) {
        _setWorldStatus(RSE_WORLD_TERMINATING, "");
        try {
            RS_MODULE_POST(_supervisor, requestExit, _id);
            std::unique_lock lock(_run_mutex);
            _run_cv.wait(lock, [this]() { return _is_exit_permitted || _is_terminated; });
        } catch (const RS_CommunicationException &) {
        }
        end_status = RSE_WORLD_END_SUCCESS;
    }
    {
        std::lock_guard lock(_run_mutex);
        if (_is_terminated && !(is_run_to_end && _is_exit_permitted)) {
            end_status = _end_status;
            end_status_info = _end_reason;
        }
    }
    if (!is_run_to_end) _setWorldStatus(RSE_WORLD_TERMINATING, end_status_info);

    _world->kernel_manager->stop();
    _world->io_manager->stop();
    if (_recorder_write.isValid()) _recorder_write.wait();
    _setWorldStatus(end_status, end_status_info);
}

void RS_WorldWorker::_voteThreadFunc(RSE_WorldTransactionParticipantType participant_type) {
    RS_WorldTransactionParticipant &participant = _getParticipant(participant_type);
    RS_WorldTransactionReport report;
    while (participant.takeTransactionReport(report)) {
        try {
            RS_MODULE_POST(
                _supervisor, reportTransactionPart, _id, participant_type, std::move(report)
            );
        } catch (const RS_CommunicationException &) {
        }
    }
    try {
        RS_MODULE_POST(_supervisor, reportParticipantClosed, _id, participant_type);
    } catch (const RS_CommunicationException &) {
    }
}

void RS_WorldWorker::_messageThreadFunc() {
    RBigIndex next_index = 0;
    while (true) {
        std::vector<RS_WorldMessage> messages = _world->message_log.waitForMessagesFrom(next_index);
        if (messages.empty()) {
            if (_world->message_log.isClosed()) break;
            continue;
        }
        next_index = messages.back().index + 1;
        try {
            RS_MODULE_POST(_supervisor, reportMessages, _id, messages);
        } catch (const RS_CommunicationException &) {
        }
    }
}

void RS_WorldWorker::_paceToWallclock() {
    auto &kernel = _world->kernel_manager->kernel;
    if (!kernel.time_is_aligned_to_wallclock) {
        _is_wallclock_anchored = false;
        return;
    }

    // Measure wall time after the callback so its own cost is already spent and only the remaining
    // real time of this control interval gets slept away.
    auto now = chrono::steady_clock::now();
    if (_is_wallclock_anchored) {
        RBigFloat sim_elapsed = kernel.getHostTime() - _wallclock_anchor_sim_time;
        auto target =
            _wallclock_anchor_time + chrono::duration_cast<chrono::steady_clock::duration>(
                                         chrono::duration<double>(double(sim_elapsed))
                                     );
        if (now < target) {
            _stepManagersUntil(target);
            now = target;
        }
    }

    // Re-anchor every callback so a slow interval never builds a debt that later bursts; a world
    // running behind real time lands here with now past target and simply re-anchors without
    // sleeping.
    _wallclock_anchor_time = now;
    _wallclock_anchor_sim_time = kernel.getHostTime();
    _is_wallclock_anchored = true;
}

void RS_WorldWorker::_stepManagersUntil(chrono::steady_clock::time_point end_time) {
    // The managers are stepped once in this many seconds, so the sleep delays a transaction by
    // that much at most.
    const RBigFloat step_interval = 0.001;
    while (true) {
        chrono::duration<RBigFloat> remaining_time = end_time - chrono::steady_clock::now();
        if (remaining_time.count() <= 0) break;

        const RBigFloat step_time = RS_MIN(remaining_time.count(), step_interval);
        RS_Timer manager_timer;
        _world->kernel_manager->step(step_time);
        _world->io_manager->step(step_time);
        chrono::duration<RBigFloat> sleep_time(step_time - manager_timer.elapsed());
        if (sleep_time.count() > 0) this_thread::sleep_for(sleep_time);
    }
}

RS_WorldFaultVerdict RS_WorldWorker::_raiseFaults(std::vector<RS_WorldFault> faults) {
    RS_WorldFaultReport report;
    report.fault_id = ++_next_fault_id;
    report.worker_id = _id;
    report.faults = std::move(faults);

    RS_WorldFaultVerdict verdict;
    try {
        RS_MODULE_POST(_sentinel, raiseFaults, report);
        std::unique_lock lock(_verdict_mutex);
        _verdict_cv.wait(lock, [this, &report]() {
            return _verdict.fault_id == report.fault_id || !_is_running;
        });
        verdict = _verdict;
        if (verdict.fault_id != report.fault_id) {
            verdict.fault_id = report.fault_id;
            verdict.verdict = RSE_WORLD_SENTINEL_VERDICT_TERMINATE;
            verdict.reason = "world aborted: worker stopped";
        }
    } catch (const RS_CommunicationException &) {
        verdict.fault_id = report.fault_id;
        verdict.verdict = RSE_WORLD_SENTINEL_VERDICT_TERMINATE;
        verdict.reason = "world aborted: sentinel is gone";
    }
    return verdict;
}

void RS_WorldWorker::_writeWorldRecorders() {
    if (_recorder_write.isValid()) {
        RS_LOG(_logger, debug, _getLogFormatter(_world->name), "record write end.");
        _recorder_write.wait();
    }

    // The records are copied out of the kernel's buffers before they are handed over, so the write
    // never reads a buffer the kernel still owns.
    RS_LOG(_logger, debug, _getLogFormatter(_world->name), "record write begin.");
    _world->kernel_manager->syncRecorderRecords();
    _recorder_write =
        _world->io_manager->writeRecords(_world->kernel_manager->getRecorderRecords());
}

void RS_WorldWorker::_flushWorldRecorders() {
    // Flush twice to ensure all buffered records are drained.
    _writeWorldRecorders();
    _writeWorldRecorders();
    if (_recorder_write.isValid()) _recorder_write.wait();
}

RS_WorldTransactionParticipant &RS_WorldWorker::_getParticipant(
    RSE_WorldTransactionParticipantType participant_type
) {
    switch (participant_type) {
        case RSE_WORLD_TRANSACTION_PARTICIPANT_KERNEL_MANAGER:
            return *_world->kernel_manager;
        case RSE_WORLD_TRANSACTION_PARTICIPANT_IO_MANAGER:
            return *_world->io_manager;
    }
    RS_THROW(RS_InvalidArgumentException("Unknown participant type {}", RIndex(participant_type)));
}

bool RS_WorldWorker::_isWorldLive() {
    if (!_world || !_world->kernel_manager) return false;
    RSE_WorldStatus status = _world->getStatusAndStatusInfo().first;
    return status == RSE_WORLD_RUNNING || status == RSE_WORLD_PAUSED;
}

string RS_WorldWorker::_getLogFormatter(const std::string &world_name) {
    if (!world_name.empty()) {
        return format("World {} {{}}", world_name);
    } else
        return format("World {{}}");
}

void RS_WorldWorker::_setWorldStatus(RSE_WorldStatus status, const std::string &status_info) {
    _world->setStatusAndStatusInfo(status, status_info);
    try {
        RS_MODULE_POST(_supervisor, reportWorldStatus, _id, status, status_info);
    } catch (const RS_CommunicationException &) {
    }
}

void RS_WorldWorker::_reportWorldInfo() {
    const auto now = std::chrono::steady_clock::now();
    if (now - _last_info_report_time < std::chrono::seconds(1)) return;
    _last_info_report_time = now;

    static const char *const info_names[] = {
        "device_memory_used",
        "device_memory_capacity",
        "host_memory_used",
        "host_memory_capacity",
        "device_name",
        "world_load",
        "world_static_voxel_num",
        "world_dynamic_voxel_num",
    };
    std::unordered_map<std::string, std::string> infos;
    for (const char *info_name : info_names) {
        infos[info_name] = _world->kernel_manager->getInfo(info_name);
    }
    try {
        RS_MODULE_POST(_supervisor, reportWorldInfo, _id, infos);
    } catch (const RS_CommunicationException &) {
    }
}

void RS_WorldWorker::_reportControllersToLocalServer(
    RBigFloat time,
    std::vector<RS_WorldController> controllers
) {
    RS_WorldModuleWeakReference<RS_WorldLocalServer> server;
    std::vector<RS_WorldController> routed;
    {
        std::lock_guard lock(_route_mutex);
        server = _route_of_controller.local_server;
        for (RS_WorldController &controller : controllers) {
            if (_route_of_controller.local_controller_names.count(controller.name) > 0) {
                routed.push_back(std::move(controller));
            }
        }
    }
    if (routed.empty()) return;
    try {
        RS_MODULE_POST(server, reportControllers, time, std::move(routed), self());
    } catch (const RS_CommunicationException &) {
    }
}

void RS_WorldWorker::_reportControllersToRemoteServers(
    RBigFloat time,
    std::vector<RS_WorldController> controllers
) {
    std::vector<RS_WorldModuleWeakReference<RS_WorldRemoteServer>> servers;
    std::vector<std::vector<RS_WorldController>> groups;
    {
        std::lock_guard lock(_route_mutex);
        servers = _route_of_controller.remote_servers;
        groups.resize(servers.size());
        for (RS_WorldController &controller : controllers) {
            auto it = _route_of_controller.remote_server_of_controller.find(controller.name);
            if (it == _route_of_controller.remote_server_of_controller.end()) continue;
            if (it->second >= RIndex(groups.size())) continue;
            groups[it->second].push_back(std::move(controller));
        }
    }
    // Every server is stepped, with an empty step when none of its users holds a controller.
    for (RIndex i = 0; i < RIndex(servers.size()); ++i) {
        try {
            RS_MODULE_POST(servers[i], reportControllers, time, std::move(groups[i]), self());
        } catch (const RS_CommunicationException &) {
        }
    }
}

}  // namespace rise
