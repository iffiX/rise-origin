// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_MANAGER_H
#define RS_KERNEL_MANAGER_H

#include <atomic>
#include <functional>
#include <future>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "rise_origin/core/common/rs_world_module.h"
#include "rise_origin/core/common/rs_world_record_batch.h"
#include "rise_origin/core/common/rs_world_transaction.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/core/rs_world_signal.h"
#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/concurrency/rs_mailbox.h"
#include "rise_origin/utils/concurrency/rs_thread_pool.h"
#include "rise_origin/utils/data/rs_any.h"
#include "rise_origin/utils/memory/rs_memory.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_logging.h"
#include "rs_kernel.h"
#include "rs_kernel_camera_perspective_manager.h"
#include "rs_kernel_camera_stereo_manager.h"
#include "rs_kernel_cosmic_background_manager.h"
#include "rs_kernel_entity_manager.h"
#include "rs_kernel_floor_manager.h"
#include "rs_kernel_force_manager.h"
#include "rs_kernel_id_manager.h"
#include "rs_kernel_id_registration.h"
#include "rs_kernel_intersect_region_manager.h"
#include "rs_kernel_material_manager.h"
#include "rs_kernel_ray_sensor_manager.h"
#include "rs_kernel_spatial_manager.h"
#include "rs_kernel_structure_voxel_manager.h"
#include "rs_kernel_texture_manager.h"
#include "rs_kernel_torque_manager.h"
#include "rs_kernel_transform_manager.h"

namespace rise {

/**
 * @brief Which manager kind a staged commit targets; selects the map the flush dispatches to.
 */
RS_ENUM(
    RSE_KernelManagerType,
    RIndex,
    (RSE_KERNEL_MANAGER_STRUCTURE_VOXEL, 0),
    (RSE_KERNEL_MANAGER_CAMERA_PERSPECTIVE, 1),
    (RSE_KERNEL_MANAGER_CAMERA_STEREO, 2),
    (RSE_KERNEL_MANAGER_RAY_SENSOR, 3),
    (RSE_KERNEL_MANAGER_FLOOR, 4),
    (RSE_KERNEL_MANAGER_COSMIC_BACKGROUND, 5),
    (RSE_KERNEL_MANAGER_FORCE, 6),
    (RSE_KERNEL_MANAGER_TORQUE, 7),
    (RSE_KERNEL_MANAGER_TRANSFORM, 8),
    (RSE_KERNEL_MANAGER_INTERSECT_REGION, 9)
)

/**
 * @brief Kind of a change a transaction records now and performs at its flush.
 */
RS_ENUM(
    RSE_KernelPendingChangeType,
    RIndex,
    (RSE_KERNEL_PENDING_CHANGE_COMMIT, 0),
    (RSE_KERNEL_PENDING_CHANGE_DECOMMIT, 1),
    (RSE_KERNEL_PENDING_CHANGE_FREEZE, 2),
    (RSE_KERNEL_PENDING_CHANGE_UNFREEZE, 3),
    (RSE_KERNEL_PENDING_CHANGE_SET_SIMULATION, 4)
)

/**
 * @brief Stage of a transaction the kernel manager runs.
 */
RS_ENUM(
    RSE_KernelTransactionStage,
    RIndex,
    (RSE_KERNEL_TRANSACTION_QUEUED, 0),
    (RSE_KERNEL_TRANSACTION_PREPARING, 1),
    (RSE_KERNEL_TRANSACTION_BUILDING, 2),
    (RSE_KERNEL_TRANSACTION_PREPARED, 3)
)

/**
 * @brief Per-controller I/O bundle assembled by the kernel manager (keyed by name).
 */
struct RS_KernelControllerBundle {
    std::vector<RS_WorldRecordVariant> records;
    std::vector<RS_WorldSignalVariant> signals;
};

/**
 * @brief Owner of the kernel and of every sub manager that holds one characterization.
 * @details Work on a characterization splits in two phases. Prepare is the sub manager's
 * constructor and its build: it resolves references, checks limits and geometry, takes its gid
 * registrations and allocates its buffers, all before the kernel context is touched. Commit is what
 * runs inside the kernel data critical zone, where the built form reaches the context.
 *
 * Who throws follows from that split, and there are five rules.
 *
 * 1. A sub manager *ONLY* throws while it is being built. Its constructor and its build raise
 *    RS_InvalidCharacterizationException for anything wrong with the characterization it was
 *    handed, a reference that does not resolve, a limit exceeded, geometry outside the world range.
 *    A build that fails on its own terms raises something else, RS_ExecutionException when a host
 *    job will not finish. The command that built it catches either and fails its task.
 * 2. A built sub manager *NEVER* throws. Commit, decommit, reference, dereference and every getter
 *    do the work or log, since they run on the stepping thread and in destructors, where a throw
 *    ends the process.
 * 3. A registration or a shared manager's reference object throws in its constructor, for the same
 *    reason as rule 1: it is built during another sub manager's prepare, so its refusal is that
 *    manager's characterization being wrong. Releasing one *NEVER* throws.
 * 4. A shared manager, the material manager and the texture manager today, throws wherever it
 *    refuses, because it is called both from a handle command and from a sub manager's prepare. A
 *    refusal during prepare is the characterization being wrong; a refusal on a handle command is
 *    that call being wrong. Every shared manager that comes later, the particle manager among them,
 *    holds to the same rule.
 * 5. This manager throws where a handle call asked it to: a find, a remove or a freeze on a name
 *    that is not there, and a name that is already taken. Purging a structure, deregistering a gid
 *    and freeing the kernel log instead.
 *
 * Rule 2 has two exceptions, both queries on a built structure voxel manager:
 * getRigidBodyPositionFromRelativeAnchor and getSegmentPhysicalType throw
 * RS_InvalidArgumentException when their arguments name nothing. Their callers are other sub
 * managers under construction, so they are safe to call during a prepare and nowhere else. A caller
 * on the executor thread would take the throw where nothing catches it.
 */
class RS_KernelManager : public RS_WorldTransactionParticipant {
   public:
    std::atomic<bool> is_kernel_inited = {false};
    RS_Kernel kernel;

