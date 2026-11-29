// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_MANAGER_H
#define RS_KERNEL_MANAGER_H

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <queue>
#include <string>
#include <thread>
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
 * @brief Per-controller I/O bundle assembled by the kernel manager (keyed by name).
 */
struct RS_KernelControllerBundle {
    std::vector<RS_WorldRecordVariant> records;
    std::vector<RS_WorldSignalVariant> signals;
};

/**
 * @brief Owner of the kernel and of every sub manager that holds one characterization.
 * @details Work on a characterization splits in two phases. Prepare is the sub manager's
 * construction: it resolves references, checks limits and geometry, takes its gid registrations and
 * allocates its buffers, all before the kernel context is touched. Commit is what runs inside the
 * kernel data critical zone, where the built form reaches the context.
 *
 * Who throws follows from that split, and there are five rules.
 *
 * 1. A sub manager *ONLY* throws while it is being built. Its constructor raises
 *    RS_InvalidCharacterizationException for anything wrong with the characterization it was
 *    handed, a reference that does not resolve, a limit exceeded, geometry outside the world range.
 *    A build that fails on its own terms raises something else, RS_ExecutionException when a host
 *    job will not finish. The command that built it catches either and fails its task.
 * 2. A built sub manager *NEVER* throws. Commit, decommit, reference, dereference and every getter
 *    do the work or log, since they run on the commit thread, on the executor thread and in
 *    destructors, where a throw ends the process.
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
     */
    void init(
        RS_MemoryProvider *host_provider,
        RS_MemoryProvider *device_provider,
        const rsc::RSC_Simulation &simulation,
        std::function<void(RSE_WorldMessageLevel, const std::string &)> message_sink = {}
    );

    /**
     * @brief Start the commit thread.
     */
    void start();

    /**
     * @brief Terminate the kernel. The commit thread refuses every queued transaction and
     *        leaves. Idempotent.
     */
    void stop();

    /**
     * @brief Join the commit thread, then free every sub manager and the context. Idempotent.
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
     * Guard methods
     *****************************************************************/
    /**
     * @brief Pause/resume command execution. Implies critical data access; take either this or
     * critical data access, never both.
     */
    void pauseCommandExecution();
    void resumeCommandExecution();

    /**
     * @brief Acquire/release exclusive access to the kernel data (where the context lives).
     */
    void acquireCriticalDataAccess();
    void releaseCriticalDataAccess();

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
     * @details Requires the caller to hold command execution.
     */
    void finalizeTransformSignals();

    /**
     * @brief Copy every region's current membership record into its recorder frames.
     * @details Requires the caller to hold command execution.
     */
    void storeIntersectRegionRecorderRecords();

    /**
     * @brief Copy every region's current membership record into its controller buffer.
     * @details Requires the caller to hold command execution.
     */
    void storeIntersectRegionControllerRecords();

    /**
     * @brief Route the record-wid-major unique membership pairs to the owning region managers.
     * A single host scan finds each record's contiguous run and hands it to that manager.
     * @details Requires the caller to hold command execution.
     */
    void setIntersectRegionRecords(const std::vector<logic::RS_IntersectRegionPair> &pairs);

    /*****************************************************************
     * Executor methods
     *****************************************************************/
    /**
     * @brief Gids of every structure that can move a voxel, rebuilt only when the structure set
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

    void pauseKernel();
    void resumeKernel();

    /**
     * @brief Queue one transaction to prepare. Returns at once.
     */
    void submitTransaction(RS_WorldTransaction transaction) override;

    /**
     * @brief Block until a transaction is prepared or refused, then take its report. False once the
     * commit thread has closed, which is how a reader learns there is nothing more to wait for.
     */
    bool takeTransactionReport(RS_WorldTransactionReport &report) override;

    /**
     * @brief Let the commit thread flush the transaction it holds prepared. Returns at once.
     */
    void commitTransaction(RBigIndex id) override;

    /**
     * @brief Let the commit thread roll back the transaction it holds prepared. Returns at once.
     */
    void rollbackTransaction(RBigIndex id) override;

    /**
     * @brief Take back the transactions whatever state they are in, and return once none of them
     *        is held: a queued one is refused, a preparing one stops at its next command and rolls
     *        back, a prepared one is rolled back.
     * @return The ids actually taken back.
     */
    std::vector<RBigIndex> cancelTransactions(const std::vector<RBigIndex> &ids) override;

    /**
     * @brief Remove the named characterizations and every signal, camera, ray sensor and record
     *        built on a structure among them, outside any transaction, in one flush.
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
    std::shared_ptr<RS_ThreadPool> getThreadPool() const;
    RSize getKernelRecordBufferFrameNum() const;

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
    // RAII scope raising the command execution depth for one transaction, released on every exit
    // path.
    struct CommandExecutionScope {
        RS_KernelManager *manager;
        CommandExecutionScope(RS_KernelManager *manager) : manager(manager) {
            manager->_acquireCommandExecution();
        }
        ~CommandExecutionScope() { manager->_releaseCommandExecution(); }
    };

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

    /// Everything one transaction holds while it runs, dropped when it has landed.
    struct StagingTransaction {
        /// Changes in the order they were recorded.
        std::vector<PendingChange> pending_changes;

        /// Managers the decommit changes point at.
        std::vector<RetiredManager> retired_managers;
    };

    /*****************************************************************
     * Data
     *****************************************************************/
    RS_MemoryProvider *_device_provider = nullptr;
    RS_MemoryProvider *_host_provider = nullptr;
    std::shared_ptr<logging::logger> _logger;
    std::shared_ptr<RS_ThreadPool> _thread_pool;
    std::unique_ptr<std::thread> _kernel_commit_thread;

    /// Transactions waiting for the commit thread, oldest first.
    std::queue<RS_WorldTransaction> _transaction_queue;
    std::mutex _transaction_queue_mutex;
    std::condition_variable _transaction_queue_cv;
    bool _is_transaction_queue_closed = false;

    /// The transaction the commit thread runs, RS_NULL_BIG_INDEX between two.
    RBigIndex _running_transaction_id = RS_NULL_BIG_INDEX;

    /// Transactions taken back while the commit thread runs them, keyed by id.
    std::unordered_set<RBigIndex> _cancelled_transaction_ids;
    std::mutex _transaction_cancel_mutex;
    std::condition_variable _transaction_cancel_cv;

    /// The decision the commit thread waits for on the transaction it holds prepared.
    RBigIndex _decided_transaction_id = RS_NULL_BIG_INDEX;
    RSE_WorldTransactionDecision _transaction_decision = RSE_WORLD_TRANSACTION_DECISION_NONE;
    std::mutex _transaction_decision_mutex;
    std::condition_variable _transaction_decision_cv;

    /// Reports of prepared transactions waiting for a reader, oldest first.
    std::queue<RS_WorldTransactionReport> _report_queue;
    std::mutex _report_queue_mutex;
    std::condition_variable _report_queue_cv;
    bool _is_report_queue_closed = false;

    // Finders and the callback raise the pause count; the commit thread raises the execution depth
    // for a whole transaction. Readers wait while a transaction runs; the commit thread waits while
    // paused.
    std::mutex _command_execution_mutex;
    std::condition_variable _command_execution_cv;
    RSize _command_pause_count = 0;
    RSize _command_execution_depth = 0;

    std::recursive_mutex _kernel_data_mutex;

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

    /*****************************************************************
     * Command queue
     *****************************************************************/
    /**
     * @brief Run every queued transaction, one at a time, until the kernel terminates.
     */
    void _kernelCommitThreadFunc();

    /**
     * @brief Prepare one transaction start to end, report it, then flush it or roll it back on the
     * decision. A transaction that fails to prepare is rolled back without waiting.
     */
    void _runTransaction(const RS_WorldTransaction &transaction);

    /**
     * @brief Block until the supervisor decides on the transaction or the kernel terminates, which
     * counts as a rollback.
     */
    RSE_WorldTransactionDecision _waitForTransactionDecision(RBigIndex id);

    /**
     * @brief Queue one report and wake a waiting reader.
     */
    void _pushTransactionReport(RS_WorldTransactionReport report);

    /**
     * @brief Close the transaction queue and report every transaction still waiting on it as
     * rolled back.
     */
    void _closeTransactionQueue();

    /**
     * @brief Close the report queue and wake every waiting reader so it can leave.
     */
    void _closeReportQueue();

    /**
     * @brief Stop because the kernel context is corrupted, keeping the reason.
     */
    void _stopOnBrokenKernelData(const std::string &reason);

    /**
     * @brief Raise and drop the command execution depth, which readers wait on.
     */
    void _acquireCommandExecution();
    void _releaseCommandExecution();

    /*****************************************************************
     * Command bodies
     *****************************************************************/
    /**
     * @brief Terminate the kernel.
     */
    void _terminateKernel();

    /**
     * @brief Set how the context's host data grows as the world takes more of each kind.
     */
    void _configureLayoutGrowthPolicies(RS_KernelContextHostData *host_data);

    /**
     * @brief Run one singular command against the staging and answer for it, on the commit
     *        thread.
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
     * @details Requires the caller to hold command execution.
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
     * @brief Record a built manager to commit at the flush.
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
     * @brief Device a controller's records and signals should be read onto, host when the
     * controller is not in the map.
     */
    static RS_DeviceLocation _resolveControllerDevice(
        const std::unordered_map<std::string, RS_DeviceLocation> &controller_devices,
        const std::string &controller_name
    );
};

