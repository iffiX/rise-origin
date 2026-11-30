// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_WORKER_H
#define RS_WORLD_WORKER_H

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "rise_origin/core/common/rs_world_fault.h"
#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/core/common/rs_world_route.h"
#include "rise_origin/core/common/rs_world_transaction.h"
#include "rise_origin/core/rs_world_callback.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_def.h"
#include "rise_origin/rsc/rsc_simulation.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/concurrency/rs_thread_pool.h"
#include "rise_origin/utils/data/rs_any.h"
#include "rise_origin/utils/memory/rs_memory.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"
#include "rs_world_worker_partition.h"

namespace rise {

class RS_WorldExecutor;
class RS_WorldSentinel;
class RS_WorldSupervisor;

/**
 * @brief What a worker builds and runs its world from. The world's contents come through the
 *        sync, never this way.
 */
struct RS_WorldWorkerConfig {
    /// Name of the world.
    std::string name;

    /// Settings this run executes with.
    rsc::RSC_Simulation simulation;
};

/**
 * @brief What the supervisor loads a worker with before it steps.
 */
struct RS_WorldWorkerSync {
    /// The commands that build the worker's share of the world, in order.
    std::vector<RS_WorldCommand> commands;

    /// Simulated time the worker starts from.
    RBigFloat time = 0;

    /// Whether the worker starts paused.
    bool is_paused = false;
};

/**
 * @brief A worker's answer to a sync.
 */
struct RS_WorldWorkerSyncResult {
    /// Whether every command landed.
    bool is_success = false;

    /// Why the load failed, empty when it landed.
    std::string reason;

    /// One report per command, in command order.
    std::vector<RS_WorldCommandReport> reports;
};

/**
 * @brief Runs one world on one device: builds its kernel manager, io manager and executor, steps
 *        it on its own thread, and reports what happens up to the supervisor and the sentinel.
 * @details The worker holds no supervisor and no sentinel, only a weak reference to each, taken
 * in start. The servers reach it through the controller route the supervisor delivers, so it
 * holds no server at all. Its two managers are its participants. The supervisor reaches them by
 * participant type through the worker. Votes, messages and the world's status are posted up by
 * the worker's own threads. The stepping thread posts a fault up to the sentinel and waits for
 * the verdict. The worker registers with the supervisor and the sentinel at the end of start, is
 * loaded through sync, and ends only on a terminate or an exit permission.
 */
class RS_WorldWorker : public RS_WorldModule<RS_WorldWorker> {
   public:
    RS_WorldWorker();
    ~RS_WorldWorker() override;

    RS_WorldWorker(const RS_WorldWorker &) = delete;
    RS_WorldWorker &operator=(const RS_WorldWorker &) = delete;

    /*****************************************************************
     * Life methods
     *****************************************************************/
    /**
     * @brief Take the id, the device and the config, and build the managers, the executor and
     *        the two callbacks. Starts no thread.
     * @throws RS_InvalidArgumentException when the device does not exist.
     * @throws RS_BaseException when the kernel cannot be brought up.
     */
    void init(RIndex id, const RS_DeviceLocation &device, const RS_WorldWorkerConfig &config);

    /**
     * @brief Take the modules to report to, bind the callbacks to the controller route, start the
     *        managers and the four threads, then register with the sentinel and the supervisor.
     * @throws RS_ExecutionException when the worker already runs.
     */
    void start(
        RS_WorldModuleWeakReference<RS_WorldSupervisor> supervisor,
        RS_WorldModuleWeakReference<RS_WorldSentinel> sentinel
    );

    /**
     * @brief End the run where it stands, stop the managers, unbind the callbacks and give every
     *        module up. Idempotent.
     */
    void stop();

    /**
     * @brief Join every thread, then free the executor and the managers. Idempotent.
     */
    void free();

    /*****************************************************************
     * Transaction actions
     *****************************************************************/
    /**
     * @brief Queue a transaction on the participant. Returns at once.
     */
    void submitTransaction(
        RSE_WorldTransactionParticipantType participant_type,
        RS_WorldTransaction transaction
    );

    /**
     * @brief Let the participant flush the transaction it holds prepared. Returns at once.
     */
    void commitTransaction(RSE_WorldTransactionParticipantType participant_type, RBigIndex id);

    /**
     * @brief Let the participant roll back the transaction it holds prepared. Returns at once.
     */
    void rollbackTransaction(RSE_WorldTransactionParticipantType participant_type, RBigIndex id);

    /**
     * @brief Take the transactions back from the participant. Returns once none of them is held.
     */
    std::vector<RBigIndex> cancelTransactions(
        RSE_WorldTransactionParticipantType participant_type,
        const std::vector<RBigIndex> &ids
    );

    /**
     * @brief Remove the names from the participant outside any transaction. Returns once the
     *        removal has landed.
     */
    std::vector<RS_WorldCharacterizationName> purge(
        RSE_WorldTransactionParticipantType participant_type,
        const std::vector<RS_WorldCharacterizationName> &names
    );

    /*****************************************************************
     * Control actions
     *****************************************************************/
    /**
     * @brief Load the commands on the calling thread and let the stepping thread go. A worker is
     *        synced once; a load that fails leaves it unsynced.
     */
    RS_WorldWorkerSyncResult sync(const RS_WorldWorkerSync &sync);

    /**
     * @brief Pause the kernel. Waits for the running transaction to land.
     */
    void pause();

    /**
     * @brief Resume the kernel.
     */
    void resume();

    /**
     * @brief End the run with the status and the reason, stopping the kernel at once.
     */
    void terminate(RSE_WorldStatus end_status, const std::string &reason);