    /*****************************************************************
     * Life methods
     *****************************************************************/
    /**
     * @brief Take the providers, allocate the context and apply the simulation characterization.
     *        Starts no thread.
     * @param max_build_task_num How many transactions may build a sub manager at the same time.
     * @param max_active_task_num How many transactions may be started and not yet flushed or
     *        rolled back at the same time.
     * @param max_task_threads How many threads one build, or one record copy, may use.
     */
    void init(
        RS_MemoryProvider *host_provider,
        RS_MemoryProvider *device_provider,
        const rsc::RSC_Simulation &simulation,
        std::function<void(RSE_WorldMessageLevel, const std::string &)> message_sink = {},
        RSize max_build_task_num = 2,
        RSize max_active_task_num = 4,
        RSize max_task_threads = 8
    );

    /**
     * @brief Start nothing. The kernel manager has no thread of its own.
     */
    void start();

    /**
     * @brief Request the kernel to terminate, roll back every running transaction without a
     *        report and close the mailboxes. Idempotent.
     */
    void stop();

    /**
     * @brief Free every sub manager and the context. Idempotent.
     */
    void free();

    /**
     * @brief Run the commands to completion on the calling thread, prepare and flush in one go,
     *        and return a report per command. The first failure rolls the whole load back.
     * @details For loading a world that no transaction has reached yet. Nothing votes and nothing
     * waits for a decision.
     */
    std::vector<RS_WorldCommandReport> load(const std::vector<RS_WorldCommand> &commands);

    /*****************************************************************
     * Kernel management methods
     *****************************************************************/
    /**
     * @brief Mark the host kernel as modified so the next sync pushes it to the device.
     */
    void markKernelModified();

    /**
     * @brief Whether the host kernel has been modified since the last sync.
     */
    [[nodiscard]] bool isKernelModified() const;

    /**
     * @brief If modified, drain the device stream and push the kernel struct to device, clearing
     * the modified flag.
     */
    void syncKernelIfNeeded();

