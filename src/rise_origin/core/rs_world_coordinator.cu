// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include <memory>
#include <thread>
#include <utility>

#include "rise_origin/core/executor/rs_world_executor.h"
#include "rise_origin/core/io/rs_io_manager.h"
#include "rise_origin/core/kernel/rs_kernel_manager.h"
#include "rise_origin/core/remote/rs_world_remote_server.h"
#include "rise_origin/rsc/rs_rsc_validator.h"
#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/rs_iterators.h"
#include "rise_origin/utils/string/rs_format.h"
#include "rs_world_coordinator.h"

using namespace std;
using namespace rise::device;
using namespace rise::rsc;

namespace rise {

RS_WorldCoordinator::RS_WorldCoordinator(const RS_DeviceLocation &device) : device(device) {
    std::string error;
    if (!isDeviceValid(device, error)) {
        RS_THROW(RS_InvalidArgumentException("Device is not valid: " + error));
    }
}

void RS_WorldCoordinator::init() {
    if (logging::get("root")) _logger = logging::get("root")->clone("world coordinator");
    host_provider = getMemoryProvider({RSE_DEVICE_TYPE_CPU, 0});
    device_provider = getMemoryProvider(device);
    if (_logger) RS_LOG(_logger, info, "World coordinator initialized.");
}

void RS_WorldCoordinator::stop() { is_running = false; }

void RS_WorldCoordinator::free() {
    if (executor_thread) {
        // Waiting for the executor thread to finish before freeing anything.
        executor_thread->join();
        // The held function points at the server, so it goes first.
        remote_callback = nullptr;
        if (remote_server) {
            remote_server->stop();
            remote_server->free();
            remote_server = nullptr;
        }
        local_user = nullptr;
        supervisor = nullptr;
        world = nullptr;
        host_provider = nullptr;
        device_provider = nullptr;
        RS_LOG(_logger, info, "World coordinator freed.");
    }
}

std::pair<std::shared_ptr<RS_WorldUserHandle>, std::shared_ptr<RS_WorldCallback>>
RS_WorldCoordinator::start(RSC_World world_rsc) {
    if (executor_thread)
        RS_THROW(RS_ExecutionException("A world is already run by the world coordinator."));

    // Execution settings live in the world's simulation sub-characterization. The executor caches
    // the per-step ones in its init(); here we only need the coordinator-level ones.
    const RSC_Simulation &sim_rsc = world_rsc.simulation;
    RFloat max_time = sim_rsc.runtime.max_time;

    world = make_shared<RS_World>();
    world->kernel_manager = make_shared<RS_KernelManager>();
    world->io_manager = make_shared<RS_IOManager>();
    world->setStatusAndStatusInfo(RSE_WORLD_UNINITIALIZED, "");
    world->name = world_rsc.name;
    world->simulation_memory_accuracy = sim_rsc.runtime.memory_accuracy;

    // One profile builds the supervisor's database, so a real database later is one more
    // constructor here. The supervisor is built for every world, since the host goes through it
    // whether or not the world is served.
    sim_rsc.user.authentication.visit([this](const auto &held) {
        supervisor = make_shared<RS_WorldSupervisor>(world, held);
    });

    this->record_buffer_size =
        sim_rsc.runtime.is_save_record ? RS_MAX(1, sim_rsc.runtime.record_buffer_size) : 0;

    RS_LOG(
        _logger,
        debug,
        _getLogFormatter(world_rsc.name),
        format(
            "Runtime settings:\n"
            "record_buffer_size: {}\n"
            "max_time: {}\n"
            "is_save_record: {}\n"
            "compute_accuracy: {}\n"
            "memory_accuracy: {}",
            this->record_buffer_size,
            max_time,
            sim_rsc.runtime.is_save_record,
            enumToString(sim_rsc.runtime.compute_accuracy),
            enumToString(sim_rsc.runtime.memory_accuracy)
        )
    );

    local_user = supervisor->admitLocalUser();
    auto handle = make_shared<RS_WorldUserHandle>(local_user);
    local_callback = make_shared<RS_WorldCallback>(world_rsc.name);

    // An endpoint that cannot be opened is a characterization the host cannot serve, so it ends the
    // world the way a bad characterization does rather than leaving the caller with a throw.
    if (sim_rsc.remote.is_enabled) {
        try {
            remote_server = make_shared<RS_WorldRemoteServer>(sim_rsc.remote, host_provider.get());
            remote_server->init();
            remote_server->start(world, supervisor);
        } catch (RS_BaseException &e) {
            world->setStatusAndStatusInfo(RSE_WORLD_END_FAILED_WITH_INVALID_CONFIG, e.what());
            RS_LOG(
                _logger,
                warn,
                _getLogFormatter(world->name),
                format("cannot be served: {}.", e.what())
            );
            remote_server = nullptr;
            return {handle, local_callback};
        }

        // The server outlives the world thread, which is joined before the server is freed, so the
        // held function reaches a server that is still there.
        remote_callback = make_shared<RS_WorldCallback>(world_rsc.name);
        remote_callback->setCallback([server = remote_server.get()](
                                         RBigFloat time, vector<RS_WorldController> controllers
                                     ) { server->exchange(time, controllers); });
    }

    is_running = true;
    executor_thread = make_unique<thread>([this, world_rsc = std::move(world_rsc), max_time]() {
        auto exec = RS_WorldExecutor(
            device_provider.get(), host_provider.get(), local_callback.get(), remote_callback.get()
        );
        _runWorld(world_rsc, exec, max_time);
    });

    return {handle, local_callback};
}

string RS_WorldCoordinator::_getLogFormatter(const std::string &world_name) {
    if (!world_name.empty()) {
        return format("World {} {{}}", world_name);
    } else
        return format("World {{}}");
}

bool RS_WorldCoordinator::_initWorld(
    const std::shared_ptr<RS_World> &world,
    const RSC_World &world_rsc
) {
    world->setStatusAndStatusInfo(RSE_WORLD_INITIALIZING, "");

    try {
        RS_Timer timer;
        RS_RSCValidator validator;
        validator.validate(world_rsc);
        RS_LOG(
            _logger,
            debug,
            _getLogFormatter(world->name),
            format("World validation takes {}", timer.elapsedTimeString())
        );
    } catch (RS_BaseException &e) {
        world->setStatusAndStatusInfo(RSE_WORLD_END_FAILED_WITH_INVALID_CONFIG, e.what());
        return false;
    }

    try {
        auto message_sink = [world_ptr = world.get()](
                                RSE_WorldMessageLevel level, const std::string &text
                            ) { world_ptr->message_log.postMessage(level, text); };
        world->kernel_manager->init(
            host_provider.get(), device_provider.get(), this->record_buffer_size, message_sink
        );
        world->kernel_manager->initKernel(world->simulation_memory_accuracy);
        world->io_manager->init(message_sink);
        supervisor->start();

        // Preload the pre-specified world as one transaction of the local user.
        RS_WorldSupervisorTransaction preload;
        std::vector<RS_WorldTask> preload_tasks;
        preload_tasks.push_back(
            preload.addCommand({RSE_WORLD_COMMAND_SET_SIMULATION, RS_Any(*world_rsc.simulation)})
        );
        for (auto &resource : world_rsc.resources) {
            preload_tasks.push_back(
                preload.addCommand({RSE_WORLD_COMMAND_ADD_RESOURCE, RS_Any(resource)})
            );
        }
        for (auto &essence : world_rsc.essences) {
            preload_tasks.push_back(
                preload.addCommand({RSE_WORLD_COMMAND_ADD_ESSENCE, RS_Any(essence)})
            );
        }
        for (auto &entity : world_rsc.entities) {
            preload_tasks.push_back(
                preload.addCommand({RSE_WORLD_COMMAND_ADD_ENTITY, RS_Any(entity)})
            );
        }
        for (auto &record : world_rsc.records) {
            preload_tasks.push_back(
                preload.addCommand({RSE_WORLD_COMMAND_ADD_RECORD, RS_Any(record)})
            );
        }
        for (auto &signal : world_rsc.signals) {
            preload_tasks.push_back(
                preload.addCommand({RSE_WORLD_COMMAND_ADD_SIGNAL, RS_Any(signal)})
            );
        }
        if (record_buffer_size != 0) {
            for (auto &recorder : world_rsc.recorders) {
                preload_tasks.push_back(
                    preload.addCommand({RSE_WORLD_COMMAND_ADD_RECORDER, RS_Any(recorder)})
                );
            }
        }
        for (auto &controller : world_rsc.controllers) {
            preload_tasks.push_back(
                preload.addCommand({RSE_WORLD_COMMAND_ADD_CONTROLLER, RS_Any(controller)})
            );
        }

        // Start paused when the world config asks for it. The world is not live yet, so this is
        // part of building it rather than a user's control of it.
        if (world_rsc.simulation->runtime.is_paused_on_start) {
            world->kernel_manager->pauseKernel();
        }

        local_user->submitTransaction(std::move(preload));
        for (RS_WorldTask &task : preload_tasks) task.waitForSuccess();
    } catch (RS_BaseException &e) {
        world->setStatusAndStatusInfo(RSE_WORLD_END_FAILED_WITH_INVALID_CONFIG, e.what());
        world->kernel_manager->terminateKernel();
        world->kernel_manager->freeKernel();
        world->kernel_manager->free();
        supervisor->stop();
        world->io_manager->free();
        return false;
    } catch (...) {
        world->setStatusAndStatusInfo(
            RSE_WORLD_END_FAILED_WITH_WORLD_COORDINATOR_EXCEPTION, "unknown error"
        );
        world->kernel_manager->terminateKernel();
        world->kernel_manager->freeKernel();
        world->kernel_manager->free();
        supervisor->stop();
        world->io_manager->free();
        return false;
    }
    return true;
}

void RS_WorldCoordinator::_runWorld(
    const RSC_World &world_rsc,
    RS_WorldExecutor &exec,
    RFloat max_time
) {
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "begin world initialization.");
    bool is_inited = _initWorld(world, world_rsc);
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "end world initialization.");

    if (!is_inited) {
        auto [status, status_info] = world->getStatusAndStatusInfo();
        RS_LOG(
            _logger,
            error,
            _getLogFormatter(world->name),
            format(
                "produced following error during initialization. "
                "The world will be skipped. \nError: {}.",
                status_info
            )
        );
        return;
    }

    auto &kernel = world->kernel_manager->kernel;
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "begin executor initialization.");
    exec.init(world.get());
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "end executor initialization.");

    world->setStatusAndStatusInfo(RSE_WORLD_RUNNING, "");

    RSE_WorldStatus end_status = RSE_WORLD_END_SUCCESS;
    while (kernel.getHostTime() < max_time) {
        if (!is_running || kernel.isStopConditionMet() || kernel.isTerminated()) {
            world->setStatusAndStatusInfo(RSE_WORLD_TERMINATING, "");
            RS_LOG(
                _logger,
                info,
                _getLogFormatter(world->name),
                format("ended at {}s.", kernel.getHostTime())
            );

            if (!kernel.isStopConditionMet()) {
                end_status = RSE_WORLD_END_TERMINATED;
            } else {
                end_status = RSE_WORLD_END_SUCCESS;
            }

            _flushWorldRecorders(world);
            break;
        }
        if (kernel.isPaused()) {
            if (world->status != RSE_WORLD_PAUSED) {
                world->setStatusAndStatusInfo(RSE_WORLD_PAUSED, "");
                RS_LOG(_logger, info, _getLogFormatter(world->name), "paused.");
            }
            exec.stepPaused();
            this_thread::sleep_for(chrono::milliseconds(10));
            continue;
        } else if (world->status == RSE_WORLD_PAUSED) {
            world->setStatusAndStatusInfo(RSE_WORLD_RUNNING, "");
            RS_LOG(_logger, info, _getLogFormatter(world->name), "resumed.");
        }

        if (!exec.step()) {
            end_status = RSE_WORLD_END_FAILED_WITH_SIMULATION_EXCEPTION;
            world->setStatusAndStatusInfo(RSE_WORLD_TERMINATING, "");
            RS_LOG(_logger, warn, _getLogFormatter(world->name), "has invalid solution.");

            _flushWorldRecorders(world);
            break;
        }

        if (record_buffer_size != 0 &&
            kernel.getExecutionCountOfEvent("record") == record_buffer_size) {
            kernel.clearExecutionCountOfEvent("record");
            _writeWorldRecorders(world);
        }
    }
    world->kernel_manager->terminateKernel();
    if (_recorder_write.isValid()) _recorder_write.wait();

    // The supervisor stops before the io manager, so every recorder a transaction still held is
    // back in the table or finished before the table is emptied.
    supervisor->stop();
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "supervisor stopped.");

    exec.free();
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "executor freed.");
    world->kernel_manager->freeKernel();
    world->kernel_manager->free();
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "kernel manager freed.");
    world->io_manager->free();
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "io manager freed.");
    world->setStatusAndStatusInfo(end_status, "");
}

void RS_WorldCoordinator::_writeWorldRecorders(const std::shared_ptr<RS_World> &world) {
    if (_recorder_write.isValid()) {
        RS_LOG(_logger, debug, _getLogFormatter(world->name), "record write end.");
        _recorder_write.wait();
    }

    // The records are copied out of the kernel's buffers before they are handed over, so the write
    // never reads a buffer the kernel still owns.
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "record write begin.");
    world->kernel_manager->syncRecorderRecords();
    _recorder_write = world->io_manager->writeRecords(world->kernel_manager->getRecorderRecords());
}

void RS_WorldCoordinator::_flushWorldRecorders(const std::shared_ptr<RS_World> &world) {
    // Flush twice to ensure all buffered records are drained.
    _writeWorldRecorders(world);
    _writeWorldRecorders(world);
    if (_recorder_write.isValid()) _recorder_write.wait();
}

}  // namespace rise
