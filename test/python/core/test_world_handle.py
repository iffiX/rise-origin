# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Tests for RS_WorldHandle, the one door into a running world.

The tests walk what the handle answers, in order:

1. Reading the world, by name, by gid, and as a whole characterization.
2. Adding and removing, where a name that is taken fails rather than raises.
3. Freezing an entity, which holds it out of the step until it is let back in.
4. Transactions, which hold their calls until the closing bracket.
5. Tasks, which carry the state of the call they stand for and the reason of a refusal.
6. The message log, which the handle bounds and reads back.
7. Status, which pause and resume move.
8. Dependencies, which the handle answers one level at a time and removes in order.
9. Load, where transactions arriving one after another leave the world stepping.
10. The handle once it is no longer valid, which still reads and no longer calls.

Every world is paced to the wall clock and holds a couple of voxels, so nothing
drifts out of range while a test runs. Each test builds its own world inline;
there are no shared fixtures by design, matching the other suites.
"""

import datetime
import threading
import time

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


def _make_handle(name):
    """Start a world and return the engine holding it and its handle."""
    engine = rs.RiseOrigin("cpu")
    handle, _ = engine.hello(_make_world(name))
    handle.wait_for_running()
    return engine, handle


def _is_found(task):
    """Wait for a find and answer whether the world found what was asked for."""
    task.wait()
    return task.state() == rs.RSE_WORLD_TASK_SUCCESS


def _keep_materials_in_flight(handle, is_stopped, tasks, in_flight_num):
    """Add and remove one material after another until stopped.

    Args:
        handle: Handle of the running world.
        is_stopped: Event that ends the loop.
        tasks: List every submitted task is appended to.
        in_flight_num: How many tasks are left unfinished at a time.
    """
    index = 0
    while not is_stopped.is_set():
        name = f"load{index}"
        material = rs.RSC_EssenceVariant(rsc.essence.Material(name))
        tasks.append(handle.add_essence(material))
        tasks.append(handle.remove_essence(name))
        index += 1
        if len(tasks) > in_flight_num:
            tasks[-in_flight_num - 1].wait()


def _wait_until(is_ready, timeout_seconds=10.0):
    """Wait until the check passes, and return whether it did."""
    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        if is_ready():
            return True
        time.sleep(0.01)
    return is_ready()


# ---------------------------------------------------------------------------
# 1. Reading the world
# ---------------------------------------------------------------------------


def test_handle_carries_the_world_name():
    engine, handle = _make_handle("named")
    try:
        assert handle.name() == "named"
    finally:
        engine.stop()


def test_handle_returns_the_world_it_runs():
    engine, handle = _make_handle("whole")
    try:
        world = handle.get_world().get()
        assert world.name == "whole"
        assert [entity.name for entity in world.entities] == ["cube"]
    finally:
        engine.stop()


def test_handle_finds_an_entity_by_name_and_gid():
    engine, handle = _make_handle("finding")
    try:
        gid = handle.find_entity_gid("cube").get()
        assert handle.find_entity_name(gid).get() == "cube"
        assert handle.find_entity("cube").get() is not None
    finally:
        engine.stop()


def test_finding_an_unknown_entity_raises():
    engine, handle = _make_handle("finding_unknown")
    try:
        with pytest.raises(rs.RS_LogicException):
            handle.find_entity("nobody").get()
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 2. Adding and removing
# ---------------------------------------------------------------------------


def test_an_added_entity_lands_in_the_world():
    engine, handle = _make_handle("adding")
    try:
        task = handle.add_entity(_make_voxel("added", 0.05))
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        assert _is_found(handle.find_entity_gid("added"))
        assert "added" in list(handle.get_world_characterization_names().get().entities)
    finally:
        engine.stop()


def test_the_running_world_has_its_own_copy_of_what_it_was_given():
    world = _make_world("own_copy")
    engine = rs.RiseOrigin("cpu")
    handle, _ = engine.hello(world)
    try:
        handle.wait_for_running()
        voxel = _make_voxel("added", 0.05)
        handle.add_entity(voxel).wait()

        # A write to an object after the world was given it does not reach the world.
        world.entities[0].origin_position = (9.0, 0.0, 0.2)
        voxel.origin_position = (9.0, 0.0, 0.2)
        cube = handle.find_entity("cube").get().value
        added = handle.find_entity("added").get().value
        assert cube.origin_position.x == pytest.approx(0.0)
        assert added.origin_position.x == pytest.approx(0.05)
    finally:
        engine.stop()


def test_a_removed_entity_leaves_the_world():
    engine, handle = _make_handle("removing")
    try:
        handle.add_entity(_make_voxel("added", 0.05)).wait()
        task = handle.remove_entity("added")
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        assert "added" not in list(
            handle.get_world_characterization_names().get().entities
        )
    finally:
        engine.stop()


def test_adding_a_taken_name_fails_its_task():
    engine, handle = _make_handle("taken")
    try:
        task = handle.add_entity(_make_voxel("cube", 0.05))
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
    finally:
        engine.stop()


def test_a_floor_and_a_cosmic_background_get_gids():
    engine, handle = _make_handle("singletons")
    try:
        floor = handle.add_entity(
            rs.RSC_EntityVariant(rsc.entity.FloorFlat("floor", material_reference="m"))
        )
        sky = handle.add_entity(rs.RSC_EntityVariant(rsc.entity.CosmicBackgroundGradient("sky")))
        for task, name in ((floor, "floor"), (sky, "sky")):
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
            gid = task.get()
            assert handle.find_entity_gid(name).get() == gid
            assert handle.find_entity_name(gid).get() == name
    finally:
        engine.stop()


def test_an_updated_essence_keeps_its_gid():
    engine, handle = _make_handle("update_keeps_gid")
    try:
        handle.add_essence(rs.RSC_EssenceVariant(rsc.essence.Material("m2"))).wait()
        gid = handle.find_essence_gid("m2").get()
        task = handle.update_essence("m2", rs.RSC_EssenceVariant(rsc.essence.Material("m2")))
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        assert task.get() == gid
        assert handle.find_essence_gid("m2").get() == gid
    finally:
        engine.stop()


def test_a_refused_add_does_not_poison_the_next_add():
    # The far structure takes its material and, through it, the grid texture, then is
    # refused for its range. Both were reserved and never committed, and the next flush
    # must let them go without touching the device.
    world = _make_world("refused_add")
    world.resources = [rsc.resource.TextureGrid("grid")]
    world.essences = list(world.essences) + [
        rsc.essence.Material("m2"),
        rsc.essence.MaterialPhysicalPropertyRigid(
            "mp2", material_reference="m2", density=1000.0
        ),
        rsc.essence.MaterialOpticalPropertySimpleMicrofacet(
            "mo2", material_reference="m2", albedo_texture_reference="grid"
        ),
    ]
    engine = rs.RiseOrigin("cpu")
    handle, _ = engine.hello(world)
    handle.wait_for_running()
    try:
        far = rsc.entity.StructureVoxel(
            "far",
            origin_position=(1500.0, 0.0, 0.2),
            material_references=["m2"],
            bodies=[rsc.entity.StructureVoxelBody.box(1, 1, 1, voxel_size=0.01)],
        )
        refused = handle.add_entity(far)
        refused.wait()
        assert refused.state() == rs.RSE_WORLD_TASK_FAIL

        task = handle.add_entity(_make_voxel("near", 0.05))
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        assert handle.is_running() is True
    finally:
        engine.stop()


def test_two_adds_from_two_threads_both_land():
    engine, handle = _make_handle("two_threads")
    try:
        # Each entity gets a material of its own, so the two adds share no name
        # and run in the world at the same time.
        for name in ("ma", "mb"):
            handle.add_essence(rs.RSC_EssenceVariant(rsc.essence.Material(name))).wait()
            handle.add_essence(
                rs.RSC_EssenceVariant(
                    rsc.essence.MaterialPhysicalPropertyRigid(
                        f"{name}_rigid", material_reference=name, density=1000.0
                    )
                )
            ).wait()

        tasks = {}

        def add_entity(name, material_name, x):
            entity = rsc.entity.StructureVoxel(
                name,
                origin_position=(x, 0.0, 0.2),
                material_references=[material_name],
                bodies=[rsc.entity.StructureVoxelBody.box(2, 2, 2, voxel_size=0.01)],
            )
            tasks[name] = handle.add_entity(entity)
            tasks[name].wait()

        threads = [
            threading.Thread(target=add_entity, args=("a", "ma", 0.1)),
            threading.Thread(target=add_entity, args=("b", "mb", 0.2)),
        ]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()

        for name in ("a", "b"):
            assert tasks[name].state() == rs.RSE_WORLD_TASK_SUCCESS
        names = list(handle.get_world_characterization_names().get().entities)
        assert sorted(names) == ["a", "b", "cube"]
    finally:
        engine.stop()


def test_removing_an_unknown_entity_fails_its_task():
    engine, handle = _make_handle("removing_unknown")
    try:
        task = handle.remove_entity("nobody")
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 3. Freezing an entity
# ---------------------------------------------------------------------------


def test_a_frozen_entity_reports_itself_frozen():
    engine, handle = _make_handle("freezing")
    try:
        assert handle.is_entity_frozen("cube").get() is False
        handle.freeze_entity("cube").wait()
        assert handle.is_entity_frozen("cube").get() is True
        handle.unfreeze_entity("cube").wait()
        assert handle.is_entity_frozen("cube").get() is False
    finally:
        engine.stop()


def test_freezing_an_unknown_entity_fails_its_task():
    engine, handle = _make_handle("freezing_unknown")
    try:
        task = handle.freeze_entity("nobody")
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 4. Transactions
# ---------------------------------------------------------------------------


def test_a_transaction_lands_all_at_once():
    engine, handle = _make_handle("transaction")
    try:
        handle.begin_modification_transaction()
        # The transaction is submitted when the bracket closes, so its tasks are
        # collected here and waited for after it.
        tasks = [
            handle.add_entity(_make_voxel(f"held{i}", 0.05 + 0.02 * i))
            for i in range(3)
        ]
        assert all(task.is_finished() is False for task in tasks)
        handle.end_modification_transaction()

        for task in tasks:
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        names = list(handle.get_world_characterization_names().get().entities)
        assert sorted(names) == ["cube", "held0", "held1", "held2"]
    finally:
        engine.stop()


def test_a_transaction_with_a_material_and_an_entity_lands_both():
    engine, handle = _make_handle("transaction_material")
    try:
        handle.begin_modification_transaction()
        tasks = [
            handle.add_essence(rs.RSC_EssenceVariant(rsc.essence.Material("m2"))),
            handle.add_essence(
                rs.RSC_EssenceVariant(
                    rsc.essence.MaterialPhysicalPropertyRigid(
                        "m2_rigid", material_reference="m2", density=1000.0
                    )
                )
            ),
            handle.add_entity(
                rsc.entity.StructureVoxel(
                    "on_m2",
                    origin_position=(0.1, 0.0, 0.2),
                    material_references=["m2"],
                    bodies=[
                        rsc.entity.StructureVoxelBody.box(2, 2, 2, voxel_size=0.01)
                    ],
                )
            ),
        ]
        handle.end_modification_transaction()

        for task in tasks:
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        assert _is_found(handle.find_essence_gid("m2"))
        assert _is_found(handle.find_entity_gid("on_m2"))

        # An add that holds no material runs after it like any other.
        task = handle.add_entity(_make_voxel("after", 0.3))
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
    finally:
        engine.stop()


def test_a_transaction_updates_an_essence_it_adds():
    engine, handle = _make_handle("transaction_update")
    try:
        handle.begin_modification_transaction()
        added = handle.add_essence(rs.RSC_EssenceVariant(rsc.essence.Material("m2")))
        updated = handle.update_essence(
            "m2", rs.RSC_EssenceVariant(rsc.essence.Material("m2"))
        )
        handle.end_modification_transaction()

        added.wait()
        updated.wait()
        assert added.state() == rs.RSE_WORLD_TASK_SUCCESS
        assert updated.state() == rs.RSE_WORLD_TASK_SUCCESS

        # The update takes the gid the add of the same transaction drew.
        gid = handle.find_essence_gid("m2").get()
        assert added.get() == gid
        assert updated.get() == gid
    finally:
        engine.stop()


def test_a_transaction_can_be_opened_again():
    engine, handle = _make_handle("transaction_twice")
    try:
        for i in range(2):
            handle.begin_modification_transaction()
            task = handle.add_entity(_make_voxel(f"held{i}", 0.05 + 0.02 * i))
            handle.end_modification_transaction()
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
    finally:
        engine.stop()


def test_ending_a_transaction_that_was_never_begun_does_nothing():
    engine, handle = _make_handle("transaction_unbegun")
    try:
        handle.end_modification_transaction()
        task = handle.add_entity(_make_voxel("added", 0.05))
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
    finally:
        engine.stop()


def test_a_transaction_is_ended_only_by_the_thread_that_began_it():
    engine, handle = _make_handle("transaction_owner")
    try:
        handle.begin_modification_transaction()
        task = handle.add_entity(_make_voxel("held", 0.05))

        # Another thread's end does nothing, so the command stays held.
        other = threading.Thread(target=handle.end_modification_transaction)
        other.start()
        other.join()
        assert task.state() == rs.RSE_WORLD_TASK_PENDING

        handle.end_modification_transaction()
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
    finally:
        engine.stop()


def test_a_transaction_with_a_refused_add_lands_nothing():
    engine, handle = _make_handle("transaction_refused")
    try:
        handle.begin_modification_transaction()
        first = handle.add_entity(_make_voxel("first", 0.05))
        second = handle.add_entity(_make_voxel("second", 0.07))
        # The name is taken by the initial world, so the whole transaction rolls back.
        third = handle.add_entity(_make_voxel("cube", 0.09))
        handle.end_modification_transaction()

        for task in (first, second, third):
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_FAIL
        names = list(handle.get_world_characterization_names().get().entities)
        assert names == ["cube"]
    finally:
        engine.stop()


def test_a_transaction_removes_and_adds_one_name():
    engine, handle = _make_handle("transaction_replace")
    try:
        handle.begin_modification_transaction()
        removed = handle.remove_entity("cube")
        added = handle.add_entity(_make_voxel("cube", 0.05))
        handle.end_modification_transaction()

        for task in (removed, added):
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        names = list(handle.get_world_characterization_names().get().entities)
        assert names == ["cube"]
        assert handle.find_entity_gid("cube").get() == added.get()
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 5. Tasks
# ---------------------------------------------------------------------------


def test_a_task_carries_what_it_created():
    engine, handle = _make_handle("task_created")
    try:
        task = handle.add_entity(_make_voxel("added", 0.05))
        task.wait()
        assert task.is_valid() is True
        assert task.is_finished() is True
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        assert task.get() == handle.find_entity_gid("added").get()
    finally:
        engine.stop()


def test_a_task_never_submitted_fails_when_the_world_stops():
    engine, handle = _make_handle("task_unsubmitted")

    # The transaction is never closed, so the command never reaches the world.
    handle.begin_modification_transaction()
    task = handle.add_entity(_make_voxel("added", 0.05))
    engine.stop()

    assert task.is_finished() is True
    assert task.state() == rs.RSE_WORLD_TASK_FAIL
    with pytest.raises(rs.RS_ClosedException):
        task.get()
    with pytest.raises(rs.RS_ClosedException):
        task.get_data()


def test_a_task_waited_with_a_deadline_finishes():
    engine, handle = _make_handle("task_deadline")
    try:
        task = handle.add_entity(_make_voxel("added", 0.05))
        assert task.wait_for(5.0) == rs.RSE_WORLD_TASK_SUCCESS
        later = datetime.datetime.now() + datetime.timedelta(seconds=5)
        removed = handle.remove_entity("added")
        assert removed.wait_until(later) == rs.RSE_WORLD_TASK_SUCCESS
        assert removed.get() is None
    finally:
        engine.stop()


def test_a_name_that_is_not_there_is_refused_as_not_found():
    engine, handle = _make_handle("refused_not_found")
    try:
        for task in (
            handle.find_entity("nobody"),
            handle.find_entity_gid("nobody"),
            handle.find_entity_name(12345),
            handle.is_entity_frozen("nobody"),
            handle.remove_entity("nobody"),
        ):
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_FAIL
            refusal = task.get_data().value
            assert refusal.reason == rs.RSE_WORLD_TASK_FAIL_NOT_FOUND
            with pytest.raises(rs.RS_NotFoundException):
                task.get()
    finally:
        engine.stop()


def test_a_name_that_is_taken_is_refused_as_name_taken():
    engine, handle = _make_handle("refused_name_taken")
    try:
        task = handle.add_entity(_make_voxel("cube", 0.05))
        task.wait()
        assert task.get_data().value.reason == rs.RSE_WORLD_TASK_FAIL_NAME_TAKEN
        with pytest.raises(rs.RS_DuplicateException):
            task.get()
    finally:
        engine.stop()


def test_a_command_rolled_back_with_its_transaction_says_so():
    engine, handle = _make_handle("refused_rolled_back")
    try:
        handle.begin_modification_transaction()
        first = handle.add_entity(_make_voxel("first", 0.05))
        taken = handle.add_entity(_make_voxel("cube", 0.09))
        handle.end_modification_transaction()
        first.wait()
        assert taken.get_data().value.reason == rs.RSE_WORLD_TASK_FAIL_NAME_TAKEN
        assert first.get_data().value.reason == rs.RSE_WORLD_TASK_FAIL_ROLLED_BACK
        with pytest.raises(rs.RS_ExecutionException):
            first.get()
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 6. The message log
# ---------------------------------------------------------------------------


def test_a_healthy_world_says_nothing():
    engine, handle = _make_handle("messages_quiet")
    try:
        assert handle.get_messages_matching() == []
        assert handle.get_newest_message_index() == rs.RS_NULL_BIG_INDEX
        assert handle.get_oldest_message_index() == rs.RS_NULL_BIG_INDEX
    finally:
        engine.stop()


def test_a_failed_command_is_posted_to_the_log():
    engine, handle = _make_handle("messages")
    try:
        # A structure beyond the dynamic world range is refused, and the refusal is
        # what the world posts.
        task = handle.add_entity(_make_voxel("far", 1500.0))
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL

        messages = handle.get_messages_matching()
        assert len(messages) == 1
        assert messages[-1].level == rs.RSE_WorldMessageLevel.RSE_WORLD_MESSAGE_ERROR
        assert messages[-1].index == handle.get_newest_message_index()
        assert "far" in messages[-1].text
    finally:
        engine.stop()


def test_the_message_buffer_size_is_kept():
    engine, handle = _make_handle("message_buffer")
    try:
        handle.set_message_buffer_size(4)
        assert handle.get_message_buffer_size() == 4
        assert len(handle.get_messages_matching()) <= 4
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 7. Status
# ---------------------------------------------------------------------------


def test_a_running_world_reports_itself_running():
    engine, handle = _make_handle("status_running")
    try:
        assert handle.is_running() is True
        assert handle.is_paused() is False
        assert handle.is_end() is False
        assert handle.get_status() == rs.RSE_WorldStatus.RSE_WORLD_RUNNING
    finally:
        engine.stop()


def test_pause_and_resume_move_the_status():
    engine, handle = _make_handle("status_paused")
    try:
        status = handle.get_status()
        handle.pause()
        assert (
            handle.wait_for_status_change(status) == rs.RSE_WorldStatus.RSE_WORLD_PAUSED
        )
        assert handle.is_paused() is True

        handle.resume()
        assert (
            handle.wait_for_status_change(rs.RSE_WorldStatus.RSE_WORLD_PAUSED)
            == rs.RSE_WorldStatus.RSE_WORLD_RUNNING
        )
        assert handle.is_running() is True
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 8. Dependencies
# ---------------------------------------------------------------------------


def _mount_camera(handle):
    """Add a voxel and a camera mounted on it, and answer the two names."""
    handle.add_entity(_make_voxel("base", 0.05)).wait()
    handle.add_entity(
        rsc.entity.CameraPerspectiveRigidBodyLinked(
            "cam",
            structure_name="base",
            image_width=1,
            image_height=1,
            samples_per_pixel=1,
        )
    ).wait()
    base = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ENTITY, "base")
    cam = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ENTITY, "cam")
    return base, cam


def test_the_handle_answers_what_is_built_on_what():
    engine, handle = _make_handle("dependencies")
    try:
        base, cam = _mount_camera(handle)
        material = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ESSENCE, "m")
        assert handle.find_direct_dependents(base).get() == [cam]
        assert handle.find_direct_dependencies(cam).get() == [base]
        assert handle.find_direct_dependencies(base).get() == [material]
        assert handle.find_direct_dependents(cam).get() == []
    finally:
        engine.stop()


def test_removing_with_dependents_takes_the_camera_with_the_voxel():
    engine, handle = _make_handle("remove_with_dependents")
    try:
        base, cam = _mount_camera(handle)
        # On its own the voxel is refused, since the camera is built on it.
        refused = handle.remove_entity("base")
        refused.wait()
        assert refused.state() == rs.RSE_WORLD_TASK_FAIL
        assert "cam" in refused.get_data().value.error
        assert refused.get_data().value.reason == rs.RSE_WORLD_TASK_FAIL_HAS_DEPENDENTS
        with pytest.raises(rs.RS_InvalidOperationException):
            refused.get()

        task = handle.remove_with_dependents(base)
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        names = list(handle.get_world_characterization_names().get().entities)
        assert names == ["cube"]
        with pytest.raises(rs.RS_NotFoundException):
            handle.find_direct_dependents(base).get()
    finally:
        engine.stop()


def test_asking_about_an_unknown_name_raises():
    engine, handle = _make_handle("dependencies_unknown")
    try:
        nobody = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ENTITY, "nobody")
        with pytest.raises(rs.RS_NotFoundException):
            handle.find_direct_dependencies(nobody).get()
        with pytest.raises(rs.RS_NotFoundException):
            handle.remove_with_dependents(nobody).get()
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 9. Load
# ---------------------------------------------------------------------------


def test_the_world_keeps_stepping_while_transactions_keep_arriving():
    engine = rs.RiseOrigin("cpu")
    handle, callback = engine.hello(_make_world("stepping_under_load"))
    handle.wait_for_running()
    try:
        handle.add_controller(
            rs.RSC_ControllerVariant(rsc.controller.ControllerLocal("counter"))
        ).wait()
        stepped = []
        callback.set_callback(lambda time, controllers: stepped.append(time))

        is_stopped = threading.Event()
        tasks = []
        submitter = threading.Thread(
            target=_keep_materials_in_flight, args=(handle, is_stopped, tasks, 8)
        )
        submitter.start()
        try:
            # The control steps counted from here on all come with transactions in
            # flight.
            assert _wait_until(lambda: len(tasks) >= 8) is True
            step_num = len(stepped)
            is_stepping = _wait_until(lambda: len(stepped) >= step_num + 5)
        finally:
            is_stopped.set()
            submitter.join()
        assert is_stepping is True

        for task in tasks:
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
    finally:
        engine.stop()


# ---------------------------------------------------------------------------
# 10. The handle once it is no longer valid
# ---------------------------------------------------------------------------


def test_a_handle_is_valid_until_its_world_ends():
    engine, handle = _make_handle("valid_until_end")
    assert handle.is_local() is True
    assert handle.is_valid() is True
    assert handle.terminate().get() is None
    assert handle.wait_for_end() is True
    assert handle.is_valid() is False
    engine.stop()


def test_a_handle_is_not_valid_once_its_engine_stopped():
    engine, handle = _make_handle("valid_until_stop")
    engine.stop()
    assert handle.is_valid() is False


def test_an_ended_world_is_still_read_through_its_handle():
    engine, handle = _make_handle("read_after_end")
    handle.terminate().get()
    assert handle.wait_for_end() is True
    engine.stop()

    assert handle.name() == "read_after_end"
    assert handle.get_info("device_name") != ""
    assert handle.get_info("nothing") == ""
    assert handle.is_end() is True
    assert handle.is_running() is False
    assert handle.get_status() == rs.RSE_WorldStatus.RSE_WORLD_END_TERMINATED
    assert handle.wait_for_running() is False
    assert handle.wait_for_end() is True
    assert handle.wait_for_status_change(handle.get_status()) == handle.get_status()
    assert len(handle.get_messages_matching()) == handle.get_newest_message_index() + 1
    assert handle.wait_for_message().index == rs.RS_NULL_BIG_INDEX


def test_commands_in_flight_when_the_world_ends_succeed_or_close():
    engine, handle = _make_handle("in_flight_at_the_end")
    is_stopped = threading.Event()
    tasks = []
    submitter = threading.Thread(
        target=_keep_materials_in_flight, args=(handle, is_stopped, tasks, 256)
    )
    submitter.start()
    try:
        assert _wait_until(lambda: len(tasks) >= 256) is True
    finally:
        is_stopped.set()
        submitter.join()

    # The world ends with the last commands still on their way.
    handle.terminate()
    assert handle.wait_for_end() is True
    engine.stop()

    # A command the world ran is answered. One it did not reach is never refused in its name.
    for task in tasks:
        task.wait()
        if task.state() == rs.RSE_WORLD_TASK_SUCCESS:
            continue
        with pytest.raises(rs.RS_ClosedException):
            task.get()


def test_every_call_that_reaches_the_world_raises_once_it_ended():
    engine, handle = _make_handle("closed")
    handle.terminate().get()
    assert handle.wait_for_end() is True

    cube = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ENTITY, "cube")
    material = rs.RSC_EssenceVariant(rsc.essence.Material("m2"))
    calls = (
        ("pause",),
        ("resume",),
        ("begin_modification_transaction",),
        ("end_modification_transaction",),
        ("get_world",),
        ("get_world_characterization_names",),
        ("get_modifiable_characterization_names",),
        ("get_owned_characterization_names",),
        ("find_direct_dependencies", cube),
        ("find_direct_dependents", cube),
        ("remove_with_dependents", cube),
        ("add_essence", material),
        ("update_essence", "m", material),
        ("remove_essence", "m"),
        ("add_entity", _make_voxel("late", 0.05)),
        ("remove_entity", "cube"),
        ("freeze_entity", "cube"),
        ("unfreeze_entity", "cube"),
        ("is_entity_frozen", "cube"),
        ("find_entity", "cube"),
        ("find_entity_gid", "cube"),
        ("find_entity_name", 0),
    )
    for name, *arguments in calls:
        with pytest.raises(rs.RS_ClosedException):
            getattr(handle, name)(*arguments)

    # A world that ended needs no terminate.
    assert handle.terminate().get() is None
    engine.stop()