    /*****************************************************************
     * Record and signal methods
     *****************************************************************/
    void syncRecorderRecords();
    void waitForRecorderRecordsSync();

    /**
     * @brief Copy every recorder's records of the last sync out of the managers into one batch,
     * frame by frame on the thread pool, so the batch is written while the kernel goes on.
     */
    RS_WorldRecordBatch getRecorderRecords();

    void syncControllerRecords(
        const std::unordered_map<std::string, RS_DeviceLocation> &controller_devices
    );
    void syncControllerSignals(
        const std::unordered_map<std::string, RS_DeviceLocation> &controller_devices
    );

    /**
     * @brief Collect every controller's records and signals, keyed by controller name, including
     * an empty bundle for each mapped name so idle controllers still appear. Each record and
     * signal is placed on the device the controller_devices map resolves for its controller.
     */
    std::unordered_map<std::string, RS_KernelControllerBundle> getControllerSignalsAndRecords(
        const std::unordered_map<std::string, RS_DeviceLocation> &controller_devices
    );

    /**
     * @brief Copy every delivered signal into the host signal of the same controller and place.
     *        A controller whose signal count differs is skipped and logged.
     */
    void setControllerSignals(
        const std::vector<RS_WorldControllerSignals> &signals,
        const std::unordered_map<std::string, RS_DeviceLocation> &controller_devices
    );

    /**
     * @brief After transform signals are applied, raise the static voxel moved flag for any that
     *        moved static voxels and reset each transform host signal to identity.
     * @details Called by the stepping thread only.
     */
    void finalizeTransformSignals();

    /**
     * @brief Copy every region's current membership record into its recorder frames.
     * @details Called by the stepping thread only.
     */
    void storeIntersectRegionRecorderRecords();

    /**
     * @brief Copy every region's current membership record into its controller buffer.
     * @details Called by the stepping thread only.
     */
    void storeIntersectRegionControllerRecords();

    /**
     * @brief Route the record-wid-major unique membership pairs to the owning region managers.
     * A single host scan finds each record's contiguous run and hands it to that manager.
     * @details Called by the stepping thread only.
     */
    void setIntersectRegionRecords(const std::vector<logic::RS_IntersectRegionPair> &pairs);

    /*****************************************************************
     * Executor methods
     *****************************************************************/
    /**
     * @brief Wids of every structure that can move a voxel, rebuilt only when the structure set
     * changes. The sentinel reads it to pick each structure's world range.
     */
    const std::unordered_set<RIndex> &getDynamicStructureWids();

    /**
     * @brief Mark the voxel partition modified so the next step rebuilds the dynamic voxel BVH.
     */
    void markVoxelPartitionModified();

    /**
     * @brief Whether the voxel partition changed since the last dynamic voxel BVH rebuild.
     */
    [[nodiscard]] bool isVoxelPartitionModified() const;

    /**
     * @brief Clear the voxel partition modified flag after a dynamic voxel BVH rebuild.
     */
    void clearVoxelPartitionModified();

    /**
     * @brief Mark the rigid body partition modified so the next step rebuilds the dynamic subset.
     */
    void markRigidBodyPartitionModified();

    /**
     * @brief Whether the rigid body partition changed since the last dynamic subset rebuild.
     */
    [[nodiscard]] bool isRigidBodyPartitionModified() const;

    /**
     * @brief Clear the rigid body partition modified flag after a dynamic subset rebuild.
     */
    void clearRigidBodyPartitionModified();

    /**
     * @brief Mark static voxels moved so the next step rebuilds the static voxel BVH.
     */
    void markStaticVoxelMoved();

    /**
     * @brief Whether static voxels moved since the last static voxel BVH rebuild.
     */
    [[nodiscard]] bool isStaticVoxelMoved() const;

    /**
     * @brief Clear the static voxel moved flag after a static voxel BVH rebuild.
     */
    void clearStaticVoxelMoved();

    /**
     * @brief Mark the floor triangles modified so the next step rebuilds the floor triangle BVH.
     */
    void markFloorTriangleModified();

    /**
     * @brief Whether the floor triangles changed since the last floor triangle BVH rebuild.
     */
    [[nodiscard]] bool isFloorTriangleModified() const;

