// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_HANDLE_H
#define RS_WORLD_HANDLE_H

#include <chrono>
#include <future>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "rise_origin/rsc/rsc_world.h"
#include "rise_origin/utils/data/rs_any.h"
#include "rise_origin/utils/data/rs_variant.h"
#include "rise_origin/utils/rs_def.h"
#include "rise_origin/utils/rs_exception.h"
#include "rs_world_def.h"

namespace rise {

/**
 * @brief Severity of a world message.
 */
RS_ENUM(
    RSE_WorldMessageLevel,
    RIndex,
    (RSE_WORLD_MESSAGE_INFO, 0),
    (RSE_WORLD_MESSAGE_WARNING, 1),
    (RSE_WORLD_MESSAGE_ERROR, 2)
);

/**
 * @brief Completion state of a world task.
 * @details A task is PENDING until its answer arrives, then terminal SUCCESS or FAIL. FAIL covers
 * a refusal by the world and an answer that can never arrive.
 */
RS_ENUM(
    RSE_WorldTaskState,
    unsigned int,
    (RSE_WORLD_TASK_PENDING, 0),
    (RSE_WORLD_TASK_SUCCESS, 1),
    (RSE_WORLD_TASK_FAIL, 2)
)

/**
 * @brief Why the world refused a command or a query.
 */
RS_ENUM(
    RSE_WorldTaskFailReason,
    unsigned int,
    (RSE_WORLD_TASK_FAIL_NOT_FOUND, 0),
    (RSE_WORLD_TASK_FAIL_NAME_TAKEN, 1),
    (RSE_WORLD_TASK_FAIL_NOT_HELD, 2),
    (RSE_WORLD_TASK_FAIL_NOT_PERMITTED, 3),
    (RSE_WORLD_TASK_FAIL_HAS_DEPENDENTS, 4),
    (RSE_WORLD_TASK_FAIL_INVALID_CHARACTERIZATION, 5),
    (RSE_WORLD_TASK_FAIL_ROLLED_BACK, 6),
    (RSE_WORLD_TASK_FAIL_EXECUTION, 7)
)

/**
 * @brief One entry in a world's message log.
 * @details Entries live in a bounded ring keyed by a monotonic index and are never removed by
 * reads.
 */
struct RS_WorldMessage {
    RBigIndex index = RS_NULL_BIG_INDEX;
    std::chrono::system_clock::time_point time;
    RSE_WorldMessageLevel level = RSE_WORLD_MESSAGE_INFO;
    std::string text;
};

/**
 * @brief Task result for a command or a query the world accepted.
 */
struct RS_WorldTaskDataSuccess {
    /// What the command or the query produced, empty when it produces nothing.
    RS_Any value;
};

/**
 * @brief Task result for a command or a query the world refused.
 */
struct RS_WorldTaskDataFailed {
    /// Why the world refused.
    RSE_WorldTaskFailReason reason = RSE_WORLD_TASK_FAIL_EXECUTION;

    /// The refusal in words.
    std::string error;
};

/**
 * @brief Result body carried by a world task.
 */
using RS_WorldTaskData = RS_Variant<RS_WorldTaskDataSuccess, RS_WorldTaskDataFailed>;

/**
 * @brief The world's answer to one call on a handle, read as a T once it arrives.
 * @details Copyable. A task ends in one of three ways: the world accepted the call, the world
 * refused it, or the handle stopped being valid before the answer arrived. Only get and getData
 * throw.
 *
 * A task casts to a task of another type over the same answer with the explicit constructor, such
 * as RS_WorldTask<>(task). Code that holds tasks of different types holds them as RS_WorldTask<>.
 * @tparam T What the call produces. The default void is a call that produces nothing, and a task
 *           held without reading what it produced.
 */
template <typename T = void>
class RS_WorldTask {
    /**
     * @brief Shared future over the result, the same one whatever T is.
     */
    std::shared_future<RS_WorldTaskData> _data;

    template <typename U>
    friend class RS_WorldTask;

   public:
    RS_WorldTask() = default;
    explicit RS_WorldTask(std::shared_future<RS_WorldTaskData> data) : _data(std::move(data)) {}