/**
 * @brief RAII guard that pauses command execution for its lifetime. Movable, so the pause can be
 *        handed to a caller; an empty guard pauses nothing.
 */
class RS_KernelManagerCommandExecutionGuard {
   public:
    RS_KernelManagerCommandExecutionGuard() = default;

    RS_KernelManagerCommandExecutionGuard(RS_KernelManager *kernel_manager)
        : _kernel_manager(kernel_manager) {
        kernel_manager->pauseCommandExecution();
    }

    RS_KernelManagerCommandExecutionGuard(RS_KernelManagerCommandExecutionGuard &&other) noexcept
        : _kernel_manager(other._kernel_manager) {
        other._kernel_manager = nullptr;
    }

    RS_KernelManagerCommandExecutionGuard &operator=(
        RS_KernelManagerCommandExecutionGuard &&other
    ) noexcept {
        if (this != &other) {
            if (_kernel_manager) _kernel_manager->resumeCommandExecution();
            _kernel_manager = other._kernel_manager;
            other._kernel_manager = nullptr;
        }
        return *this;
    }

    RS_KernelManagerCommandExecutionGuard(const RS_KernelManagerCommandExecutionGuard &) = delete;
    RS_KernelManagerCommandExecutionGuard &operator=(
        const RS_KernelManagerCommandExecutionGuard &
    ) = delete;

    ~RS_KernelManagerCommandExecutionGuard() {
        if (_kernel_manager) _kernel_manager->resumeCommandExecution();
    }

    /**
     * @brief Resume command execution now, leaving the guard empty.
     */
    void release() {
        if (_kernel_manager) _kernel_manager->resumeCommandExecution();
        _kernel_manager = nullptr;
    }

   private:
    RS_KernelManager *_kernel_manager = nullptr;
};

/**
 * @brief RAII guard that holds exclusive kernel data access for its lifetime.
 */
class RS_KernelManagerCriticalDataAccessGuard {
   public:
    RS_KernelManagerCriticalDataAccessGuard(RS_KernelManager *kernel_manager)
        : _kernel_manager(kernel_manager) {
        kernel_manager->acquireCriticalDataAccess();
    }

    ~RS_KernelManagerCriticalDataAccessGuard() { _kernel_manager->releaseCriticalDataAccess(); }

   private:
    RS_KernelManager *_kernel_manager;
};

}  // namespace rise

#endif  // RS_KERNEL_MANAGER_H