    /**
     * @brief Clear the floor triangle modified flag after a floor triangle BVH rebuild.
     */
    void clearFloorTriangleModified();

    /**
     * @brief Returns the name of the entity with the wid, empty when there is none.
     */
    std::string findEntityName(RIndex wid);

    /*****************************************************************
     * Worker methods
     *****************************************************************/
    std::string getInfo(const std::string &info_name);

    /**
     * @brief The reason the kernel stopped on a corrupted context, empty while it is sound.
     */
    [[nodiscard]] const std::string &getBrokenReason() const;

    /**
     * @brief Request the kernel to pause or to resume. The stepping thread applies the request at
     *        its next step.
     */
    void pauseKernel();
    void resumeKernel();

    /**
     * @brief Apply the pause, resume and terminate requests, then run slices of the running
     *        transactions until the time budget in seconds is used or none has work to do.
     * @details Called by the stepping thread only. A slice is one command, one build started or
     * collected, one flush or one rollback. At least one slice runs when a transaction has work to
     * do.
     */
    void step(RBigFloat time_budget);

    /**
     * @brief Post one transaction to prepare. Returns at once. A stopped manager drops it.
     */
    void submitTransaction(RS_WorldTransaction transaction) override;

    /**
     * @brief Block until a transaction is prepared or refused, then take its report. Returns false
     *        once the report mailbox is closed and empty.
     */
    bool takeTransactionReport(RS_WorldTransactionReport &report) override;

    /**
     * @brief Post the decision to flush a prepared transaction. Returns at once.
     */
    void commitTransaction(RBigIndex id) override;

    /**
     * @brief Post the decision to roll back a prepared transaction. Returns at once.
     */
    void rollbackTransaction(RBigIndex id) override;

    /**
     * @brief Take back the transactions whatever state they are in, and return once none of them
     *        remains: a queued one is refused, a preparing one is rolled back once its running
     *        build has ended, a prepared one is rolled back.
     * @return The ids actually taken back.
     */
    std::vector<RBigIndex> cancelTransactions(const std::vector<RBigIndex> &ids) override;

    /**
     * @brief Remove the named characterizations and every signal, camera, ray sensor and record
     *        built on a structure among them, outside any transaction, in one flush.
     * @details Called by the stepping thread only. Every decided transaction is flushed or rolled
     * back first.
     * @return Every name removed, dependents among them.
     */
    std::vector<RS_WorldCharacterizationName> purge(
        const std::vector<RS_WorldCharacterizationName> &names
    ) override;

    /****************************************************************
     * Data manager methods
     ****************************************************************/
    RS_MemoryProvider *getDeviceProvider() const;
    RS_MemoryProvider *getHostProvider() const;
    std::shared_ptr<logging::logger> getLogger() const;
    RSize getKernelRecordBufferFrameNum() const;

    /**
     * @brief Number of threads the build of a sub manager may use.
     */
    RSize getMaxTaskThreads() const;

    //----------------------------------------------------------------
    // Singleton data managers
    //----------------------------------------------------------------
    RS_KernelIdManager &getKernelIdManager();
    RS_KernelSpatialManager &getKernelSpatialManager();
    RS_KernelTextureManager &getKernelTextureManager();
    RS_KernelMaterialManager &getKernelMaterialManager();
    const std::unique_ptr<RS_KernelCosmicBackgroundManager> &
    getKernelCosmicBackgroundManager() const;
    const std::unique_ptr<RS_KernelFloorManager> &getKernelFloorManager() const;

