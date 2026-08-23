// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_LOCAL_HANDLE_H
#define RS_WORLD_LOCAL_HANDLE_H

#include <condition_variable>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "rise_origin/core/rs_world.h"
#include "rise_origin/core/user/rs_world_user_database.h"
#include "rs_world_forward_handle.h"

namespace rise {

/**
 * @brief The handle the host holds on its own world, acting as the local account.
 * @details It records ownership against RS_WORLD_LOCAL_ACCOUNT in the world's user database, so
 * the host owns what it added exactly as a connected account does.
 * @details Ownership is recorded only after the task succeeds, which is what the monitor thread
 * waits for. Every add and remove answers a task that finishes after the recording, so a caller
 * that waited for it reads ownership already up to date.
 */
class RS_WorldLocalHandle : public RS_WorldForwardHandle {
   public:
    explicit RS_WorldLocalHandle(const std::shared_ptr<RS_World> &world);

    ~RS_WorldLocalHandle() override;

    /**
     * @brief Takes ownership of every name in the initial characterization for the local account.
     */
    static void
    takeInitialOwnership(const std::shared_ptr<RS_World> &world, const rsc::RSC_World &world_rsc);

    // Root.
    RS_WorldCharacterizationNames getOwnedCharacterizationNames() override;

    // Resource.
    RS_WorldTask addResource(const rsc::RSC_ResourceVariant &resource) override;
    RS_WorldTask removeResource(const std::string &name) override;

    // Essence.
    RS_WorldTask addEssence(const rsc::RSC_EssenceVariant &essence) override;
    RS_WorldTask removeEssence(const std::string &name) override;

    // Entity.
    RS_WorldTask addEntity(const rsc::RSC_EntityVariant &entity) override;
    RS_WorldTask removeEntity(const std::string &name) override;

    // Record.
    RS_WorldTask addRecord(const rsc::RSC_RecordVariant &record) override;
    RS_WorldTask removeRecord(const std::string &name) override;

    // Signal.
    RS_WorldTask addSignal(const rsc::RSC_SignalVariant &signal) override;
    RS_WorldTask removeSignal(const std::string &name) override;

    // Recorder.
    RS_WorldTask addRecorder(const rsc::RSC_RecorderVariant &recorder) override;
    RS_WorldTask removeRecorder(const std::string &name) override;

    // Controller.
    RS_WorldTask addController(const rsc::RSC_ControllerVariant &controller) override;
    RS_WorldTask removeController(const std::string &name) override;

   private:
    /// One ownership change waiting for its task.
    struct OwnershipChange {
        /// Characterization kind.
        RSE_WorldUserRSCType type;

        /// Characterization name.
        std::string name;

        /// Task that must succeed before the change is recorded.
        RS_WorldTask task;

        /// Answered with the task's own result once the change is recorded.
        std::promise<RS_WorldTaskData> promise;

        /// Whether the change takes ownership or clears it.
        bool is_added = true;
    };

    /// The world holding the user database.
    std::shared_ptr<RS_World> _world;

    /// Guards the change queue and the stop flag.
    std::mutex _pending_mutex;

    /// Notified when a change is queued or the monitor stops.
    std::condition_variable _pending_cv;

    /// Ownership changes waiting for their tasks, oldest first.
    std::deque<OwnershipChange> _pending_changes;

    /// Whether the monitor stops once the queue is empty.
    bool _is_monitor_stopped = false;

    /// The thread recording queued changes.
    std::thread _monitor_thread;

    /**
     * @brief Waits for each queued task and records its change in the user database.
     */
    void _monitorThreadFunc();

    /**
     * @brief Records every queued change, then joins the monitor thread.
     */
    void _stopMonitor();

    /**
     * @brief Returns the error when another account owns the name, empty when none does.
     */
    std::string _getOwnershipError(RSE_WorldUserRSCType type, const std::string &name);

    /**
     * @brief Queues taking ownership of a name once its task succeeds.
     * @details It answers a task of its own that finishes after the change is recorded, so a
     * caller that waited for it reads ownership already up to date.
     */
    RS_WorldTask _queueTakeOwnership(
        RSE_WorldUserRSCType type,
        const std::string &name,
        const RS_WorldTask &task
    );

    /**
     * @brief Queues clearing ownership of a name once its task succeeds.
     * @details It answers a task of its own that finishes after the change is recorded.
     */
    RS_WorldTask _queueDropOwnership(
        RSE_WorldUserRSCType type,
        const std::string &name,
        const RS_WorldTask &task
    );

    /**
     * @brief Queues one change and answers the task that finishes after it is recorded.
     */
    RS_WorldTask _queueChange(
        RSE_WorldUserRSCType type,
        const std::string &name,
        const RS_WorldTask &task,
        bool is_added
    );

    /**
     * @brief Records one change in the user database, unless its task failed.
     */
    void _recordChange(
        RSE_WorldUserRSCType type,
        const std::string &name,
        const RS_WorldTaskData &data,
        bool is_added
    );
};

}  // namespace rise

#endif  // RS_WORLD_LOCAL_HANDLE_H