    /**
     * @brief Cast a task of another type, reading the same answer as a T.
     */
    template <typename U>
    explicit RS_WorldTask(const RS_WorldTask<U>& other) : _data(other._data) {}

    /**
     * @brief Completion state without blocking.
     */
    [[nodiscard]] RSE_WorldTaskState state() const {
        if (!isFinished()) return RSE_WORLD_TASK_PENDING;
        try {
            return _data.get().template is<RS_WorldTaskDataFailed>() ? RSE_WORLD_TASK_FAIL
                                                                     : RSE_WORLD_TASK_SUCCESS;
        } catch (const std::exception&) {
            // The answer can never arrive.
            return RSE_WORLD_TASK_FAIL;
        }
    }

    /**
     * @brief Whether the task has finished without blocking.
     */
    [[nodiscard]] bool isFinished() const {
        return _data.valid() &&
               _data.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    /**
     * @brief Whether this task refers to a call.
     */
    [[nodiscard]] bool isValid() const { return _data.valid(); }

    /**
     * @brief Block until the task finishes.
     */
    void wait() const {
        if (_data.valid()) _data.wait();
    }

    /**
     * @brief Block until the task finishes or the timeout elapses.
     * @return The completion state, RSE_WORLD_TASK_PENDING on timeout.
     */
    template <class Rep, class Period>
    RSE_WorldTaskState waitFor(const std::chrono::duration<Rep, Period>& timeout) const {
        if (_data.valid()) _data.wait_for(timeout);
        return state();
    }

    /**
     * @brief Block until the task finishes or the time is reached.
     * @return The completion state, RSE_WORLD_TASK_PENDING when the time is reached first.
     */
    template <class Clock, class Duration>
    RSE_WorldTaskState waitUntil(const std::chrono::time_point<Clock, Duration>& time) const {
        if (_data.valid()) _data.wait_until(time);
        return state();
    }

    /**
     * @brief Block until the task finishes and return what the call produced.
     * @throws RS_NotFoundException when the world refused with RSE_WORLD_TASK_FAIL_NOT_FOUND.
     * @throws RS_DuplicateException when the world refused with RSE_WORLD_TASK_FAIL_NAME_TAKEN.
     * @throws RS_InvalidAccessException when the world refused with RSE_WORLD_TASK_FAIL_NOT_HELD
     *         or RSE_WORLD_TASK_FAIL_NOT_PERMITTED.
     * @throws RS_InvalidOperationException when the world refused with
     *         RSE_WORLD_TASK_FAIL_HAS_DEPENDENTS.
     * @throws RS_InvalidCharacterizationException when the world refused with
     *         RSE_WORLD_TASK_FAIL_INVALID_CHARACTERIZATION.
     * @throws RS_ExecutionException when the world refused with RSE_WORLD_TASK_FAIL_ROLLED_BACK
     *         or RSE_WORLD_TASK_FAIL_EXECUTION.
     * @throws RS_ClosedException when the answer can never arrive because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the answer can never arrive because the connection
     *         failed.
     */
    T get() const {
        const RS_WorldTaskData data = _data.get();
        if (data.template is<RS_WorldTaskDataFailed>()) {
            const RS_WorldTaskDataFailed& failed = data.template as<RS_WorldTaskDataFailed>();
            switch (failed.reason) {
                case RSE_WORLD_TASK_FAIL_NOT_FOUND:
                    RS_THROW(RS_NotFoundException("{}", failed.error));
                case RSE_WORLD_TASK_FAIL_NAME_TAKEN:
                    RS_THROW(RS_DuplicateException("{}", failed.error));
                case RSE_WORLD_TASK_FAIL_NOT_HELD:
                case RSE_WORLD_TASK_FAIL_NOT_PERMITTED:
                    RS_THROW(RS_InvalidAccessException("{}", failed.error));
                case RSE_WORLD_TASK_FAIL_HAS_DEPENDENTS:
                    RS_THROW(RS_InvalidOperationException("{}", failed.error));
                case RSE_WORLD_TASK_FAIL_INVALID_CHARACTERIZATION:
                    RS_THROW(RS_InvalidCharacterizationException("{}", failed.error));
                case RSE_WORLD_TASK_FAIL_ROLLED_BACK:
                case RSE_WORLD_TASK_FAIL_EXECUTION:
                    RS_THROW(RS_ExecutionException("{}", failed.error));
            }
        }
        if constexpr (!std::is_void_v<T>) {
            return data.template as<RS_WorldTaskDataSuccess>().value.template as<T>();
        }
    }

    /**
     * @brief Block until the task finishes and return its untyped result, a refusal included.
     *        For code that passes a result on as it is. A caller reads the answer with get.
     * @throws RS_ClosedException when the answer can never arrive because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the answer can never arrive because the connection
     *         failed.
     */
    [[nodiscard]] RS_WorldTaskData getData() const { return _data.get(); }

    /**
     * @brief Make a task already finished with the given result.
     */
    static RS_WorldTask makeFinished(RS_WorldTaskData data) {
        std::promise<RS_WorldTaskData> promise;
        promise.set_value(std::move(data));
        return RS_WorldTask(promise.get_future().share());
    }
};

/**
 * @brief Handle to a running world.
 * @details Exposes lifecycle control and name-keyed add, update, remove and find over the seven
 * characterization kinds: resource, essence, entity, record, signal, recorder, controller. An
 * atomic sequence of mutations is framed by begin/endModificationTransaction.
 * @note A call throws for one reason, the handle is no longer valid, which isValid tells. It
 * throws RS_ClosedException when the world ended or the handle was closed, and
 * RS_CommunicationException when the connection failed. Only a call that returns a task, and
 * begin/endModificationTransaction, can throw. terminate is the exception: it throws only when
 * the connection failed. What the world answers, a refusal included, is carried by the task.
 */
class RS_WorldHandle {
   public:
    virtual ~RS_WorldHandle() = default;