    //----------------------------------------------------------------
    // Name-keyed data managers
    //----------------------------------------------------------------
    std::unordered_map<std::string, std::unique_ptr<RS_KernelStructureVoxelManager>> &
    getKernelStructureVoxelManagers();
    std::unordered_map<std::string, std::unique_ptr<RS_KernelCameraPerspectiveManager>> &
    getKernelCameraPerspectiveManagers();
    std::unordered_map<std::string, std::unique_ptr<RS_KernelCameraStereoManager>> &
    getKernelCameraStereoManagers();
    std::unordered_map<std::string, std::unique_ptr<RS_KernelRaySensorManager>> &
    getKernelRaySensorManagers();
    std::unordered_map<std::string, std::unique_ptr<RS_KernelForceManager>> &
    getKernelForceManagers();
    std::unordered_map<std::string, std::unique_ptr<RS_KernelTorqueManager>> &
    getKernelTorqueManagers();
    std::unordered_map<std::string, std::unique_ptr<RS_KernelTransformManager>> &
    getKernelTransformManagers();
    std::unordered_map<std::string, std::unique_ptr<RS_KernelIntersectRegionManager>> &
    getKernelIntersectRegionManagers();

    /**
     * @brief Whether a kernel context critical zone is currently entered but not exited.
     */
    bool isInKernelDataCriticalZone() const;

    /**
     * @brief Mark the start of a non-local kernel context mutation.
     * @details A sub-manager calls this immediately before its first ctx mutation and
     * exitKernelDataCriticalZone() immediately after the last; exit is only reached on success, so
     * an exception escaping the bracket leaves the depth nonzero, signalling an unrecoverable
     * failure. The depth counter supports nested ctx regions.
     */
    void enterKernelDataCriticalZone();

    /**
     * @brief Exit the entered kernel context critical zone.
     */
    void exitKernelDataCriticalZone();

   private:
    /*****************************************************************
     * Types
     *****************************************************************/
    /// One change a transaction records now and performs at its flush.
    struct PendingChange {
        /// Kind of the change.
        RSE_KernelPendingChangeType type = RSE_KERNEL_PENDING_CHANGE_COMMIT;

        /// Kind of the manager the change is about.
        RSE_KernelManagerType manager_type = RSE_KERNEL_MANAGER_STRUCTURE_VOXEL;

        /// Name of the manager the change is about.
        std::string name;

        /// The manager the change is about, owned by its map or by the retired list.
        RS_KernelDataManager *manager = nullptr;

        /// The simulation to apply, for a set simulation change.
        rsc::RSC_Simulation simulation;
    };

    /// A manager a transaction removed from its map, kept until the flush decommits it.
    struct RetiredManager {
        /// Kind of the manager.
        RSE_KernelManagerType type = RSE_KERNEL_MANAGER_STRUCTURE_VOXEL;

        /// Name of the manager.
        std::string name;

        /// The manager.
        std::unique_ptr<RS_KernelDataManager> manager;
    };

    /// A decision of the supervisor on a transaction.
    struct TransactionDecision {
        /// Id of the transaction.
        RBigIndex id = RS_NULL_BIG_INDEX;

        /// The decision.
        RSE_WorldTransactionDecision decision = RSE_WORLD_TRANSACTION_DECISION_NONE;
    };

    /// Everything one transaction holds while it runs, dropped when it has landed.
    struct StagingTransaction {
        /// Changes in the order they were recorded.
        std::vector<PendingChange> pending_changes;

        /// Managers the decommit changes point at.
        std::vector<RetiredManager> retired_managers;

        /// The manager the last command constructed, until its build is done.
        RS_KernelDataManager *building_manager = nullptr;
    };

    /// A transaction from its arrival until it is flushed or rolled back.
    struct RunningTransaction {
        /// The transaction as the supervisor submitted it.
        RS_WorldTransaction transaction;

        /// Changes its commands recorded so far.
        StagingTransaction staging;

        /// Report of the commands run so far.
        RS_WorldTransactionReport report;

        /// Stage the transaction is in.
        RSE_KernelTransactionStage stage = RSE_KERNEL_TRANSACTION_QUEUED;

        /// Index of the command to run next.
        RIndex next_command_index = 0;

        /// Whether a command changes a resource or an essence, so the transaction runs alone.
        bool is_exclusive = false;

        /// Decision of the supervisor, none until it arrives.
        RSE_WorldTransactionDecision decision = RSE_WORLD_TRANSACTION_DECISION_NONE;

        /// The build of the manager its last command constructed, invalid when no build is running.
        std::future<void> build_future;
    };

