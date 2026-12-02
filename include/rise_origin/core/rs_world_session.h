// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SESSION_H
#define RS_WORLD_SESSION_H

#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "rise_origin/core/rs_world_callback.h"
#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/core/rs_world_session_access.h"
#include "rise_origin/core/rs_world_session_component.h"
#include "rise_origin/utils/concurrency/rs_mailbox.h"
#include "rise_origin/utils/concurrency/rs_thread_pool.h"
#include "rise_origin/utils/math/rs_float.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

class RS_WorldSessionDatabase;
class RS_WorldSessionHandle;

/**
 * @brief Owns a running world's handle and callback, and drives the components attached to it.
 * @details Each component gets its own handle and its own scope, and the step fans out to all of
 * them in parallel over one pool. The session is the only thing that touches the ownership
 * database, so a component asks it what it owns rather than keeping a list of its own.
 * @details A change is recorded only after its task succeeds, which the monitor thread waits for.
 * Every add and remove answers a task that finishes after the recording, so a caller that waited
 * for it reads ownership already up to date.
 */
class RS_WorldSession {
   public:
    /**
     * @brief Build a session over a running world.
     *
     * @param handle Handle on the world, which every component's handle passes calls down to.
     * @param callback Callback the step arrives on.
     * @param session_path File the ownership database is read from now and written to on
     *                     destruction, empty to keep the database in memory only.
     * @throws RS_InvalidArgumentException when the file exists and is not a database this class
     *         wrote.
     * @throws RS_ClosedException when the handle is no longer valid because the world ended or the
     *         handle was closed.
     * @throws RS_CommunicationException when the handle is no longer valid because the connection
     *         failed.
     */
    RS_WorldSession(
        std::shared_ptr<RS_WorldHandle> handle,
        std::shared_ptr<RS_WorldCallback> callback,
        std::string session_path = {}
    );

    ~RS_WorldSession();

    RS_WorldSession(const RS_WorldSession &) = delete;
    RS_WorldSession &operator=(const RS_WorldSession &) = delete;

    /**
     * @brief Whether a component is attached under the given name.
     */
    [[nodiscard]] bool hasComponent(const std::string &name) const;

    /**
     * @brief Attach a component under its name, giving it its own access.
     * @details The scope decides the component's power over the world. OWNED is the default
     * sandbox; FULL grants read and write over the whole world. Choosing it here is the permission
     * decision. One attach runs at a time. A step locks the attached components, so a call from
     * inside a step deadlocks.
     * @throws RS_InvalidArgumentException if the name is empty, begins with a digit, or carries
     *         anything outside a-z, A-Z, 0-9 and _.
     * @throws RS_DuplicateException if the name is the session's own or is already attached.
     */
    void addComponent(
        std::shared_ptr<RS_WorldSessionComponent> component,
        RSE_WorldSessionScope scope = RSE_WORLD_SESSION_SCOPE_OWNED
    );

    /**
     * @brief Detach the named component and forget what it owned.
     * @details The component gets no step after this returns. A step locks the attached
     * components, so a call from inside a step deadlocks.
     * @throws RS_NotFoundException if no component is attached under the name.
     */
    void removeComponent(const std::string &name);

    /**
     * @brief The core component, which owns the initial world and carries the user callback.
     */
    std::shared_ptr<RS_WorldSessionComponentGeneric> getCoreComponent();

    /**
     * @brief Write the ownership database to a file.
     *
     * @param path File to write, the session path when empty.
     * @throws RS_InvalidArgumentException when no path is given and the session has none.
     * @throws RS_IOException when the file cannot be written.
     */
    void save(const std::string &path = {});

    /**
     * @brief When blocking, wait until the world ends and then detach all components; otherwise
     * return at once and leave teardown to the destructor.
     */
    void run(bool is_blocking = true);

   protected:
    /// The handle and the access reach ownership through the session.
    friend class RS_WorldSessionHandle;
    friend class RS_WorldSessionAccess;

    /**
     * @brief Queue a component taking ownership of a name once its task succeeds.
     */
    template <typename T>
    RS_WorldTask<T> _queueTakeOwnership(
        RSE_WorldRSCType type,
        const std::string &name,
        const std::string &component_name,
        const RS_WorldTask<T> &task
    ) {
        if (name.empty()) return task;
        return RS_WorldTask<T>(
            _queueChange(type, name, component_name, RS_WorldTask<>(task), true)
        );
    }

