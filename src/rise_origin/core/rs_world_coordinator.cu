// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "rs_world_coordinator.h"

#include <memory>
#include <thread>
#include <utility>

#include "rise_origin/core/executor/rs_world_executor.h"
#include "rise_origin/core/kernel/rs_kernel_manager.h"
#include "rise_origin/core/remote/rs_world_remote_server.h"
#include "rise_origin/utils/rs_exception.h"
#include "rise_origin/utils/rs_iterators.h"
#include "rise_origin/utils/string/rs_format.h"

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
        world = nullptr;
        host_provider = nullptr;
        device_provider = nullptr;
        RS_LOG(_logger, info, "World coordinator freed.");
    }
}

std::pair<std::shared_ptr<RS_WorldLocalHandle>, std::shared_ptr<RS_WorldCallback>>
RS_WorldCoordinator::start(RSC_World world_rsc) {
    if (executor_thread)
        RS_THROW(RS_ExecutionException("A world is already run by the world coordinator."));

    // Execution settings live in the world's simulation sub-characterization. The executor caches
    // the per-step ones in its init(); here we only need the coordinator-level ones.
    const RSC_Simulation &sim_rsc = world_rsc.simulation;
    RFloat max_time = sim_rsc.runtime.max_time;

    world = make_shared<RS_World>();
    world->kernel_manager = make_shared<RS_KernelManager>();
    world->setStatusAndStatusInfo(RSE_WORLD_UNINITIALIZED, "");
    world->name = world_rsc.name;
    world->simulation_memory_accuracy = sim_rsc.runtime.memory_accuracy;

    // One profile builds the database, so a real database later is one more constructor here. It
    // is built for every world, since the host records what it holds in it whether or not the
    // world is served.
    sim_rsc.user.authentication.visit([this](const auto &held) {
        world->user_database = std::make_unique<RS_WorldUserDatabase>(held);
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

    RS_WorldLocalHandle::takeInitialOwnership(world, world_rsc);
    auto handle = make_shared<RS_WorldLocalHandle>(world);
    local_callback = make_shared<RS_WorldCallback>(world_rsc.name);

    // An endpoint that cannot be opened is a characterization the host cannot serve, so it ends the
    // world the way a bad characterization does rather than leaving the caller with a throw.
    if (sim_rsc.remote.is_enabled) {
        try {
            remote_server = make_shared<RS_WorldRemoteServer>(sim_rsc.remote, host_provider.get());
            remote_server->init();
            remote_server->start(world);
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
        world->validator.validate(world_rsc);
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
        world->kernel_manager->init(
            host_provider.get(),
            device_provider.get(),
            this->record_buffer_size,
            [world_ptr = world.get()](RSE_WorldMessageLevel level, const std::string &text) {
                world_ptr->postMessage(level, text);
            }
        );

        world->kernel_manager->initKernel(world->simulation_memory_accuracy);

        // The preload is queued in one go and waited on at the end.
        std::vector<RS_WorldTask> preload_tasks;
        preload_tasks.push_back(world->kernel_manager->setSimulationRSC(world_rsc.simulation));

        // Start paused when the world config asks for it.
        if (world_rsc.simulation->runtime.is_paused_on_start) {
            world->kernel_manager->pauseKernel();
        }

        // Order matters — providers before consumers:
        //   resources (textures) -> essences (materials reference textures)
        //   essences -> entities (structures/floor reference materials)
        //   entities -> records / controllers / signals (which reference entities)
        for (auto &resource : world_rsc.resources) {
            preload_tasks.push_back(world->kernel_manager->addResource(resource));
        }
        for (auto &essence : world_rsc.essences) {
            preload_tasks.push_back(world->kernel_manager->addEssence(essence));
        }
        for (auto &entity : world_rsc.entities) {
            preload_tasks.push_back(world->kernel_manager->addEntity(entity));
        }
        for (auto &record : world_rsc.records) {
            preload_tasks.push_back(world->kernel_manager->addRecord(record));
        }
        for (auto &signal : world_rsc.signals) {
            preload_tasks.push_back(world->kernel_manager->addSignal(signal));
        }

        world->kernel_manager->syncCommandExecution();
        for (RS_WorldTask &task : preload_tasks) task.waitForSuccess();
    } catch (RS_BaseException &e) {
        world->setStatusAndStatusInfo(RSE_WORLD_END_FAILED_WITH_INVALID_CONFIG, e.what());
        world->kernel_manager->terminateKernel();
        world->kernel_manager->freeKernel();
        world->kernel_manager->free();
        return false;
    } catch (...) {
        world->setStatusAndStatusInfo(
            RSE_WORLD_END_FAILED_WITH_WORLD_COORDINATOR_EXCEPTION, "unknown error"
        );
        world->kernel_manager->terminateKernel();
        world->kernel_manager->freeKernel();
        world->kernel_manager->free();
        return false;
    }

    for (auto &controller : world_rsc.controllers) {
        world->addController(controller);
    }

    if (record_buffer_size != 0) {
        for (auto &recorder : world_rsc.recorders) {
            world->addRecorder(recorder);
        }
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
            _syncWorldRecorders(world);
        }
    }
    world->kernel_manager->terminateKernel();

    world->waitForRecorderSync();
    _finishWorldRecorders(world);

    exec.free();
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "executor freed.");
    world->kernel_manager->freeKernel();
    world->kernel_manager->free();
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "kernel manager freed.");
    world->setStatusAndStatusInfo(end_status, "");
}