    /*****************************************************************
     * Data
     *****************************************************************/
    RS_MemoryProvider *_device_provider = nullptr;
    RS_MemoryProvider *_host_provider = nullptr;
    std::shared_ptr<logging::logger> _logger;
    std::shared_ptr<RS_ThreadPool> _thread_pool;

    /// Number of transactions that may build a sub manager at the same time.
    RSize _max_build_task_num = 2;

    /// Number of transactions that may be started and not yet flushed or rolled back at the same
    /// time.
    RSize _max_active_task_num = 4;

    /// Number of threads a build of a sub manager, or a record copy, may use.
    RSize _max_task_threads = 8;

    /// Transactions posted by the supervisor, waiting for the next step.
    RS_Mailbox<RS_WorldTransaction> _submitted_transaction_mailbox;

    /// Decisions posted by the supervisor, waiting for the next step.
    RS_Mailbox<TransactionDecision> _transaction_decision_mailbox;

    /// Reports of prepared and refused transactions, waiting for a reader.
    RS_Mailbox<RS_WorldTransactionReport> _transaction_report_mailbox;

    /// Transactions in arrival order, the started ones before the queued ones.
    std::list<RunningTransaction> _running_transactions;

    /// Mutex of the running transactions and of every name, id and reference table a slice reads
    /// or writes.
    std::mutex _running_transaction_mutex;

    /// Requests of other threads, applied by the stepping thread at its next step.
    std::atomic<bool> _is_pause_requested = {false};
    std::atomic<bool> _is_terminate_requested = {false};

    /// Message sink where output are given to
    std::function<void(RSE_WorldMessageLevel, const std::string &)> _message_sink;

    // Whether the host kernel has been modified since the last syncKernelIfNeeded().
    bool _is_kernel_modified = false;

    RSize _kernel_data_critical_zone_depth = 0;

    RSize _kernel_record_buffer_frame_num = 0;

    /// Active simulation sub-characterization; kernel constants are derived from this.
    rsc::RSC_Simulation _simulation_rsc;

    /// Why the kernel stopped on a corrupted context, empty while it is sound.
    std::string _broken_reason;

    /// Cached gids of movable structures, rebuilt from the structure managers when they change.
    bool _is_dynamic_structure_wids_dirty = true;
    std::unordered_set<RIndex> _dynamic_structure_wids;

    /// Singleton kernel data managers.
    RS_KernelIdManager _kernel_id_manager;
    RS_KernelSpatialManager _kernel_spatial_manager;
    RS_KernelTextureManager _kernel_texture_manager;
    RS_KernelMaterialManager _kernel_material_manager;
    std::unique_ptr<RS_KernelCosmicBackgroundManager> _kernel_cosmic_background_manager;
    std::unique_ptr<RS_KernelFloorManager> _kernel_floor_manager;

    /// Name-keyed kernel data managers.
    std::unordered_map<std::string, std::unique_ptr<RS_KernelStructureVoxelManager>>
        _kernel_structure_voxel_managers;
    std::unordered_map<std::string, std::unique_ptr<RS_KernelCameraPerspectiveManager>>
        _kernel_camera_perspective_managers;
    std::unordered_map<std::string, std::unique_ptr<RS_KernelCameraStereoManager>>
        _kernel_camera_stereo_managers;
    std::unordered_map<std::string, std::unique_ptr<RS_KernelRaySensorManager>>
        _kernel_ray_sensor_managers;
    std::unordered_map<std::string, std::unique_ptr<RS_KernelForceManager>> _kernel_force_managers;
    std::unordered_map<std::string, std::unique_ptr<RS_KernelTorqueManager>>
        _kernel_torque_managers;
    std::unordered_map<std::string, std::unique_ptr<RS_KernelTransformManager>>
        _kernel_transform_managers;
    std::unordered_map<std::string, std::unique_ptr<RS_KernelIntersectRegionManager>>
        _kernel_intersect_region_managers;