    /**
     * @brief Queue clearing ownership of a name once its task succeeds.
     */
    template <typename T>
    RS_WorldTask<T> _queueDropOwnership(
        RSE_WorldRSCType type,
        const std::string &name,
        const RS_WorldTask<T> &task
    ) {
        if (name.empty()) return task;
        return RS_WorldTask<T>(_queueChange(type, name, {}, RS_WorldTask<>(task), false));
    }

    /**
     * @brief Returns the component owning a name, empty when nobody is.
     */
    std::string _findOwner(RSE_WorldRSCType type, const std::string &name);

    /**
     * @brief Returns the names a component owns.
     */
    RS_WorldCharacterizationNames _findOwnership(const std::string &component_name);

   private:
    /// One ownership change waiting for its task.
    struct OwnershipChange {
        /// Characterization kind.
        RSE_WorldRSCType type;

        /// Characterization name.
        std::string name;

        /// Component the change is about.
        std::string component_name;

        /// Task that must succeed before the change is recorded.
        RS_WorldTask<> task;

        /// Finished the way the task finished once the change is recorded.
        std::promise<RS_WorldTaskData> promise;

        /// Whether the change takes ownership or clears it.
        bool is_added = true;
    };

    /// The pool every component pushes its step onto.
    RS_ThreadPool _pool;

    /// The handle every component's handle passes calls down to.
    std::shared_ptr<RS_WorldHandle> _raw;

    /// The callback the step arrives on.
    std::shared_ptr<RS_WorldCallback> _callback;

    /// The cross-component bus.
    RS_WorldSessionMessageBroker _broker;

    /// This step's controllers.
    std::vector<RS_WorldController> _controllers;

    /// File the ownership database is written to on destruction, empty when there is none.
    std::string _session_path;

    /// What each component owns.
    std::unique_ptr<RS_WorldSessionDatabase> _database;

    /// The component standing for the session itself.
    std::shared_ptr<RS_WorldSessionComponentGeneric> _core_component;

    /// The attached components, keyed by name.
    std::unordered_map<std::string, std::shared_ptr<RS_WorldSessionComponent>> _components;

    /// Whether the components were detached, so run and the destructor cannot detach twice.
    bool _is_detached = false;

    /// Guards the attached components and the detached flag. A step locks it from start to end.
    mutable std::mutex _component_mutex;

    /// Held for a whole attach, so two components of one name cannot both be attached.
    std::mutex _attach_mutex;

    /// Ownership changes waiting for their tasks, oldest first. Closed to stop the monitor once
    /// it is empty.
    RS_Mailbox<OwnershipChange> _ownership_change_mailbox;

    /// The thread recording queued changes.
    std::thread _monitor_thread;

    /**
     * @brief Waits for each queued task and records its change in the database.
     */
    void _monitorThreadFunc();

    /**
     * @brief Records every queued change, then joins the monitor thread.
     */
    void _stopMonitor();

    /**
     * @brief Queues one change and answers the task that finishes after it is recorded. Answers
     *        the given task itself once the monitor is stopped, and records nothing.
     */
    RS_WorldTask<> _queueChange(
        RSE_WorldRSCType type,
        const std::string &name,
        const std::string &component_name,
        const RS_WorldTask<> &task,
        bool is_added
    );

    /**
     * @brief Records one change in the database, unless its task failed.
     */
    void _recordChange(
        RSE_WorldRSCType type,
        const std::string &name,
        const std::string &component_name,
        const RS_WorldTaskData &data,
        bool is_added
    );

    /**
     * @brief Reads the database from the session path, then loads every characterization kind.
     */
    void _loadDatabase();

    /**
     * @brief Drops the rows of one kind whose name the world no longer carries, then gives the
     *        core component every name the account owns that no component claims.
     */
    void _loadDatabaseKind(
        RSE_WorldRSCType type,
        const std::vector<std::string> &world_names,
        const std::vector<std::string> &owned_names
    );

    /**
     * @brief Builds one component's access.
     */
    RS_WorldSessionAccess _makeAccess(
        RSE_WorldSessionScope scope = RSE_WORLD_SESSION_SCOPE_OWNED,
        const std::string &name = {}
    );

    /**
     * @brief Builds the core component.
     */
    std::shared_ptr<RS_WorldSessionComponentGeneric> _makeCoreComponent();

    /**
     * @brief Detaches the core component and every other one, once.
     */
    void _detachComponents();

    /**
     * @brief Fans one step out over the pool and waits for it.
     */
    void _onCallback(RBigFloat time, std::vector<RS_WorldController> controllers);
};

}  // namespace rise

#endif  // RS_WORLD_SESSION_H