void RS_WorldCoordinator::_syncWorldRecorders(const std::shared_ptr<RS_World> &world) {
    world->waitForRecorderSync();

    RS_LOG(_logger, debug, _getLogFormatter(world->name), "record sync begin.");
    world->kernel_manager->syncRecorderRecords();

    world->beginRecorderSync();
    thread_pool.detachTask([this, world]() {
        try {
            _writeWorldRecorders(world);
        } catch (const std::exception &failure) {
            RS_LOG(
                _logger,
                error,
                _getLogFormatter(world->name),
                format("record sync failed: {}.", failure.what())
            );
        }
        world->endRecorderSync();
    });
}

void RS_WorldCoordinator::_writeWorldRecorders(const std::shared_ptr<RS_World> &world) {
    RS_KernelManagerCommandExecutionGuard guard(world->kernel_manager.get());
    world->kernel_manager->waitForRecorderRecordsSync();

    // Snapshot recorder shared_ptrs under lock so the parallel loop can run without holding
    // the mutex (recorder lifetime kept alive by the snapshot).
    std::vector<std::shared_ptr<RS_WorldRecorder>> recorders;
    {
        std::lock_guard lock(world->recorders_mutex);
        recorders.reserve(world->recorders.size());
        for (auto &[_, entry] : world->recorders) recorders.push_back(entry.second);
    }
    if (recorders.empty()) return;

    auto structure_voxel_records = world->kernel_manager->getRecorderStructureVoxelRecords();
    thread_pool
        .submitLoop(
            0,
            recorders.size(),
            [&](RIndex i) {
                const auto &recorder = recorders[i];
                auto it = structure_voxel_records.find(recorder->getName());
                if (it == structure_voxel_records.end()) return;
                for (auto &&[structure_name, records] : it->second.structure_records)
                    recorder->syncStructureVoxelRecords(structure_name, records);
            }
        )
        .wait();

    auto camera_perspective_records = world->kernel_manager->getRecorderCameraPerspectiveRecords();
    thread_pool
        .submitLoop(
            0,
            recorders.size(),
            [&](RIndex i) {
                const auto &recorder = recorders[i];
                auto it = camera_perspective_records.find(recorder->getName());
                if (it == camera_perspective_records.end()) return;
                for (auto &&[camera_name, records] : it->second.camera_records)
                    recorder->syncCameraPerspectiveRecords(camera_name, records);
            }
        )
        .wait();

    auto camera_stereo_records = world->kernel_manager->getRecorderCameraStereoRecords();
    thread_pool
        .submitLoop(
            0,
            recorders.size(),
            [&](RIndex i) {
                const auto &recorder = recorders[i];
                auto it = camera_stereo_records.find(recorder->getName());
                if (it == camera_stereo_records.end()) return;
                for (auto &&[camera_name, records] : it->second.camera_records)
                    recorder->syncCameraStereoRecords(camera_name, records);
            }
        )
        .wait();

    auto ray_sensor_records = world->kernel_manager->getRecorderRaySensorRecords();
    thread_pool
        .submitLoop(
            0,
            recorders.size(),
            [&](RIndex i) {
                const auto &recorder = recorders[i];
                auto it = ray_sensor_records.find(recorder->getName());
                if (it == ray_sensor_records.end()) return;
                for (auto &&[sensor_name, records] : it->second.ray_sensor_records)
                    recorder->syncRaySensorRecords(sensor_name, records);
            }
        )
        .wait();

    auto intersect_region_records = world->kernel_manager->getRecorderIntersectRegionRecords();
    thread_pool
        .submitLoop(
            0,
            recorders.size(),
            [&](RIndex i) {
                const auto &recorder = recorders[i];
                auto it = intersect_region_records.find(recorder->getName());
                if (it == intersect_region_records.end()) return;
                for (auto &&[region_name, records] : it->second.intersect_region_records)
                    recorder->syncIntersectRegionRecords(region_name, records);
            }
        )
        .wait();
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "record sync finished.");
}

void RS_WorldCoordinator::_flushWorldRecorders(const std::shared_ptr<RS_World> &world) {
    // Flush twice to ensure all buffered records are drained.
    _syncWorldRecorders(world);
    _syncWorldRecorders(world);
    world->waitForRecorderSync();
}

void RS_WorldCoordinator::_finishWorldRecorders(const std::shared_ptr<RS_World> &world) {
    std::vector<std::shared_ptr<RS_WorldRecorder>> recorders;
    {
        std::lock_guard lock(world->recorders_mutex);
        recorders.reserve(world->recorders.size());
        for (auto &[_, entry] : world->recorders) recorders.push_back(entry.second);
        world->recorders.clear();
    }
    if (recorders.empty()) return;
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "finalizing recorders.");
    thread_pool.submitLoop(0, recorders.size(), [&](RIndex i) { recorders[i]->finish(); }).wait();
    RS_LOG(_logger, debug, _getLogFormatter(world->name), "recorders finalized.");
}

}  // namespace rise
