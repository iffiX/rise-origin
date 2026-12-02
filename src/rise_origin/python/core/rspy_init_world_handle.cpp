// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include "core/rspy_init_world_handle.h"

/**
 * @brief Returns what a finished task carries as a Python object, None when it carries nothing.
 */
static nb::object rspyCastWorldTaskValue(const RS_Any &value) {
    if (value.empty()) return nb::none();
    if (value.is<RGid>()) return nb::cast(value.as<RGid>());
    if (value.is<bool>()) return nb::cast(value.as<bool>());
    if (value.is<std::string>()) return nb::cast(value.as<std::string>());
    if (value.is<rsc::RSC_World>()) return nb::cast(value.as<rsc::RSC_World>());
    if (value.is<RS_WorldCharacterizationNames>()) {
        return nb::cast(value.as<RS_WorldCharacterizationNames>());
    }
    if (value.is<std::vector<RS_WorldCharacterizationName>>()) {
        return nb::cast(value.as<std::vector<RS_WorldCharacterizationName>>());
    }
    if (value.is<rsc::RSC_ResourceVariant>()) return nb::cast(value.as<rsc::RSC_ResourceVariant>());
    if (value.is<rsc::RSC_EssenceVariant>()) return nb::cast(value.as<rsc::RSC_EssenceVariant>());
    if (value.is<rsc::RSC_EntityVariant>()) return nb::cast(value.as<rsc::RSC_EntityVariant>());
    if (value.is<rsc::RSC_RecordVariant>()) return nb::cast(value.as<rsc::RSC_RecordVariant>());
    if (value.is<rsc::RSC_SignalVariant>()) return nb::cast(value.as<rsc::RSC_SignalVariant>());
    if (value.is<rsc::RSC_RecorderVariant>()) return nb::cast(value.as<rsc::RSC_RecorderVariant>());
    if (value.is<rsc::RSC_ControllerVariant>()) {
        return nb::cast(value.as<rsc::RSC_ControllerVariant>());
    }
    RS_THROW(RS_InvalidCastException("A world task carries a value Python cannot read"));
}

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
        Completion state of a world task.

        A task is pending until its answer arrives, then terminal success or fail. Fail covers a
        refusal by the world and an answer that can never arrive.
    )doc"
    )
        .value("RSE_WORLD_TASK_PENDING", RSE_WORLD_TASK_PENDING)
        .value("RSE_WORLD_TASK_SUCCESS", RSE_WORLD_TASK_SUCCESS)
        .value("RSE_WORLD_TASK_FAIL", RSE_WORLD_TASK_FAIL)
        .export_values();

    nb::enum_<RSE_WorldTaskFailReason>(
        m,
        "RSE_WorldTaskFailReason",
        nb::is_arithmetic(),
        "Why the world refused a command or a query."
    )
        .value("RSE_WORLD_TASK_FAIL_NOT_FOUND", RSE_WORLD_TASK_FAIL_NOT_FOUND)
        .value("RSE_WORLD_TASK_FAIL_NAME_TAKEN", RSE_WORLD_TASK_FAIL_NAME_TAKEN)
        .value("RSE_WORLD_TASK_FAIL_NOT_HELD", RSE_WORLD_TASK_FAIL_NOT_HELD)
        .value("RSE_WORLD_TASK_FAIL_NOT_PERMITTED", RSE_WORLD_TASK_FAIL_NOT_PERMITTED)
        .value("RSE_WORLD_TASK_FAIL_HAS_DEPENDENTS", RSE_WORLD_TASK_FAIL_HAS_DEPENDENTS)
        .value(
            "RSE_WORLD_TASK_FAIL_INVALID_CHARACTERIZATION",
            RSE_WORLD_TASK_FAIL_INVALID_CHARACTERIZATION
        )
        .value("RSE_WORLD_TASK_FAIL_ROLLED_BACK", RSE_WORLD_TASK_FAIL_ROLLED_BACK)
        .value("RSE_WORLD_TASK_FAIL_EXECUTION", RSE_WORLD_TASK_FAIL_EXECUTION)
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
    nb::class_<RS_WorldTaskDataSuccess>(
        m, "RS_WorldTaskDataSuccess", "Task result for a command or a query the world accepted."
    )
        .def(nb::init<>())
        .def_prop_ro(
            "value",
            [](const RS_WorldTaskDataSuccess &self) { return rspyCastWorldTaskValue(self.value); },
            "What the command or the query produced, None when it produces nothing."
        );

    nb::class_<RS_WorldTaskDataFailed>(
        m, "RS_WorldTaskDataFailed", "Task result for a command or a query the world refused."
    )
        .def(nb::init<>())
        .def_rw("reason", &RS_WorldTaskDataFailed::reason, "Why the world refused.")
        .def_rw("error", &RS_WorldTaskDataFailed::error, "The refusal in words.");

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

    nb::class_<RSPY_WorldTask>(
        m,
        "RS_WorldTask",
        R"doc(
        The world's answer to one call on a handle, read once it arrives.

        A task ends in one of three ways: the world accepted the call, the world refused it, or
        the handle stopped being valid before the answer arrived. Only get and get_data raise.
    )doc"
    )
        .def(nb::init<>())
        .def("state", &RSPY_WorldTask::state, "Completion state without blocking.")
        .def(
            "is_finished",
            &RSPY_WorldTask::isFinished,
            "Whether the task has finished without blocking."
        )
        .def("is_valid", &RSPY_WorldTask::isValid, "Whether this task refers to a call.")
        .def(
            "wait",
            [](const RSPY_WorldTask &self) {
                nb::gil_scoped_release release;
                self.wait();
            },
            "Block until the task finishes."
        )
        .def(
            "wait_for",
            [](const RSPY_WorldTask &self, double timeout_seconds) {
                nb::gil_scoped_release release;
                return self.waitFor(std::chrono::duration<double>(timeout_seconds));
            },
            nb::arg("timeout_seconds"),
            R"doc(
            Block until the task finishes or the timeout elapses.

            Args:
                timeout_seconds: How long to wait.

            Returns:
                The completion state, RSE_WORLD_TASK_PENDING on timeout.
        )doc"
        )
        .def(
            "wait_until",
            [](const RSPY_WorldTask &self, std::chrono::system_clock::time_point time) {
                nb::gil_scoped_release release;
                return self.waitUntil(time);
            },
            nb::arg("time"),
            R"doc(
            Block until the task finishes or the time is reached.

            Args:
                time: The time to stop waiting at.

            Returns:
                The completion state, RSE_WORLD_TASK_PENDING when the time is reached first.
        )doc"
        )
        .def(
            "get",
            [](const RSPY_WorldTask &self) {
                RS_WorldTaskData data;
                {
                    nb::gil_scoped_release release;
                    self.get();
                    data = self.getData();
                }
                return rspyCastWorldTaskValue(data.as<RS_WorldTaskDataSuccess>().value);
            },
            R"doc(
            Block until the task finishes and return what the call produced.

            Returns:
                The gid of an add or an update, the characterization, names or answer of a query,
                None for a call that produces nothing.

            Raises:
                RS_NotFoundException: When the world refused with RSE_WORLD_TASK_FAIL_NOT_FOUND.
                RS_DuplicateException: When the world refused with RSE_WORLD_TASK_FAIL_NAME_TAKEN.
                RS_InvalidAccessException: When the world refused with RSE_WORLD_TASK_FAIL_NOT_HELD
                    or RSE_WORLD_TASK_FAIL_NOT_PERMITTED.
                RS_InvalidOperationException: When the world refused with
                    RSE_WORLD_TASK_FAIL_HAS_DEPENDENTS.
                RS_InvalidCharacterizationException: When the world refused with
                    RSE_WORLD_TASK_FAIL_INVALID_CHARACTERIZATION.
                RS_ExecutionException: When the world refused with RSE_WORLD_TASK_FAIL_ROLLED_BACK
                    or RSE_WORLD_TASK_FAIL_EXECUTION.
                RS_ClosedException: When the answer can never arrive because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the answer can never arrive because the
                    connection failed.
        )doc"
        )
        .def(
            "get_data",
            [](const RSPY_WorldTask &self) {
                nb::gil_scoped_release release;
                return self.getData();
            },
            R"doc(
            Block until the task finishes and return its untyped result, a refusal included. For
            code that passes a result on as it is. A caller reads the answer with get.

            Raises:
                RS_ClosedException: When the answer can never arrive because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the answer can never arrive because the
                    connection failed.
        )doc"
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

        Note:
            A call raises for one reason, the handle is no longer valid, which is_valid tells. It
            raises RS_ClosedException when the world ended or the handle was closed, and
            RS_CommunicationException when the connection failed. Only a call that returns a task,
            and begin/end_modification_transaction, can raise. terminate is the exception: it
            raises only when the connection failed. What the world answers, a refusal included, is
            carried by the task.
    )doc"
    )
        .def(
            "is_local",
            &RSPY_WorldHandle::is_local,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Whether the world this handle controls runs in this process.
        )doc"
        )
        .def(
            "is_valid",
            &RSPY_WorldHandle::is_valid,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Whether this handle can still send a call to the world.

            True until the handle hears the world ended, the handle is closed, or its connection
            fails. It never turns true again.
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

            The info is what the world last pushed to this handle. One key resolves to one source:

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
                The info value, or an empty string when the key is unknown or the world has not
                pushed it yet.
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

            Returns:
                Task finishing when the world took the request, refused with
                RSE_WORLD_TASK_FAIL_NOT_PERMITTED when the account does not administer the world.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "resume",
            &RSPY_WorldHandle::resume,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Request the world resume.

            Returns:
                Task finishing when the world took the request, refused with
                RSE_WORLD_TASK_FAIL_NOT_PERMITTED when the account does not administer the world.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "terminate",
            &RSPY_WorldHandle::terminate,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Request the world terminate. Does nothing once the world ended or the handle was
            closed.

            Returns:
                Task finishing when the world took the request, refused with
                RSE_WORLD_TASK_FAIL_NOT_PERMITTED when the account does not administer the world.

            Raises:
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "get_status",
            &RSPY_WorldHandle::get_status,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Status of the world as this handle last heard it.
        )doc"
        )
        .def(
            "wait_for_running",
            &RSPY_WorldHandle::wait_for_running,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Block until the world is running.

            Returns:
                True when the world is running, false when the world ended or the handle stopped
                being valid first.
        )doc"
        )
        .def(
            "wait_for_end",
            &RSPY_WorldHandle::wait_for_end,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Block until the world ends.

            Returns:
                True when the world ended, false when the handle stopped being valid without
                hearing the end.
        )doc"
        )
        .def(
            "wait_for_status_change",
            &RSPY_WorldHandle::wait_for_status_change,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("last_status"),
            R"doc(
            Block until the status differs from last_status, then return the status it reached.
            Returns last_status when the handle stopped being valid first.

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
            Block until the next message at severity >= level, then return it. Returns a message
            with index RS_NULL_BIG_INDEX when the handle stopped being valid first.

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

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "end_modification_transaction",
            &RSPY_WorldHandle::end_modification_transaction,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Close the current modification transaction. Does nothing on a thread that holds no
            open transaction.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "get_world",
            &RSPY_WorldHandle::get_world,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            Snapshot the world as an RSC_World characterization, its recorders and controllers
            among them.

            Returns:
                Task carrying the snapshot, refused with RSE_WORLD_TASK_FAIL_NOT_PERMITTED when the
                account does not administer the world.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "get_world_characterization_names",
            &RSPY_WorldHandle::get_world_characterization_names,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            List the names of every characterization in the world.

            Returns:
                Task carrying the names.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "get_modifiable_characterization_names",
            &RSPY_WorldHandle::get_modifiable_characterization_names,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            List the names of the characterizations this handle may modify.

            Returns:
                Task carrying the names.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "get_owned_characterization_names",
            &RSPY_WorldHandle::get_owned_characterization_names,
            nb::call_guard<nb::gil_scoped_release>(),
            R"doc(
            List the names of the characterizations the account behind this handle holds.

            Returns:
                Task carrying the names.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_direct_dependencies",
            &RSPY_WorldHandle::find_direct_dependencies,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            What the named characterization is built on, one level.

            Args:
                name: Kind and name of the characterization.

            Returns:
                Task carrying the kind and name of each characterization it is built on, refused
                with RSE_WORLD_TASK_FAIL_NOT_FOUND when no characterization carries the name, and
                with RSE_WORLD_TASK_FAIL_NOT_HELD when the account neither holds the name nor
                administers the world.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_direct_dependents",
            &RSPY_WorldHandle::find_direct_dependents,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            What is built on the named characterization, one level.

            Args:
                name: Kind and name of the characterization.

            Returns:
                Task carrying the kind and name of each characterization built on it, refused with
                RSE_WORLD_TASK_FAIL_NOT_FOUND when no characterization carries the name, and with
                RSE_WORLD_TASK_FAIL_NOT_HELD when the account neither holds the name nor
                administers the world.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "remove_with_dependents",
            &RSPY_WorldHandle::remove_with_dependents,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Remove the named characterization and everything built on it, dependents first, as
            one transaction.

            Args:
                name: Kind and name of the characterization.

            Returns:
                Task tracking the named characterization's own removal, which the whole
                transaction shares. Refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no
                characterization carries the name, and with RSE_WORLD_TASK_FAIL_NOT_HELD when the
                account neither holds the name nor administers the world.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task tracking the command, refused with RSE_WORLD_TASK_FAIL_NOT_PERMITTED when the
                account does not administer the world.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the gid the world gave the resource.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task tracking the command.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND
                when no resource carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_resource_gid",
            &RSPY_WorldHandle::find_resource_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve a resource name to its global id.

            Args:
                name: The name of the resource.

            Returns:
                Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no resource
                carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_resource_name",
            &RSPY_WorldHandle::find_resource_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its resource name.

            Args:
                gid: The global id of the resource.

            Returns:
                Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no resource
                carries the gid.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the gid the world gave the essence.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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
                essence: The essence to replace it with.

            Returns:
                Task carrying the gid of the essence.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task tracking the command.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND
                when no essence carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_essence_gid",
            &RSPY_WorldHandle::find_essence_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve an essence name to its global id.

            Args:
                name: The name of the essence.

            Returns:
                Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no essence
                carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_essence_name",
            &RSPY_WorldHandle::find_essence_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its essence name.

            Args:
                gid: The global id of the essence.

            Returns:
                Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no essence
                carries the gid.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the gid the world gave the entity.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task tracking the command.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task tracking the command.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task tracking the command.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the answer, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no
                entity carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND
                when no entity carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_entity_gid",
            &RSPY_WorldHandle::find_entity_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve an entity name to its global id.

            Args:
                name: The name of the entity.

            Returns:
                Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no entity
                carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_entity_name",
            &RSPY_WorldHandle::find_entity_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its entity name.

            Args:
                gid: The global id of the entity.

            Returns:
                Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no entity
                carries the gid.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the gid the world gave the record.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task tracking the command.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND
                when no record carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_record_gid",
            &RSPY_WorldHandle::find_record_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve a record name to its global id.

            Args:
                name: The name of the record.

            Returns:
                Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no record
                carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_record_name",
            &RSPY_WorldHandle::find_record_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its record name.

            Args:
                gid: The global id of the record.

            Returns:
                Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no record
                carries the gid.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the gid the world gave the signal.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task tracking the command.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND
                when no signal carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_signal_gid",
            &RSPY_WorldHandle::find_signal_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve a signal name to its global id.

            Args:
                name: The name of the signal.

            Returns:
                Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no signal
                carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_signal_name",
            &RSPY_WorldHandle::find_signal_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its signal name.

            Args:
                gid: The global id of the signal.

            Returns:
                Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no signal
                carries the gid.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the gid the world gave the recorder.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task tracking the command.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND
                when no recorder carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_recorder_gid",
            &RSPY_WorldHandle::find_recorder_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve a recorder name to its global id.

            Args:
                name: The name of the recorder.

            Returns:
                Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no recorder
                carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_recorder_name",
            &RSPY_WorldHandle::find_recorder_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its recorder name.

            Args:
                gid: The global id of the recorder.

            Returns:
                Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no recorder
                carries the gid.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the gid the world gave the controller.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task tracking the command.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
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

            Returns:
                Task carrying the characterization, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND
                when no controller carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_controller_gid",
            &RSPY_WorldHandle::find_controller_gid,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("name"),
            R"doc(
            Resolve a controller name to its global id.

            Args:
                name: The name of the controller.

            Returns:
                Task carrying the gid, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no controller
                carries the name.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        )
        .def(
            "find_controller_name",
            &RSPY_WorldHandle::find_controller_name,
            nb::call_guard<nb::gil_scoped_release>(),
            nb::arg("gid"),
            R"doc(
            Resolve a global id to its controller name.

            Args:
                gid: The global id of the controller.

            Returns:
                Task carrying the name, refused with RSE_WORLD_TASK_FAIL_NOT_FOUND when no controller
                carries the gid.

            Raises:
                RS_ClosedException: When the handle is no longer valid because the world ended or
                    the handle was closed.
                RS_CommunicationException: When the handle is no longer valid because the
                    connection failed.
        )doc"
        );
}
