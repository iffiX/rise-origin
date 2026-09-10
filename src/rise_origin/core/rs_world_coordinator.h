// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_COORDINATOR_H
#define RS_WORLD_COORDINATOR_H

#include <atomic>
#include <utility>
#include <vector>

#include "rise_origin/core/handle/rs_world_user_handle.h"
#include "rise_origin/core/rs_world.h"
#include "rise_origin/core/rs_world_callback.h"
#include "rise_origin/core/supervisor/rs_world_supervisor.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/concurrency/rs_thread_pool.h"
#include "rise_origin/utils/memory/rs_memory.h"
#include "rise_origin/utils/rs_logging.h"

namespace rise {

class RS_WorldExecutor;
class RS_WorldRemoteServer;

class RS_WorldCoordinator {
   public:
    /*****************************************************************
     * Data
     *****************************************************************/
    RS_DeviceLocation device{};
    RSize record_buffer_size = 0;
    std::unique_ptr<std::thread> executor_thread{nullptr};
    std::atomic<bool> is_running{false};
    std::shared_ptr<RS_World> world;
    std::shared_ptr<RS_WorldSupervisor> supervisor;
    std::shared_ptr<RS_WorldSupervisorUser> local_user;
    std::shared_ptr<RS_MemoryProvider> host_provider;
    std::shared_ptr<RS_MemoryProvider> device_provider;
    std::shared_ptr<RS_WorldCallback> local_callback;
    std::shared_ptr<RS_WorldCallback> remote_callback;
    std::shared_ptr<RS_WorldRemoteServer> remote_server;

    /*****************************************************************
     * Methods
     *****************************************************************/
    // Note: any sink to be used in the world needs to be added before calling init()
    // Note: the "root" spdlog logger should be registered before calling init()
    /**
     * @brief Create a new instance of the world coordinator.
     * @param device Device of the world coordinator.
     * @throws RS_InvalidArgumentException when the device does not exist.
     */
    explicit RS_WorldCoordinator(const RS_DeviceLocation &device = {RSE_DEVICE_TYPE_CPU, 0});

    // Copy constructor is deleted
    RS_WorldCoordinator(const RS_WorldCoordinator &) = delete;

    /**
     * @brief Take the logger and the memory providers the coordinator holds for its whole life.
     * @throws Nothing.
     */
    void init();

    /**
     * @brief Start a world, returning once it is running.
     * @param world_rsc The characterization defining the world.
     * @return The world handle and the rebindable world callback the engine drives each step.
     * @note Execution settings (time stepping, record buffer size, max time, save flag,
     *       compute/memory accuracy) are read from world_rsc.simulation.
     * @note world_rsc must be validated before used by RS_WorldCoordinator.
     * @note A world the host cannot build or serve ends with a failed status and its reason rather
     *       than throwing, so a returned handle may already report the end.
     * @throws RS_ExecutionException when this coordinator already runs a world.
     */
    std::pair<std::shared_ptr<RS_WorldUserHandle>, std::shared_ptr<RS_WorldCallback>> start(
        rsc::RSC_World world_rsc
    );

    /**
     * @brief Ask the world to end, leaving its thread to finish what it holds.
     * @throws Nothing.
     */
    void stop();

    /**
     * @brief Join the world's thread, then give up everything it held.
     * @throws Nothing.
     */
    void free();

   private:
    // Initialized in init()
    std::shared_ptr<logging::logger> _logger;

    /// The recorder write in flight on the io manager, waited on before the next one starts.
    RS_MultiFuture<void> _recorder_write;

    std::string _getLogFormatter(const std::string &world_name = "");

    bool _initWorld(const std::shared_ptr<RS_World> &world, const rsc::RSC_World &world_rsc);
    void _runWorld(const rsc::RSC_World &world_rsc, RS_WorldExecutor &exec, RFloat max_time);

    void _writeWorldRecorders(const std::shared_ptr<RS_World> &world);
    void _flushWorldRecorders(const std::shared_ptr<RS_World> &world);
};

}  // namespace rise

#endif  // RS_WORLD_COORDINATOR_H
