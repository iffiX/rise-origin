// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "core/rspy_init_world_handle.h"

void initRSPYWorldHandle(nb::module_ &m) {
    /*****************************************************************
     * Enums
     *****************************************************************/
    nb::enum_<RSE_WorldMessageLevel>(
        m, "RSE_WorldMessageLevel", nb::is_arithmetic(), "Severity of a world message."
    )
        .value("RSE_WORLD_MESSAGE_INFO", RSE_WORLD_MESSAGE_INFO)
        .value("RSE_WORLD_MESSAGE_WARNING", RSE_WORLD_MESSAGE_WARNING)
        .value("RSE_WORLD_MESSAGE_ERROR", RSE_WORLD_MESSAGE_ERROR)
        .export_values();

    nb::enum_<RSE_WorldTaskState>(
        m,
        "RSE_WorldTaskState",
        nb::is_arithmetic(),
        R"doc(
        Completion state of a world command task.

        A task is pending until its command finishes, then terminal success or fail. A failure is
        carried as data on the task result, never thrown.
    )doc"
    )
        .value("RSE_WORLD_TASK_PENDING", RSE_WORLD_TASK_PENDING)
        .value("RSE_WORLD_TASK_SUCCESS", RSE_WORLD_TASK_SUCCESS)
        .value("RSE_WORLD_TASK_FAIL", RSE_WORLD_TASK_FAIL)
        .export_values();

    /*****************************************************************
     * World messages
     *****************************************************************/
    nb::class_<RS_WorldMessage>(
        m,
        "RS_WorldMessage",
        R"doc(
        One entry in a world's message log.

        Entries live in a bounded ring keyed by a monotonic index and are never removed by reads.
    )doc"
    )
        .def(nb::init<>())
        .def_ro("index", &RS_WorldMessage::index, "Index of this message in the log.")
        .def_ro("time", &RS_WorldMessage::time, "Time this message was posted.")
        .def_ro("level", &RS_WorldMessage::level, "Severity of this message.")
        .def_ro("text", &RS_WorldMessage::text, "Text of this message.");

    /*****************************************************************
     * World tasks
     *****************************************************************/
    nb::class_<RS_WorldTaskDataCreated>(
        m, "RS_WorldTaskDataCreated", "Task result carrying the gid a world add operation assigned."
    )
        .def(nb::init<>())
        .def_rw("gid", &RS_WorldTaskDataCreated::gid, "Global id the add operation assigned.")
        .def_rw("name", &RS_WorldTaskDataCreated::name, "Name of the created object.");

    nb::class_<RS_WorldTaskDataSuccess>(
        m,
        "RS_WorldTaskDataSuccess",
        "Task result for a command that succeeded without producing an object."
    )
        .def(nb::init<>());

    nb::class_<RS_WorldTaskDataFailed>(
        m, "RS_WorldTaskDataFailed", "Task result for a command that failed."
    )
        .def(nb::init<>())
        .def_rw("error", &RS_WorldTaskDataFailed::error, "Error message describing the failure.");

    nb::class_<RS_WorldTaskData>(m, "RS_WorldTaskData", "Result body carried by a world task.")
        .def(nb::init<>())
        .def_prop_ro(
            "value",
            [](const RS_WorldTaskData &self) -> nb::object {
                if (self.index() == RS_NULL_INDEX) return nb::none();
                nb::object result = nb::none();
                self.visit([&](auto &held) { result = nb::cast(held); });
                return result;
            },
            "The held task result, or None when empty."
        );

    nb::class_<RS_WorldTask>(
        m,
        "RS_WorldTask",
        R"doc(
        Completion of a single deferred world command.

        The outcome is delivered as data, so get never raises for a finished command.
    )doc"
    )
        .def(nb::init<>())
        .def("state", &RS_WorldTask::state, "Completion state without blocking.")
        .def(
            "is_finished",
            &RS_WorldTask::isFinished,
            "Whether the command has finished without blocking."
        )
        .def("is_valid", &RS_WorldTask::isValid, "Whether this task refers to a command.")
        .def(
            "wait",
            [](const RS_WorldTask &self) {
                nb::gil_scoped_release release;
                self.wait();
            },
            "Block until the command finishes."
        )
        .def(
            "wait_for",
            [](const RS_WorldTask &self, double timeout_seconds) {
                nb::gil_scoped_release release;
                return self.waitFor(std::chrono::duration<double>(timeout_seconds));
            },
            nb::arg("timeout_seconds"),
            R"doc(
            Block until the command finishes or the timeout elapses.

            Args:
                timeout_seconds: How long to wait.

            Returns:
                The completion state, or RSE_WORLD_TASK_PENDING on timeout.
        )doc"
        )
        .def(
            "wait_for_success",
            [](const RS_WorldTask &self) {
                nb::gil_scoped_release release;
                self.waitForSuccess();
            },
            R"doc(
            Block until the command finishes, throwing what it failed with.

            Raises:
                RS_ExecutionException: Carrying the reason the command failed.
        )doc"
        )
        .def(
            "get",
            [](const RS_WorldTask &self) {
                nb::gil_scoped_release release;
                return self.get();
            },
            "Block until the command finishes and return its result."
        );

    /*****************************************************************
     * World handle
     *****************************************************************/

    nb::class_<RSPY_WorldHandle>(
        m,
        "RS_WorldHandle",
        R"doc(
        Handle to a running world.

        Exposes lifecycle control and name-keyed add, update, remove and find over the seven
        characterization kinds: resource, essence, entity, record, signal, recorder, controller. An
        atomic sequence of mutations is framed by begin/end_modification_transaction.

        Every add, update, remove, freeze, unfreeze and set_simulation answers with a task and never
        raises, so a refusal comes back as a failed task carrying its reason: the world is not
        running, the characterization is invalid, the name is already taken, the name is one this
        handle does not hold, the name is one nobody holds. A finder by name raises
        RS_NotFoundException, while a finder for a gid or for the name behind a gid answers with
        RS_NULL_INDEX or an empty string.

        A call that reads or drives the world waits for it to start running, and one made after it
        ended answers empty rather than waiting.

        Note:
            A handle that reaches the world over a connection answers the same, and adds one failure
            of its own: any of its calls raises RS_CommunicationException when the connection failed.
    )doc"
    )
        .def(
            "name",
            &RSPY_WorldHandle::name,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Name of the world this handle controls.
        )doc"
        )
        .def(
            "get_info",
            &RSPY_WorldHandle::get_info,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("info_name"),
            R"doc(
            Query a named piece of world or system info as a string.

            One key resolves to one source:

            - device_memory_used / device_memory_capacity: device memory in bytes.
            - host_memory_used / host_memory_capacity: host memory in bytes.
            - device_name: the compute device as type:id such as cuda:0.
            - world_load: smoothed wall-clock time spent per second of advanced sim time, so 0.1
              means the world runs ten times faster than real time, and empty while paused.
            - world_dynamic_voxel_num: number of dynamic voxels.
            - world_bvh_dynamic_voxel_num: number of voxels in the dynamic voxel BVH.
            - world_static_voxel_num: number of static voxels.
            - world_dynamic_rigid_body_num: number of dynamic rigid bodies.
            - world_static_rigid_body_num: number of static rigid bodies.
            - world_link_num: number of links.
            - world_constraint_joint_num: number of constraint joints.
            - world_contact_num: number of rigid body contacts.

            Args:
                info_name: The info key.

            Returns:
                The info value, or an empty string when the key is unknown.
        )doc"
        )
        .def(
            "is_pending",
            &RSPY_WorldHandle::is_pending,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            True while the world is uninitialized or initializing.
        )doc"
        )
        .def(
            "is_running",
            &RSPY_WorldHandle::is_running,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            True while the world is running.
        )doc"
        )
        .def(
            "is_paused",
            &RSPY_WorldHandle::is_paused,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            True while the world is paused.
        )doc"
        )
        .def(
            "is_end",
            &RSPY_WorldHandle::is_end,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            True once the world has ended, terminated or errored.
        )doc"
        )
        .def(
            "pause",
            &RSPY_WorldHandle::pause,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Request the world pause.
        )doc"
        )
        .def(
            "resume",
            &RSPY_WorldHandle::resume,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Request the world resume.
        )doc"
        )
        .def(
            "terminate",
            &RSPY_WorldHandle::terminate,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Request the world terminate.
        )doc"
        )
        .def(
            "get_status",
            &RSPY_WorldHandle::get_status,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Current world status.
        )doc"
        )
        .def(
            "wait_for_running",
            &RSPY_WorldHandle::wait_for_running,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Block until the world is running; false if it ended first.
        )doc"
        )
        .def(
            "wait_for_end",
            &RSPY_WorldHandle::wait_for_end,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Block until the world ends.
        )doc"
        )
        .def(
            "wait_for_status_change",
            &RSPY_WorldHandle::wait_for_status_change,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("last_status"),
            R"doc(
            Block until the status differs from last_status, then return the status it reached.

            Args:
                last_status: The status the caller last saw.
        )doc"
        )
        .def(
            "get_newest_message_index",
            &RSPY_WorldHandle::get_newest_message_index,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Index of the newest message in the log, or RS_NULL_BIG_INDEX when empty.
        )doc"
        )
        .def(
            "get_oldest_message_index",
            &RSPY_WorldHandle::get_oldest_message_index,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Index of the oldest retained message; a cursor below it has missed entries.
        )doc"
        )
        .def(
            "get_messages_matching",
            &RSPY_WorldHandle::get_messages_matching,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("max_count") = RS_MAX_SIZE,
            nb::arg("oldest_index") = 0,
            nb::arg("newest_index") = RS_NULL_BIG_INDEX,
            nb::arg("level") = RSE_WORLD_MESSAGE_INFO,
            R"doc(
            Return up to max_count messages in [oldest_index, newest_index) at severity >= level.

            Reads never remove. Results run oldest to newest; when capped, the newest are kept.

            Args:
                max_count: How many messages to return at most.
                oldest_index: The first index to read from.
                newest_index: The index to stop before, RS_NULL_BIG_INDEX for the newest.
                level: The lowest severity to return.
        )doc"
        )
        .def(
            "wait_for_message",
            &RSPY_WorldHandle::wait_for_message,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("level") = RSE_WORLD_MESSAGE_INFO,
            R"doc(
            Block until the next message at severity >= level, then return it.

            Args:
                level: The lowest severity to wait for.
        )doc"
        )
        .def(
            "get_message_buffer_size",
            &RSPY_WorldHandle::get_message_buffer_size,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Number of entries the message log retains.
        )doc"
        )
        .def(
            "set_message_buffer_size",
            &RSPY_WorldHandle::set_message_buffer_size,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("max_messages"),
            R"doc(
            Set the number of entries the message log retains; shrinking evicts the oldest.

            Args:
                max_messages: How many entries to retain.
        )doc"
        )
        .def(
            "begin_modification_transaction",
            &RSPY_WorldHandle::begin_modification_transaction,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Open a modification transaction framing subsequent mutations.

            The transaction holds every other thread's mutations until it is closed, so a
            transaction left open leaves the world unmodifiable.
        )doc"
        )
        .def(
            "end_modification_transaction",
            &RSPY_WorldHandle::end_modification_transaction,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Close the current modification transaction.
        )doc"
        )
        .def(
            "get_world",
            &RSPY_WorldHandle::get_world,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Snapshot the world as an RSC_World characterization, its recorders and controllers
            among them.
        )doc"
        )
        .def(
            "get_world_characterization_names",
            &RSPY_WorldHandle::get_world_characterization_names,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            List the names of every characterization in the world.
        )doc"
        )
        .def(
            "get_modifiable_characterization_names",
            &RSPY_WorldHandle::get_modifiable_characterization_names,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            List the names of the characterizations this handle may modify.
        )doc"
        )
        .def(
            "get_owned_characterization_names",
            &RSPY_WorldHandle::get_owned_characterization_names,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            List the names of the characterizations the account behind this handle holds.
        )doc"
        )
        .def(
            "find_direct_dependencies",
            &RSPY_WorldHandle::find_direct_dependencies,
            nb::arg("name"),
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            What the named characterization is built on, one level.

            Args:
                name: Kind and name of the characterization.

            Returns:
                The kind and name of each characterization it is built on.

            Raises:
                RS_NotFoundException: When no characterization carries the name.
                RS_InvalidAccessException: When the account behind this handle neither holds
                    the name nor administers the world.
        )doc"
        )
        .def(
            "find_direct_dependents",
            &RSPY_WorldHandle::find_direct_dependents,
            nb::arg("name"),
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            What is built on the named characterization, one level.

            Args:
                name: Kind and name of the characterization.

            Returns:
                The kind and name of each characterization built on it.

            Raises:
                RS_NotFoundException: When no characterization carries the name.
                RS_InvalidAccessException: When the account behind this handle neither holds
                    the name nor administers the world.
        )doc"
        )
        .def(
            "remove_with_dependents",
            &RSPY_WorldHandle::remove_with_dependents,
            nb::arg("name"),
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Remove the named characterization and everything built on it, dependents first, as
            one transaction.

            Args:
                name: Kind and name of the characterization.

            Returns:
                Task tracking the named characterization's own removal, which the whole
                transaction shares.

            Raises:
                RS_NotFoundException: When no characterization carries the name.
                RS_InvalidAccessException: When the account behind this handle neither holds
                    the name nor administers the world.
        )doc"
        )
        .def(
            "set_simulation",
            &RSPY_WorldHandle::set_simulation,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("simulation"),
            R"doc(
            Apply a new simulation sub-characterization.

            Args:
                simulation: The simulation to apply.
        )doc"
        )
        .def(
            "add_resource",
            &RSPY_WorldHandle::add_resource,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("resource"),
            R"doc(
            Add a resource.

            Args:
                resource: The resource to add.
        )doc"
        )
        .def(
            "remove_resource",
            &RSPY_WorldHandle::remove_resource,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Remove the named resource.

            Args:
                name: The name of the resource.
        )doc"
        )
        .def(
            "find_resource",
            &RSPY_WorldHandle::find_resource,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Re-emit the named resource's characterization.

            Args:
                name: The name of the resource.

            Raises:
                RS_NotFoundException: When no resource carries the name.
        )doc"
        )
        .def(
            "find_resource_gid",
            &RSPY_WorldHandle::find_resource_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve a resource name to its global id, or RS_NULL_INDEX if absent.

            Args:
                name: The name of the resource.
        )doc"
        )
        .def(
            "find_resource_name",
            &RSPY_WorldHandle::find_resource_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its resource name, or empty if absent.

            Args:
                gid: The global id of the resource.
        )doc"
        )
        .def(
            "add_essence",
            &RSPY_WorldHandle::add_essence,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("essence"),
            R"doc(
            Add an essence.

            Args:
                essence: The essence to add.
        )doc"
        )
        .def(
            "update_essence",
            &RSPY_WorldHandle::update_essence,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            nb::arg("essence"),
            R"doc(
            Update the named essence.

            Args:
                name: The name of the essence.
                essence: The essence holding the new values.
        )doc"
        )
        .def(
            "remove_essence",
            &RSPY_WorldHandle::remove_essence,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Remove the named essence.

            Args:
                name: The name of the essence.
        )doc"
        )
        .def(
            "find_essence",
            &RSPY_WorldHandle::find_essence,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Re-emit the named essence's characterization.

            Args:
                name: The name of the essence.

            Raises:
                RS_NotFoundException: When no essence carries the name.
        )doc"
        )
        .def(
            "find_essence_gid",
            &RSPY_WorldHandle::find_essence_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve an essence name to its global id, or RS_NULL_INDEX if absent.

            Args:
                name: The name of the essence.
        )doc"
        )
        .def(
            "find_essence_name",
            &RSPY_WorldHandle::find_essence_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its essence name, or empty if absent.

            Args:
                gid: The global id of the essence.
        )doc"
        )
        .def(
            "add_entity",
            &RSPY_WorldHandle::add_entity,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("entity"),
            R"doc(
            Add an entity.

            Args:
                entity: The entity to add.
        )doc"
        )
        .def(
            "remove_entity",
            &RSPY_WorldHandle::remove_entity,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Remove the named entity.

            Args:
                name: The name of the entity.
        )doc"
        )
        .def(
            "freeze_entity",
            &RSPY_WorldHandle::freeze_entity,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Freeze the named entity so it stops simulating or rendering while staying present.

            Args:
                name: The name of the entity.
        )doc"
        )
        .def(
            "unfreeze_entity",
            &RSPY_WorldHandle::unfreeze_entity,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Unfreeze the named entity so it resumes simulating or rendering.

            Args:
                name: The name of the entity.
        )doc"
        )
        .def(
            "is_entity_frozen",
            &RSPY_WorldHandle::is_entity_frozen,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Whether the named entity is currently frozen.

            Args:
                name: The name of the entity.
        )doc"
        )
        .def(
            "find_entity",
            &RSPY_WorldHandle::find_entity,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Re-emit the named entity's characterization.

            Args:
                name: The name of the entity.

            Raises:
                RS_NotFoundException: When no entity carries the name.
        )doc"
        )
        .def(
            "find_entity_gid",
            &RSPY_WorldHandle::find_entity_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve an entity name to its global id, or RS_NULL_INDEX if absent.

            Args:
                name: The name of the entity.
        )doc"
        )
        .def(
            "find_entity_name",
            &RSPY_WorldHandle::find_entity_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its entity name, or empty if absent.

            Args:
                gid: The global id of the entity.
        )doc"
        )
        .def(
            "add_record",
            &RSPY_WorldHandle::add_record,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("record"),
            R"doc(
            Add a record.

            Args:
                record: The record to add.
        )doc"
        )
        .def(
            "remove_record",
            &RSPY_WorldHandle::remove_record,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Remove the named record.

            Args:
                name: The name of the record.
        )doc"
        )
        .def(
            "find_record",
            &RSPY_WorldHandle::find_record,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Re-emit the named record's characterization.

            Args:
                name: The name of the record.

            Raises:
                RS_NotFoundException: When no record carries the name.
        )doc"
        )
        .def(
            "find_record_gid",
            &RSPY_WorldHandle::find_record_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve a record name to its global id, or RS_NULL_INDEX if absent.

            Args:
                name: The name of the record.
        )doc"
        )
        .def(
            "find_record_name",
            &RSPY_WorldHandle::find_record_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its record name, or empty if absent.

            Args:
                gid: The global id of the record.
        )doc"
        )
        .def(
            "add_signal",
            &RSPY_WorldHandle::add_signal,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("signal"),
            R"doc(
            Add a signal.

            Args:
                signal: The signal to add.
        )doc"
        )
        .def(
            "remove_signal",
            &RSPY_WorldHandle::remove_signal,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Remove the named signal.

            Args:
                name: The name of the signal.
        )doc"
        )
        .def(
            "find_signal",
            &RSPY_WorldHandle::find_signal,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Re-emit the named signal's characterization.

            Args:
                name: The name of the signal.

            Raises:
                RS_NotFoundException: When no signal carries the name.
        )doc"
        )
        .def(
            "find_signal_gid",
            &RSPY_WorldHandle::find_signal_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve a signal name to its global id, or RS_NULL_INDEX if absent.

            Args:
                name: The name of the signal.
        )doc"
        )
        .def(
            "find_signal_name",
            &RSPY_WorldHandle::find_signal_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its signal name, or empty if absent.

            Args:
                gid: The global id of the signal.
        )doc"
        )
        .def(
            "add_recorder",
            &RSPY_WorldHandle::add_recorder,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("recorder"),
            R"doc(
            Add a recorder.

            Args:
                recorder: The recorder to add.
        )doc"
        )
        .def(
            "remove_recorder",
            &RSPY_WorldHandle::remove_recorder,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Remove the named recorder.

            Args:
                name: The name of the recorder.
        )doc"
        )
        .def(
            "find_recorder",
            &RSPY_WorldHandle::find_recorder,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Re-emit the named recorder's characterization.

            Args:
                name: The name of the recorder.

            Raises:
                RS_NotFoundException: When no recorder carries the name.
        )doc"
        )
        .def(
            "find_recorder_gid",
            &RSPY_WorldHandle::find_recorder_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve a recorder name to its global id, or RS_NULL_INDEX if absent.

            Args:
                name: The name of the recorder.
        )doc"
        )
        .def(
            "find_recorder_name",
            &RSPY_WorldHandle::find_recorder_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its recorder name, or empty if absent.

            Args:
                gid: The global id of the recorder.
        )doc"
        )
        .def(
            "add_controller",
            &RSPY_WorldHandle::add_controller,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("controller"),
            R"doc(
            Add a controller.

            Args:
                controller: The controller to add.
        )doc"
        )
        .def(
            "remove_controller",
            &RSPY_WorldHandle::remove_controller,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Remove the named controller.

            Args:
                name: The name of the controller.
        )doc"
        )
        .def(
            "find_controller",
            &RSPY_WorldHandle::find_controller,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Re-emit the named controller's characterization.

            Args:
                name: The name of the controller.

            Raises:
                RS_NotFoundException: When no controller carries the name.
        )doc"
        )
        .def(
            "find_controller_gid",
            &RSPY_WorldHandle::find_controller_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve a controller name to its global id, or RS_NULL_INDEX if absent.

            Args:
                name: The name of the controller.
        )doc"
        )
        .def(
            "find_controller_name",
            &RSPY_WorldHandle::find_controller_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its controller name, or empty if absent.

            Args:
                gid: The global id of the controller.
        )doc"
        );
}
