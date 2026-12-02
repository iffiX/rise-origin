# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Tests for RS_WorldSession and the scoped handle it hands its components.

The tests walk what a component may do, in order:

1. Attaching a component, which takes a name of its own.
2. Reading under the owned scope, which reaches the whole world.
3. Writing under the owned scope, which reaches only what the component made.
4. Writing under the full scope, which reaches everything.
5. The three name views, which say what is there, what is writable, and what is held.
6. Holding a name, which follows the command that succeeded.
7. A world that has gone, where a session is refused and an unsubmitted command fails.

A session is in-process, so a test costs a world rather than a socket. Every
world is paced to the wall clock and holds a couple of voxels, so nothing drifts
out of range while a test runs. Each test builds its own world inline; there are
no shared fixtures by design, matching the other suites.
"""

import threading

import pytest

import rise_origin as rs
from rise_origin import rsc


def _make_world(name):
    """Build a two-voxel world paced to the wall clock."""
    return rsc.World(
        name,
        essences=[
            rsc.essence.Material("m"),
            rsc.essence.MaterialPhysicalPropertyRigid(
                "mp", material_reference="m", density=1000.0
            ),
        ],
        entities=[
            rsc.entity.StructureVoxel(
                "cube",
                origin_position=(0.0, 0.0, 0.2),
                material_references=["m"],
                bodies=[rsc.entity.StructureVoxelBody.box(2, 2, 2, voxel_size=0.01)],
            )
        ],
        simulation=rsc.simulation.Simulation(
            time=rsc.simulation.Time(is_aligned_to_wallclock=True),
            runtime=rsc.simulation.Runtime(log_level="warn"),
        ),
    )


def _make_voxel(name, x):
    """Build a one-voxel entity at a place along x."""
    return rsc.entity.StructureVoxel(
        name,
        origin_position=(x, 0.0, 0.2),
        material_references=["m"],
        bodies=[rsc.entity.StructureVoxelBody.box(1, 1, 1, voxel_size=0.01)],
    )


def _make_session(name):
    """Start a world and return the engine holding it and its session."""
    engine = rs.RiseOrigin("cpu")
    handle, callback = engine.hello(_make_world(name))
    session = rs.RS_WorldSession(handle, callback)
    session.get_core_component().get_handle().wait_for_running()
    return engine, session


def _add_component(session, name, scope=rs.RSE_WORLD_SESSION_SCOPE_OWNED):
    """Attach a generic component under a name and return its scoped handle."""
    component = rs.RS_WorldSessionComponentGeneric(name)
    session.add_component(component, scope)
    return component.get_handle()


# ---------------------------------------------------------------------------
# 1. Attaching a component
# ---------------------------------------------------------------------------


def test_a_component_is_attached_under_its_name():
    engine, session = _make_session("attach")
    try:
        _add_component(session, "watcher")
        assert session.has_component("watcher") is True
        assert session.has_component("walker") is False
    finally:
        engine.stop()


def test_the_core_component_name_cannot_be_taken():
    engine, session = _make_session("core_name")
    try:
        with pytest.raises(rs.RS_LogicException):
            _add_component(session, "core")
    finally:
        engine.stop()


def test_a_taken_component_name_is_refused():
    engine, session = _make_session("taken_name")
    try:
        _add_component(session, "watcher")
        with pytest.raises(rs.RS_LogicException):
            _add_component(session, "watcher")
    finally:
        engine.stop()


def test_a_name_attached_from_many_threads_is_taken_once():
    engine, session = _make_session("taken_once")
    try:
        thread_num = 8
        barrier = threading.Barrier(thread_num)
        outcomes = []

        def attach_watcher():
            barrier.wait()
            try:
                _add_component(session, "watcher")
                outcomes.append("attached")
            except rs.RS_DuplicateException:
                outcomes.append("refused")

        threads = [threading.Thread(target=attach_watcher) for _ in range(thread_num)]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()

        assert outcomes.count("attached") == 1
        assert outcomes.count("refused") == thread_num - 1
        assert session.has_component("watcher") is True
    finally:
        engine.stop()


def test_removing_a_component_detaches_it():
    engine, session = _make_session("detach")
    try:
        _add_component(session, "watcher")
        session.remove_component("watcher")
        assert session.has_component("watcher") is False
    finally:
        engine.stop()


def test_removing_an_unknown_component_raises():
    engine, session = _make_session("detach_unknown")
    try:
        with pytest.raises(rs.RS_LogicException):
            session.remove_component("nobody")
    finally:
        engine.stop()


def test_components_are_attached_and_removed_while_steps_run():
    engine, session = _make_session("attach_under_steps")
    try:
        # A controller makes every control step reach the session, and the callback takes the GIL
        # on each of them.
        core = session.get_core_component()
        core.get_handle().add_controller(rsc.controller.ControllerLocal("brain")).wait()
        step_num = [0]
        is_stepped = threading.Event()

        def count_step(time, controllers):
            step_num[0] += 1
            is_stepped.set()

        core.set_callback(count_step)
        assert is_stepped.wait(10.0)

        for i in range(50):
            _add_component(session, f"watcher{i}")
            session.remove_component(f"watcher{i}")
            assert session.has_component(f"watcher{i}") is False

        # The steps still arrive after the last removal.
        step_num_after_removal = step_num[0]
        is_stepped.clear()
        assert is_stepped.wait(10.0)
        assert step_num[0] > step_num_after_removal
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 2. Reading under the owned scope
# ---------------------------------------------------------------------------


def test_a_component_reads_the_whole_world():
    engine, session = _make_session("read")
    try:
        handle = _add_component(session, "watcher")
        assert "cube" in list(handle.get_world_characterization_names().get().entities)
        assert "m" in list(handle.get_world_characterization_names().get().essences)
        assert handle.get_world().get() is not None
    finally:
        engine.stop()


def test_a_component_finds_an_entity_it_did_not_make():
    engine, session = _make_session("find")
    try:
        handle = _add_component(session, "watcher")
        gid = handle.find_entity_gid("cube").get()
        assert handle.find_entity_name(gid).get() == "cube"
        assert handle.find_entity("cube").get() is not None
    finally:
        engine.stop()


def test_finding_an_unknown_entity_raises():
    engine, session = _make_session("find_unknown")
    try:
        handle = _add_component(session, "watcher")
        with pytest.raises(rs.RS_LogicException):
            handle.find_entity("nobody").get()
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 3. Writing under the owned scope
# ---------------------------------------------------------------------------


def test_a_component_holds_what_it_made():
    engine, session = _make_session("hold")
    try:
        handle = _add_component(session, "watcher")
        task = handle.add_entity(_make_voxel("mine", 0.05))
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        assert list(handle.get_owned_characterization_names().get().entities) == [
            "mine"
        ]
    finally:
        engine.stop()


def test_a_component_cannot_modify_what_another_made():
    engine, session = _make_session("wall")
    try:
        owner = _add_component(session, "watcher")
        rival = _add_component(session, "walker")
        owner.add_entity(_make_voxel("mine", 0.05)).wait()

        # The task carries the refusal and its reason.
        task = rival.remove_entity("mine")
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
        assert task.get_data().value.reason == rs.RSE_WORLD_TASK_FAIL_NOT_HELD
        with pytest.raises(rs.RS_InvalidAccessException):
            task.get()
    finally:
        engine.stop()


def test_a_component_cannot_modify_the_world_it_was_given():
    engine, session = _make_session("given")
    try:
        handle = _add_component(session, "watcher")

        # The task carries the refusal and its reason.
        removed = handle.remove_entity("cube")
        removed.wait()
        assert removed.state() == rs.RSE_WORLD_TASK_FAIL
        assert removed.get_data().value.reason == rs.RSE_WORLD_TASK_FAIL_NOT_HELD

        frozen = handle.freeze_entity("cube")
        frozen.wait()
        assert frozen.state() == rs.RSE_WORLD_TASK_FAIL
        assert frozen.get_data().value.reason == rs.RSE_WORLD_TASK_FAIL_NOT_HELD
    finally:
        engine.stop()


def test_a_name_another_component_holds_is_refused():
    engine, session = _make_session("taken")
    try:
        owner = _add_component(session, "watcher")
        rival = _add_component(session, "walker")
        owner.add_entity(_make_voxel("taken", 0.05)).wait()

        task = rival.add_entity(_make_voxel("taken", 0.06))
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
        assert list(rival.get_owned_characterization_names().get().entities) == []
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 4. Writing under the full scope
# ---------------------------------------------------------------------------


def test_a_full_component_modifies_the_world_it_was_given():
    engine, session = _make_session("full_given")
    try:
        handle = _add_component(session, "keeper", rs.RSE_WORLD_SESSION_SCOPE_FULL)
        task = handle.remove_entity("cube")
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
    finally:
        engine.stop()


def test_a_full_component_removes_what_another_made():
    engine, session = _make_session("full_other")
    try:
        owner = _add_component(session, "watcher")
        keeper = _add_component(session, "keeper", rs.RSE_WORLD_SESSION_SCOPE_FULL)
        owner.add_entity(_make_voxel("mine", 0.05)).wait()

        task = keeper.remove_entity("mine")
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
    finally:
        engine.stop()


def test_a_full_component_holds_only_what_it_made():
    engine, session = _make_session("full_hold")
    try:
        owner = _add_component(session, "watcher")
        keeper = _add_component(session, "keeper", rs.RSE_WORLD_SESSION_SCOPE_FULL)
        owner.add_entity(_make_voxel("mine", 0.05)).wait()
        assert list(keeper.get_owned_characterization_names().get().entities) == []

        keeper.add_entity(_make_voxel("theirs", 0.06)).wait()
        assert list(keeper.get_owned_characterization_names().get().entities) == [
            "theirs"
        ]
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 5. The three name views
# ---------------------------------------------------------------------------


def test_world_names_carry_everything_in_the_world():
    engine, session = _make_session("view_world")
    try:
        owner = _add_component(session, "watcher")
        rival = _add_component(session, "walker")
        owner.add_entity(_make_voxel("mine", 0.05)).wait()
        assert sorted(rival.get_world_characterization_names().get().entities) == [
            "cube",
            "mine",
        ]
    finally:
        engine.stop()


def test_owned_names_carry_only_what_it_made():
    engine, session = _make_session("view_owned")
    try:
        owner = _add_component(session, "watcher")
        rival = _add_component(session, "walker")
        owner.add_entity(_make_voxel("mine", 0.05)).wait()
        assert list(owner.get_owned_characterization_names().get().entities) == ["mine"]
        assert list(rival.get_owned_characterization_names().get().entities) == []
    finally:
        engine.stop()


def test_modifiable_names_are_its_own_under_the_owned_scope():
    engine, session = _make_session("view_modifiable")
    try:
        handle = _add_component(session, "watcher")
        assert list(handle.get_modifiable_characterization_names().get().entities) == []

        handle.add_entity(_make_voxel("mine", 0.05)).wait()
        assert list(handle.get_modifiable_characterization_names().get().entities) == [
            "mine"
        ]
    finally:
        engine.stop()


def test_modifiable_names_are_the_world_under_the_full_scope():
    engine, session = _make_session("view_full")
    try:
        owner = _add_component(session, "watcher")
        keeper = _add_component(session, "keeper", rs.RSE_WORLD_SESSION_SCOPE_FULL)
        owner.add_entity(_make_voxel("mine", 0.05)).wait()
        assert sorted(
            keeper.get_modifiable_characterization_names().get().entities
        ) == [
            "cube",
            "mine",
        ]
    finally:
        engine.stop()


def test_the_name_views_cover_every_kind():
    engine, session = _make_session("view_kinds")
    try:
        handle = _add_component(session, "watcher")
        handle.add_essence(rsc.essence.Material("mine_m")).wait()
        handle.add_entity(_make_voxel("mine", 0.05)).wait()
        handle.add_controller(rsc.controller.ControllerLocal("mine_c")).wait()
        handle.add_record(
            rsc.record.IntersectRegionSphere(
                "mine_r", radius=0.1, target_controller_reference="mine_c"
            )
        ).wait()
        handle.add_signal(
            rsc.signal.Force(
                "mine_s",
                structure_name="mine",
                source_controller_reference="mine_c",
                body_sid=0,
                segment_bid=0,
            )
        ).wait()

        owned = handle.get_owned_characterization_names().get()
        assert list(owned.essences) == ["mine_m"]
        assert list(owned.entities) == ["mine"]
        assert list(owned.records) == ["mine_r"]
        assert list(owned.signals) == ["mine_s"]
        assert list(owned.controllers) == ["mine_c"]
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 6. Holding a name
# ---------------------------------------------------------------------------


def test_a_failed_add_holds_nothing():
    engine, session = _make_session("failed_add")
    try:
        handle = _add_component(session, "watcher")
        task = handle.add_entity(
            rsc.entity.StructureVoxel(
                "mine",
                origin_position=(0.05, 0.0, 0.2),
                material_references=["nobody"],
                bodies=[rsc.entity.StructureVoxelBody.box(1, 1, 1, voxel_size=0.01)],
            )
        )
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
        assert list(handle.get_owned_characterization_names().get().entities) == []
    finally:
        engine.stop()


def test_a_removed_name_is_no_longer_held():
    engine, session = _make_session("removed")
    try:
        handle = _add_component(session, "watcher")
        handle.add_entity(_make_voxel("mine", 0.05)).wait()
        handle.remove_entity("mine").wait()
        assert list(handle.get_owned_characterization_names().get().entities) == []
    finally:
        engine.stop()


def test_a_name_another_component_removed_is_no_longer_held():
    engine, session = _make_session("removed_by_other")
    try:
        owner = _add_component(session, "watcher")
        keeper = _add_component(session, "keeper", rs.RSE_WORLD_SESSION_SCOPE_FULL)
        owner.add_entity(_make_voxel("mine", 0.05)).wait()
        keeper.remove_entity("mine").wait()

        # The object is gone, so the name it went under is free for anyone.
        assert list(owner.get_owned_characterization_names().get().entities) == []
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 7. A world that has gone
# ---------------------------------------------------------------------------


def test_a_session_over_a_stopped_world_is_refused():
    engine = rs.RiseOrigin("cpu")
    handle, callback = engine.hello(_make_world("stopped"))
    handle.wait_for_running()
    engine.stop()
    with pytest.raises(rs.RS_ClosedException):
        rs.RS_WorldSession(handle, callback)


def test_a_command_never_submitted_fails_when_the_world_stops():
    engine, session = _make_session("unsubmitted")
    handle = _add_component(session, "watcher")

    # The transaction is never closed, so the command never reaches the world.
    handle.begin_modification_transaction()
    task = handle.add_entity(_make_voxel("mine", 0.05))
    engine.stop()

    task.wait()
    assert task.state() == rs.RSE_WORLD_TASK_FAIL
    with pytest.raises(rs.RS_ClosedException):
        task.get()