    /*****************************************************************
     * Handle
     *****************************************************************/
    /**
     * @brief Whether the world this handle controls runs in this process.
     */
    virtual bool isLocal() = 0;

    /**
     * @brief Whether this handle can still send a call to the world.
     * @details True until the handle hears the world ended, the handle is closed, or its connection
     * fails. It never turns true again.
     */
    virtual bool isValid() = 0;

    /*****************************************************************
     * World info
     *****************************************************************/
    /**
     * @brief Name of the world this handle controls.
     */
    virtual std::string name() = 0;

    /**
     * @brief Query a named piece of world or system info as a string.
     * @details The info is what the world last pushed to this handle. One key resolves to one
     * source. An unknown key, and a key the world has not pushed yet, return an empty string.
     * - device_memory_used / device_memory_capacity: device memory in bytes.
     * - host_memory_used / host_memory_capacity: host memory in bytes.
     * - device_name: the compute device as type:id such as cuda:0.
     * - world_load: smoothed wall-clock time spent per second of advanced sim time, so 0.1 means
     * the world runs ten times faster than real time, and empty while paused.
     * - world_dynamic_voxel_num: number of dynamic voxels.
     * - world_bvh_dynamic_voxel_num: number of voxels in the dynamic voxel BVH.
     * - world_static_voxel_num: number of static voxels.
     * - world_dynamic_rigid_body_num: number of dynamic rigid bodies.
     * - world_static_rigid_body_num: number of static rigid bodies.
     * - world_link_num: number of links.
     * - world_constraint_joint_num: number of constraint joints.
     * - world_contact_num: number of rigid body contacts.
     */
    virtual std::string getInfo(const std::string& info_name) = 0;

    /*****************************************************************
     * State
     *****************************************************************/
    /**
     * @brief True while the world is uninitialized or initializing.
     */
    virtual bool isPending() = 0;

    /**
     * @brief True while the world is running.
     */
    virtual bool isRunning() = 0;

    /**
     * @brief True while the world is paused.
     */
    virtual bool isPaused() = 0;

    /**
     * @brief True once the world has ended, terminated or errored.
     */
    virtual bool isEnd() = 0;