    /// Name-keyed kernel data managers committed to the kernel context.
    std::unordered_map<std::string, RS_KernelStructureVoxelManager *>
        _committed_structure_voxel_managers;
    std::unordered_map<std::string, RS_KernelCameraPerspectiveManager *>
        _committed_camera_perspective_managers;
    std::unordered_map<std::string, RS_KernelCameraStereoManager *>
        _committed_camera_stereo_managers;
    std::unordered_map<std::string, RS_KernelRaySensorManager *> _committed_ray_sensor_managers;
    std::unordered_map<std::string, RS_KernelForceManager *> _committed_force_managers;
    std::unordered_map<std::string, RS_KernelTorqueManager *> _committed_torque_managers;
    std::unordered_map<std::string, RS_KernelTransformManager *> _committed_transform_managers;
    std::unordered_map<std::string, RS_KernelIntersectRegionManager *>
        _committed_intersect_region_managers;

    /*****************************************************************
     * Running transactions
     *****************************************************************/
    /**
     * @brief Take the posted decisions and transactions into the running transactions.
     */
    void _takeMailboxes();

    /**
     * @brief Find the next transaction with work to do, returning the end when there is none.
     * @details A decided transaction comes first, then the oldest queued one when it may start,
     * then the started ones in turn. A queued transaction starts only while fewer than
     * _max_active_task_num are started. One with a resource or an essence command starts only when
     * no other has started, and no other starts while it runs.
     */
    std::list<RunningTransaction>::iterator _findRunnableTransaction();

    /**
     * @brief Run one slice of a transaction: one command, one build started or collected, one flush
     *        or one rollback.
     */
    void _stepRunningTransaction(std::list<RunningTransaction>::iterator transaction);

    /**
     * @brief Roll back what a transaction has done so far. A queued one has done nothing.
     */
    void _rollbackRunningTransaction(std::list<RunningTransaction>::iterator transaction);

    /**
     * @brief Roll a transaction back, report every command not run yet with the reason, and drop
     *        the transaction.
     */
    void _abortRunningTransaction(
        std::list<RunningTransaction>::iterator transaction,
        const std::string &reason
    );

    /**
     * @brief Post one report and wake a waiting reader.
     */
    void _pushTransactionReport(RS_WorldTransactionReport report);

    /**
     * @brief Stop because the kernel context is corrupted, keeping the reason.
     */
    void _stopOnBrokenKernelData(const std::string &reason);

    /*****************************************************************
     * Command bodies
     *****************************************************************/
    /**
     * @brief Set how the context's host data grows as the world takes more of each kind.
     */
    void _configureLayoutGrowthPolicies(RS_KernelContextHostData *host_data);

    /**
     * @brief Run one singular command against the staging and return its report.
     * @throws RS_BaseException from the command, which fails the whole transaction.
     */
    RS_WorldCommandReport _runCommand(const RS_WorldCommand &command, StagingTransaction &staging);

    /**
     * @brief Record a simulation sub-characterization to apply at the flush.
     */
    RS_WorldCommandReport
    _setSimulationRSC(const rsc::RSC_Simulation &simulation, StagingTransaction &staging);

    /**
     * @brief Apply a simulation sub-characterization to the kernel.
     */
    void _applySimulationRSC(const rsc::RSC_Simulation &simulation);

    /**
     * @brief Add, update and remove a resource.
     */
    RS_WorldCommandReport
    _addResource(const rsc::RSC_ResourceVariant &resource, RGid gid, StagingTransaction &staging);
    RS_WorldCommandReport _updateResource(
        const std::string &name,
        const rsc::RSC_ResourceVariant &resource,
        RGid gid,
        StagingTransaction &staging
    );
    RS_WorldCommandReport _removeResource(const std::string &name, StagingTransaction &staging);

    /**
     * @brief Add, update and remove an essence.
     * @details An update is a remove followed by an add, so the essence takes a new gid. A material
     * other than the one named is refused.
     */
    RS_WorldCommandReport
    _addEssence(const rsc::RSC_EssenceVariant &essence, RGid gid, StagingTransaction &staging);
    RS_WorldCommandReport _updateEssence(
        const std::string &name,
        const rsc::RSC_EssenceVariant &essence,
        RGid gid,
        StagingTransaction &staging
    );
    RS_WorldCommandReport _removeEssence(const std::string &name, StagingTransaction &staging);