    /**
     * @brief Let a worker that ran to its end report its end status and leave.
     */
    void permitExit();

    /*****************************************************************
     * Verdict actions
     *****************************************************************/
    /**
     * @brief Hand the stepping thread the verdict on the fault report it waits on.
     */
    void deliverVerdict(const RS_WorldFaultVerdict &verdict);

    /*****************************************************************
     * Signal actions
     *****************************************************************/
    /**
     * @brief Write the signals into the kernel's controller signal buffers.
     */
    void
    deliverControllerSignals(RBigFloat time, const std::vector<RS_WorldControllerSignals> &signals);

    /*****************************************************************
     * Route actions
     *****************************************************************/
    /**
     * @brief Take the table that says which server each controller's records go to.
     */
    void deliverRouteOfController(const RS_WorldRouteOfController &route);

   private:
    RIndex _id = RS_NULL_INDEX;
    RS_DeviceLocation _device{};
    RS_WorldWorkerConfig _config;
    std::shared_ptr<logging::logger> _logger;
    std::shared_ptr<RS_MemoryProvider> _host_provider;
    std::shared_ptr<RS_MemoryProvider> _device_provider;
    std::shared_ptr<RS_WorldWorkerPartition> _world;
    std::unique_ptr<RS_WorldExecutor> _executor;

    /// Callbacks the executor drives the controllers through, bound to the route in start.
    std::shared_ptr<RS_WorldCallback> _local_callback;
    std::shared_ptr<RS_WorldCallback> _remote_callback;

    RS_WorldModuleWeakReference<RS_WorldSupervisor> _supervisor;
    RS_WorldModuleWeakReference<RS_WorldSentinel> _sentinel;

    /// Where each controller's records go, as the supervisor last delivered it.
    RS_WorldRouteOfController _route_of_controller;
    std::mutex _route_mutex;

    std::atomic<bool> _is_running{false};
    std::unique_ptr<std::thread> _executor_thread;

    /// Post each participant's votes up as they come.
    std::unique_ptr<std::thread> _kernel_vote_thread;
    std::unique_ptr<std::thread> _io_vote_thread;

    /// Posts the world's messages up as they are logged.
    std::unique_ptr<std::thread> _message_thread;

    /// The recorder write in flight on the io manager, waited on before the next one starts.
    RS_MultiFuture<void> _recorder_write;

    /// Next fault report id handed out.
    RBigIndex _next_fault_id = 0;

    /// When the runtime numbers were last reported up.
    std::chrono::steady_clock::time_point _last_info_report_time{};

    /// Wall clock time and world time at the last pace. The next pace measures from them.
    bool _is_wallclock_anchored = false;
    std::chrono::steady_clock::time_point _wallclock_anchor_time;
    RBigFloat _wallclock_anchor_sim_time = 0;

    /// Last delivered verdict. The stepping thread waits for it by fault id.
    RS_WorldFaultVerdict _verdict;
    std::mutex _verdict_mutex;
    std::condition_variable _verdict_cv;

    /// Where the run stands: synced, terminated with an end status, permitted to exit. The
    /// stepping thread waits on these.
    bool _is_synced = false;
    bool _is_terminated = false;
    bool _is_exit_permitted = false;
    RSE_WorldStatus _end_status = RSE_WORLD_END_TERMINATED;
    std::string _end_reason;
    std::mutex _run_mutex;
    std::condition_variable _run_cv;

    /**
     * @brief Wait for the sync, step the world until it ends, then report the end.
     */
    void _executeThreadFunc();

    /**
     * @brief Post every vote of one participant up until it closes, then report the closing.
     */
    void _voteThreadFunc(RSE_WorldTransactionParticipantType participant_type);

    /**
     * @brief Post every message the world logs up until the log closes.
     */
    void _messageThreadFunc();

    /**
     * @brief Block until the wall clock reaches the world's time, when the world is aligned to the
     *        wall clock. The two managers are stepped while it blocks.
     */
    void _paceToWallclock();

    /**
     * @brief Step the two managers until the time point, sleeping while they have no work to do.
     */
    void _stepManagersUntil(std::chrono::steady_clock::time_point end_time);

    /**
     * @brief Post the faults to the sentinel and wait for its verdict.
     */
    RS_WorldFaultVerdict _raiseFaults(std::vector<RS_WorldFault> faults);

    void _writeWorldRecorders();
    void _flushWorldRecorders();

    /**
     * @brief The manager a participant type names.
     * @throws RS_InvalidArgumentException when the type names none.
     */
    RS_WorldTransactionParticipant &_getParticipant(
        RSE_WorldTransactionParticipantType participant_type
    );

    /**
     * @brief Whether the world is running or paused.
     */
    bool _isWorldLive();

    std::string _getLogFormatter(const std::string &world_name = "");

    /**
     * @brief Set the world's status and post it up.
     */
    void _setWorldStatus(RSE_WorldStatus status, const std::string &status_info);

    /**
     * @brief Post the runtime numbers up once a second has passed since the last report.
     */
    void _reportWorldInfo();

    /**
     * @brief Post the controllers the route sends to the local server, when there are any.
     */
    void
    _reportControllersToLocalServer(RBigFloat time, std::vector<RS_WorldController> controllers);

    /**
     * @brief Post each remote server the controllers the route sends to it, an empty step to a
     *        server that gets none.
     */
    void
    _reportControllersToRemoteServers(RBigFloat time, std::vector<RS_WorldController> controllers);
};

}  // namespace rise

#endif  // RS_WORLD_WORKER_H