    /**
     * @brief Request the world pause.
     * @return Task finishing when the world took the request, refused with
     *         RSE_WORLD_TASK_FAIL_NOT_PERMITTED when the account does not administer the world.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> pause() = 0;

    /**
     * @brief Request the world resume.
     * @return Task finishing when the world took the request, refused with
     *         RSE_WORLD_TASK_FAIL_NOT_PERMITTED when the account does not administer the world.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> resume() = 0;

    /**
     * @brief Request the world terminate. Does nothing once the world ended or the handle was
     *        closed.
     * @return Task finishing when the world took the request, refused with
     *         RSE_WORLD_TASK_FAIL_NOT_PERMITTED when the account does not administer the world.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> terminate() = 0;

    /**
     * @brief Status of the world as this handle last heard it.
     */
    virtual RSE_WorldStatus getStatus() = 0;

    /**
     * @brief Block until the world is running.
     * @return True when the world is running, false when the world ended or the handle stopped
     *         being valid first.
     */
    virtual bool waitForRunning() = 0;

    /**
     * @brief Block until the world ends.
     * @return True when the world ended, false when the handle stopped being valid without hearing
     *         the end.
     */
    virtual bool waitForEnd() = 0;

    /**
     * @brief Block until the status differs from last_status, then return the status it reached.
     *        Returns last_status when the handle stopped being valid first.
     */
    virtual RSE_WorldStatus waitForStatusChange(RSE_WorldStatus last_status) = 0;

    /*****************************************************************
     * Messages
     *****************************************************************/
    /**
     * @brief Index of the newest message in the log, or RS_NULL_BIG_INDEX when empty.
     */
    virtual RBigIndex getNewestMessageIndex() = 0;

    /**
     * @brief Index of the oldest retained message; a cursor below it has missed entries.
     */
    virtual RBigIndex getOldestMessageIndex() = 0;

    /**
     * @brief Return up to max_count messages in [oldest_index, newest_index) at severity >= level.
     * @details Reads never remove. Results run oldest to newest; when capped, the newest are kept.
     */
    virtual std::vector<RS_WorldMessage> getMessagesMatching(
        RSize max_count = RS_MAX_SIZE,
        RBigIndex oldest_index = 0,
        RBigIndex newest_index = RS_NULL_BIG_INDEX,
        RSE_WorldMessageLevel level = RSE_WORLD_MESSAGE_INFO
    ) = 0;

    /**
     * @brief Block until the next message at severity >= level, then return it. Returns a message
     *        with index RS_NULL_BIG_INDEX when the handle stopped being valid first.
     */
    virtual RS_WorldMessage waitForMessage(
        RSE_WorldMessageLevel level = RSE_WORLD_MESSAGE_INFO
    ) = 0;

    /**
     * @brief Number of entries the message log retains.
     */
    virtual RSize getMessageBufferSize() = 0;

    /**
     * @brief Set the number of entries the message log retains; shrinking evicts the oldest.
     */
    virtual void setMessageBufferSize(RSize max_messages) = 0;