    /**
     * @brief Add, remove, freeze and unfreeze an entity.
     */
    RS_WorldCommandReport
    _addEntity(const rsc::RSC_EntityVariant &entity, RGid gid, StagingTransaction &staging);
    RS_WorldCommandReport _removeEntity(const std::string &name, StagingTransaction &staging);
    RS_WorldCommandReport _freezeEntity(const std::string &name, StagingTransaction &staging);
    RS_WorldCommandReport _unfreezeEntity(const std::string &name, StagingTransaction &staging);

    /**
     * @brief Add and remove a record.
     */
    RS_WorldCommandReport
    _addRecord(const rsc::RSC_RecordVariant &record, RGid gid, StagingTransaction &staging);
    RS_WorldCommandReport _removeRecord(const std::string &name, StagingTransaction &staging);

    /**
     * @brief Add and remove a signal.
     */
    RS_WorldCommandReport
    _addSignal(const rsc::RSC_SignalVariant &signal, RGid gid, StagingTransaction &staging);
    RS_WorldCommandReport _removeSignal(const std::string &name, StagingTransaction &staging);

    //----------------------------------------------------------------
    // Purge
    //----------------------------------------------------------------
    /**
     * @brief Remove a characterization of any kind by name.
     * @throws RS_InvalidArgumentException when the kind is not one this manager holds.
     */
    RS_WorldCommandReport
    _removeByName(const RS_WorldCharacterizationName &name, StagingTransaction &staging);

    /**
     * @brief Every signal, camera, ray sensor and intersect region record built on a structure.
     * @details Called by the stepping thread only.
     */
    std::vector<RS_WorldCharacterizationName> _findLocalDependents(RIndex structure_wid);

    /*****************************************************************
     * Staging, flush and rollback
     *****************************************************************/
    /**
     * @brief The entity manager holding a name, null when none does.
     */
    RS_KernelEntityManager *_findEntityManager(const std::string &name);

    /**
     * @brief Record a constructed manager to build, and to commit at the flush.
     */
    void _stageCommit(
        StagingTransaction &staging,
        RSE_KernelManagerType type,
        const std::string &name,
        RS_KernelDataManager *manager
    );

    /**
     * @brief Drop the commit recorded for a manager, answering whether there was one.
     */
    bool _retractPendingCommit(StagingTransaction &staging, RS_KernelDataManager *manager);

    /**
     * @brief Retire a manager out of its map into the staging and record its decommit.
     */
    template <typename Manager>
    void _stageDecommit(
        StagingTransaction &staging,
        RSE_KernelManagerType type,
        const std::string &name,
        std::unique_ptr<Manager> &manager
    );

    /**
     * @brief Perform every recorded change, removals first, then the shared managers, then adds,
     * then freezes and the simulation.
     */
    void _flushTransaction(StagingTransaction &staging);

    /**
     * @brief Undo every recorded change in reverse, adds dropped first, then the shared managers
     * put back, then retired managers put back.
     */
    void _rollbackTransaction(StagingTransaction &staging);

    /**
     * @brief Drop a manager from the map its type names, or reset the singleton.
     */
    void _eraseManager(RSE_KernelManagerType type, const std::string &name);

    /**
     * @brief Put a retired manager back into the map its type names.
     */
    void _restoreRetiredManager(RetiredManager &retired);

    /**
     * @brief Put a committed manager into the committed map its type names.
     */
    void _insertCommittedManager(
        RSE_KernelManagerType type,
        const std::string &name,
        RS_KernelDataManager *manager
    );

    /**
     * @brief Drop a decommitted manager from the committed map its type names.
     */
    void _eraseCommittedManager(RSE_KernelManagerType type, const std::string &name);

    /**
     * @brief Device a controller's records and signals should be read onto, host when the
     * controller is not in the map.
     */
    static RS_DeviceLocation _resolveControllerDevice(
        const std::unordered_map<std::string, RS_DeviceLocation> &controller_devices,
        const std::string &controller_name
    );
};

}  // namespace rise

#endif  // RS_KERNEL_MANAGER_H
