# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Tests for how a running world answers a command it refuses.

Every mutator on the handle answers through a task, so a refusal is a failed
task carrying the reason and never an exception and never a dead world. The
tests here drive the refusals that used to escape that rule, in order:

1. A world that cannot be built at all, refused during preload.
2. A characterization that does not hold together.
3. A recorder whose file will not open.
4. A name already in use, for the two kinds the world itself holds.
5. A name that is not there.
6. The world still runs after all of it.

Every test builds its own world inline; there are no shared fixtures by design.
"""

import os
import tempfile

import pytest

import rise_origin as rs
from rise_origin import rsc


def _make_world(name, records=None, recorders=None):
    """Build a one cube world that runs until it is terminated."""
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
        records=records or [],
        recorders=recorders or [],
        simulation=rsc.simulation.Simulation(
            record=rsc.simulation.Record(frequency=100.0),
            runtime=rsc.simulation.Runtime(log_level="warn"),
        ),
    )


def _is_found(task):
    """Wait for a find and answer whether the world found what was asked for."""
    task.wait()
    return task.state() == rs.RSE_WORLD_TASK_SUCCESS


def _get_error(task):
    """Read the reason off a failed task."""
    return task.get_data().value.error


# ---------------------------------------------------------------------------
# 1. A world that cannot be built at all
# ---------------------------------------------------------------------------


def test_a_world_naming_a_missing_material_never_runs():
    world = _make_world("preload_missing_material")
    world.entities[0].material_references = ["not_a_material"]

    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(world)

    # The world is skipped rather than half built, so it never reaches running.
    assert handle.wait_for_running() is False
    handle.wait_for_end()
    assert handle.get_status() == rs.RSE_WORLD_END_FAILED_WITH_INVALID_CONFIG
    assert handle.is_end() is True

    messages = handle.get_messages_matching(20, 0, 2**62, rs.RSE_WORLD_MESSAGE_ERROR)
    assert any("not_a_material" in message.text for message in messages)

    # No task is made, since there is no world behind the handle.
    with pytest.raises(rs.RS_ClosedException):
        handle.add_entity(rs.RSC_EntityVariant(rsc.entity.FloorFlat("floor")))


def test_a_world_holding_a_structure_out_of_range_never_runs():
    world = _make_world("preload_out_of_range")
    world.entities[0].origin_position = (
        0.0,
        0.0,
        -2.0 * rs.RS_WORLD_MAX_DYNAMIC_RANGE,
    )

    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(world)

    assert handle.wait_for_running() is False
    handle.wait_for_end()
    assert handle.get_status() == rs.RSE_WORLD_END_FAILED_WITH_INVALID_CONFIG
    assert handle.is_end() is True

    messages = handle.get_messages_matching(20, 0, 2**62, rs.RSE_WORLD_MESSAGE_ERROR)
    assert any("world range" in message.text for message in messages)


# ---------------------------------------------------------------------------
# 2. A characterization that does not hold together
# ---------------------------------------------------------------------------


def test_an_entity_naming_a_missing_material_fails_its_task():
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(_make_world("missing_material"))
    assert handle.wait_for_running() is True
    try:
        task = handle.add_entity(
            rs.RSC_EntityVariant(
                rsc.entity.StructureVoxel(
                    "ghost",
                    origin_position=(0.0, 0.0, 0.5),
                    material_references=["not_a_material"],
                    bodies=[
                        rsc.entity.StructureVoxelBody.box(2, 2, 2, voxel_size=0.01)
                    ],
                )
            )
        )
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
        assert _get_error(task) != ""
        assert task.get_data().value.reason == rs.RSE_WORLD_TASK_FAIL_EXECUTION
        with pytest.raises(rs.RS_ExecutionException):
            task.get()
        assert handle.is_running() is True
    finally:
        handle.terminate()
        handle.wait_for_end()


def test_an_entity_out_of_the_dynamic_range_fails_its_task_and_frees_its_name():
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(_make_world("out_of_dynamic_range"))
    assert handle.wait_for_running() is True
    try:
        # A rigid structure moves, so it is refused outside the dynamic range. The
        # world learns that only after the bodies are built.
        task = handle.add_entity(
            rs.RSC_EntityVariant(
                rsc.entity.StructureVoxel(
                    "far",
                    origin_position=(0.0, 0.0, -2.0 * rs.RS_WORLD_MAX_DYNAMIC_RANGE),
                    material_references=["m"],
                    bodies=[
                        rsc.entity.StructureVoxelBody.box(2, 2, 2, voxel_size=0.01)
                    ],
                )
            )
        )
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
        assert "dynamic world range" in _get_error(task)
        assert handle.is_running() is True

        # The refused add left nothing behind, so the name is free.
        task = handle.add_entity(
            rs.RSC_EntityVariant(
                rsc.entity.StructureVoxel(
                    "far",
                    origin_position=(0.0, 0.0, 0.5),
                    material_references=["m"],
                    bodies=[
                        rsc.entity.StructureVoxelBody.box(2, 2, 2, voxel_size=0.01)
                    ],
                )
            )
        )
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        assert _is_found(handle.find_entity_gid("far"))
    finally:
        handle.terminate()
        handle.wait_for_end()


# ---------------------------------------------------------------------------
# 3. A recorder whose file will not open
# ---------------------------------------------------------------------------


def test_a_recorder_pointed_at_a_directory_fails_its_task():
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(_make_world("unopenable_recorder"))
    assert handle.wait_for_running() is True
    try:
        # A directory is not a file the recorder can write, so the open fails and
        # the path answers as a fact about the characterization.
        task = handle.add_recorder(
            rs.RSC_RecorderVariant(
                rsc.recorder.RecorderHDF5("rec", path=tempfile.gettempdir())
            )
        )
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
        assert _get_error(task) != ""
        assert "rec" not in handle.get_world_characterization_names().get().recorders
        assert handle.is_running() is True
    finally:
        handle.terminate()
        handle.wait_for_end()


# ---------------------------------------------------------------------------
# 4. A name already in use
# ---------------------------------------------------------------------------


def test_a_duplicate_recorder_name_fails_its_task_and_keeps_the_file():
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "keep.h5")
        world = _make_world(
            "duplicate_recorder",
            records=[
                rsc.record.IntersectRegionSphere(
                    "region", radius=1.0, target_recorder_reference="rec"
                )
            ],
            recorders=[rsc.recorder.RecorderHDF5("rec", path=path)],
        )
        origin = rs.RiseOrigin("cpu")
        handle, _ = origin.hello(world)
        assert handle.wait_for_running() is True
        try:
            # The running recorder has written frames, so a second add under the
            # same name must not reopen the path and wipe them.
            written_size = _wait_for_a_written_file(path)
            task = handle.add_recorder(
                rs.RSC_RecorderVariant(rsc.recorder.RecorderHDF5("rec", path=path))
            )
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_FAIL
            assert "already in use" in _get_error(task)
            assert os.path.getsize(path) >= written_size
        finally:
            handle.terminate()
            handle.wait_for_end()
        assert os.path.getsize(path) >= written_size


def test_a_duplicate_controller_name_fails_its_task():
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(_make_world("duplicate_controller"))
    assert handle.wait_for_running() is True
    try:
        controller = rs.RSC_ControllerVariant(rsc.controller.ControllerLocal("c"))
        first = handle.add_controller(controller)
        first.wait()
        assert first.state() == rs.RSE_WORLD_TASK_SUCCESS

        task = handle.add_controller(controller)
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
        assert "already in use" in _get_error(task)
        assert (
            handle.get_world_characterization_names().get().controllers.count("c") == 1
        )
    finally:
        handle.terminate()
        handle.wait_for_end()


# ---------------------------------------------------------------------------
# 5. A name that is not there
# ---------------------------------------------------------------------------


def test_removing_what_was_never_added_fails_its_task():
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(_make_world("remove_missing"))
    assert handle.wait_for_running() is True
    try:
        # remove_resource is left out: a texture that is not there is removed as a
        # no-op, so it answers success where the other six answer not found.
        tasks = {
            "remove_recorder": handle.remove_recorder("ghost"),
            "remove_controller": handle.remove_controller("ghost"),
            "remove_entity": handle.remove_entity("ghost"),
            "remove_record": handle.remove_record("ghost"),
            "remove_signal": handle.remove_signal("ghost"),
            "remove_essence": handle.remove_essence("ghost"),
        }
        for name, task in tasks.items():
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_FAIL, name
        assert handle.is_running() is True
    finally:
        handle.terminate()
        handle.wait_for_end()


# ---------------------------------------------------------------------------
# 6. The world still runs after all of it
# ---------------------------------------------------------------------------


def test_a_valid_add_still_works_after_a_run_of_refusals():
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(_make_world("refusals_then_success"))
    assert handle.wait_for_running() is True
    try:
        for index in range(20):
            handle.remove_entity(f"ghost{index}").wait()
            handle.add_recorder(
                rs.RSC_RecorderVariant(
                    rsc.recorder.RecorderHDF5(f"rec{index}", path=tempfile.gettempdir())
                )
            ).wait()

        task = handle.add_controller(
            rs.RSC_ControllerVariant(rsc.controller.ControllerLocal("after"))
        )
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        assert "after" in handle.get_world_characterization_names().get().controllers
    finally:
        handle.terminate()
        handle.wait_for_end()


def _wait_for_a_written_file(path, min_size=1024, timeout_seconds=10.0):
    """Block until the recorder's file holds frames, then answer its size."""
    import time

    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        if os.path.exists(path) and os.path.getsize(path) >= min_size:
            return os.path.getsize(path)
        time.sleep(0.01)
    raise AssertionError(f"'{path}' never grew past {min_size} bytes")