    /*****************************************************************
     * Modification transactions
     *****************************************************************/
    /**
     * @brief Open a modification transaction framing subsequent mutations.
     * @details The transaction holds every other thread's mutations until it is closed, so a
     * transaction left open leaves the world unmodifiable.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual void beginModificationTransaction() = 0;

    /**
     * @brief Close the current modification transaction. Does nothing on a thread that holds no
     *        open transaction.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual void endModificationTransaction() = 0;

    /*****************************************************************
     * Whole world
     *****************************************************************/
    /**
     * @brief Snapshot the world as an RSC_World characterization, its recorders and controllers
     *        among them.
     * @return Task carrying the snapshot, refused with RSE_WORLD_TASK_FAIL_NOT_PERMITTED when the
     *         account does not administer the world.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<rsc::RSC_World> getWorld() = 0;

    /**
     * @brief List the names of every characterization in the world.
     * @return Task carrying the names.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RS_WorldCharacterizationNames> getWorldCharacterizationNames() = 0;

    /**
     * @brief List the names of the characterizations this handle may modify.
     * @return Task carrying the names.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RS_WorldCharacterizationNames> getModifiableCharacterizationNames() = 0;

    /**
     * @brief List the names of the characterizations the account behind this handle holds.
     * @return Task carrying the names.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RS_WorldCharacterizationNames> getOwnedCharacterizationNames() = 0;

    /**
     * @brief What the named characterization is built on, one level.
     * @return Task carrying the names, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no
     *         characterization carries the name, and with RSE_WORLD_TASK_FAIL_NOT_HELD when the
     *         account neither holds the name nor administers the world.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<std::vector<RS_WorldCharacterizationName>> findDirectDependencies(
        const RS_WorldCharacterizationName& name
    ) = 0;

    /**
     * @brief What is built on the named characterization, one level.
     * @return Task carrying the names, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no
     *         characterization carries the name, and with RSE_WORLD_TASK_FAIL_NOT_HELD when the
     *         account neither holds the name nor administers the world.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<std::vector<RS_WorldCharacterizationName>> findDirectDependents(
        const RS_WorldCharacterizationName& name
    ) = 0;

    /**
     * @brief Remove the named characterization and everything built on it, dependents first, as
     *        one transaction.
     * @return Task tracking the named characterization's own removal, which the whole transaction
     *         shares. Refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no characterization carries
     *         the name, and with RSE_WORLD_TASK_FAIL_NOT_HELD when the account neither holds the
     *         name nor administers the world.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> removeWithDependents(const RS_WorldCharacterizationName& name) = 0;

    /**
     * @brief Apply a new simulation sub-characterization.
     * @return Task tracking the command, refused with RSE_WORLD_TASK_FAIL_NOT_PERMITTED when the
     *         account does not administer the world.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> setSimulation(const rsc::RSC_Simulation& simulation) = 0;

    /*****************************************************************
     * Resource
     *****************************************************************/
    /**
     * @brief Add a resource.
     * @return Task carrying the gid the world gave the resource.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> addResource(const rsc::RSC_ResourceVariant& resource) = 0;

    /**
     * @brief Remove the named resource.
     * @return Task tracking the command.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> removeResource(const std::string& name) = 0;

    /**
     * @brief Re-emit the named resource's characterization.
     * @return Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when
     *         no resource carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<rsc::RSC_ResourceVariant> findResource(const std::string& name) = 0;

    /**
     * @brief Resolve a resource name to its global id.
     * @return Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no resource
     *         carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> findResourceGID(const std::string& name) = 0;

    /**
     * @brief Resolve a global id to its resource name.
     * @return Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no resource
     *         carries the gid.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<std::string> findResourceName(RGid gid) = 0;

    /*****************************************************************
     * Essence
     *****************************************************************/
    /**
     * @brief Add an essence.
     * @return Task carrying the gid the world gave the essence.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> addEssence(const rsc::RSC_EssenceVariant& essence) = 0;

    /**
     * @brief Update the named essence.
     * @return Task carrying the gid of the essence.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid>
    updateEssence(const std::string& name, const rsc::RSC_EssenceVariant& essence) = 0;

    /**
     * @brief Remove the named essence.
     * @return Task tracking the command.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> removeEssence(const std::string& name) = 0;

    /**
     * @brief Re-emit the named essence's characterization.
     * @return Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when
     *         no essence carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<rsc::RSC_EssenceVariant> findEssence(const std::string& name) = 0;

    /**
     * @brief Resolve an essence name to its global id.
     * @return Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no essence
     *         carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> findEssenceGID(const std::string& name) = 0;

    /**
     * @brief Resolve a global id to its essence name.
     * @return Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no essence
     *         carries the gid.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<std::string> findEssenceName(RGid gid) = 0;

    /*****************************************************************
     * Entity
     *****************************************************************/
    /**
     * @brief Add an entity.
     * @return Task carrying the gid the world gave the entity.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> addEntity(const rsc::RSC_EntityVariant& entity) = 0;

    /**
     * @brief Remove the named entity.
     * @return Task tracking the command.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> removeEntity(const std::string& name) = 0;

    /**
     * @brief Freeze the named entity so it stops simulating or rendering while staying present.
     * @return Task tracking the command.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> freezeEntity(const std::string& name) = 0;

    /**
     * @brief Unfreeze the named entity so it resumes simulating or rendering.
     * @return Task tracking the command.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> unfreezeEntity(const std::string& name) = 0;

    /**
     * @brief Whether the named entity is currently frozen.
     * @return Task carrying the answer, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no entity
     *         carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<bool> isEntityFrozen(const std::string& name) = 0;

    /**
     * @brief Re-emit the named entity's characterization.
     * @return Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when
     *         no entity carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<rsc::RSC_EntityVariant> findEntity(const std::string& name) = 0;

    /**
     * @brief Resolve an entity name to its global id.
     * @return Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no entity
     *         carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> findEntityGID(const std::string& name) = 0;

    /**
     * @brief Resolve a global id to its entity name.
     * @return Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no entity
     *         carries the gid.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<std::string> findEntityName(RGid gid) = 0;

    /*****************************************************************
     * Record
     *****************************************************************/
    /**
     * @brief Add a record.
     * @return Task carrying the gid the world gave the record.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> addRecord(const rsc::RSC_RecordVariant& record) = 0;

    /**
     * @brief Remove the named record.
     * @return Task tracking the command.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> removeRecord(const std::string& name) = 0;

    /**
     * @brief Re-emit the named record's characterization.
     * @return Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when
     *         no record carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<rsc::RSC_RecordVariant> findRecord(const std::string& name) = 0;

    /**
     * @brief Resolve a record name to its global id.
     * @return Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no record
     *         carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> findRecordGID(const std::string& name) = 0;

    /**
     * @brief Resolve a global id to its record name.
     * @return Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no record
     *         carries the gid.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<std::string> findRecordName(RGid gid) = 0;

    /*****************************************************************
     * Signal
     *****************************************************************/
    /**
     * @brief Add a signal.
     * @return Task carrying the gid the world gave the signal.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> addSignal(const rsc::RSC_SignalVariant& signal) = 0;

    /**
     * @brief Remove the named signal.
     * @return Task tracking the command.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> removeSignal(const std::string& name) = 0;

    /**
     * @brief Re-emit the named signal's characterization.
     * @return Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when
     *         no signal carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<rsc::RSC_SignalVariant> findSignal(const std::string& name) = 0;

    /**
     * @brief Resolve a signal name to its global id.
     * @return Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no signal
     *         carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> findSignalGID(const std::string& name) = 0;

    /**
     * @brief Resolve a global id to its signal name.
     * @return Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no signal
     *         carries the gid.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<std::string> findSignalName(RGid gid) = 0;

    /*****************************************************************
     * Recorder
     *****************************************************************/
    /**
     * @brief Add a recorder.
     * @return Task carrying the gid the world gave the recorder.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> addRecorder(const rsc::RSC_RecorderVariant& recorder) = 0;

    /**
     * @brief Remove the named recorder.
     * @return Task tracking the command.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> removeRecorder(const std::string& name) = 0;

    /**
     * @brief Re-emit the named recorder's characterization.
     * @return Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when
     *         no recorder carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<rsc::RSC_RecorderVariant> findRecorder(const std::string& name) = 0;

    /**
     * @brief Resolve a recorder name to its global id.
     * @return Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no recorder
     *         carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> findRecorderGID(const std::string& name) = 0;

    /**
     * @brief Resolve a global id to its recorder name.
     * @return Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no recorder
     *         carries the gid.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<std::string> findRecorderName(RGid gid) = 0;

    /*****************************************************************
     * Controller
     *****************************************************************/
    /**
     * @brief Add a controller.
     * @return Task carrying the gid the world gave the controller.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> addController(const rsc::RSC_ControllerVariant& controller) = 0;

    /**
     * @brief Remove the named controller.
     * @return Task tracking the command.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<void> removeController(const std::string& name) = 0;

    /**
     * @brief Re-emit the named controller's characterization.
     * @return Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when
     *         no controller carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<rsc::RSC_ControllerVariant> findController(const std::string& name) = 0;

    /**
     * @brief Resolve a controller name to its global id.
     * @return Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no controller
     *         carries the name.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<RGid> findControllerGID(const std::string& name) = 0;

    /**
     * @brief Resolve a global id to its controller name.
     * @return Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no controller
     *         carries the gid.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    virtual RS_WorldTask<std::string> findControllerName(RGid gid) = 0;
};

}  // namespace rise

#endif  // RS_WORLD_HANDLE_H
