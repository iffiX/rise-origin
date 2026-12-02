# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Tests for tearing things down while the world is still running them.

A command lands on a world whose own threads are stepping, recording and
purging at the same time, so these tests do the removals at the moments that
used to race, in order:

1. Dropping a recorder while it is being written.
2. Reusing a recorder name after it was dropped.
3. Terminating with commands still queued.
4. Removing an entity a record still holds a reference on.
5. A structure falling out of the world's range, which the world purges on its
   own, along with what hangs off it.

Every test builds its own world inline; there are no shared fixtures by design.
"""

import os
import tempfile
import time

import rise_origin as rs
from rise_origin import rsc

# An HDF5 file opens with this signature, so a file that keeps it was closed as one.
HDF5_SIGNATURE = b"\x89HDF\r\n\x1a\n"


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


def _make_region_record():
    """Build the region record that feeds the recorder named rec."""
    return rs.RSC_RecordVariant(
        rsc.record.IntersectRegionSphere("region", radius=1.0, target_recorder_reference="rec")
    )


def _make_recorded_world(name, path):
    """Build the same world with a region record feeding one HDF5 recorder."""
    return _make_world(
        name,
        records=[
            rsc.record.IntersectRegionSphere(
                "region", radius=1.0, target_recorder_reference="rec"
            )
        ],
        recorders=[rsc.recorder.RecorderHDF5("rec", path=path)],
    )


# ---------------------------------------------------------------------------
# 1. Dropping a recorder while it is being written
# ---------------------------------------------------------------------------


def test_removing_a_recorder_mid_write_leaves_a_closed_file():
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "mid_write.h5")
        origin = rs.RiseOrigin("cpu")
        handle, _ = origin.hello(_make_recorded_world("mid_write", path))
        assert handle.wait_for_running() is True
        try:
            size = _wait_for_a_written_file(path)
            # The record is built on the recorder it feeds, so the recorder cannot go while the
            # record stands; the two go in one transaction, the record first.
            refused = handle.remove_recorder("rec")
            refused.wait()
            assert refused.state() == rs.RSE_WORLD_TASK_FAIL
            assert "region" in refused.get_data().value.error

            handle.begin_modification_transaction()
            record_task = handle.remove_record("region")
            task = handle.remove_recorder("rec")
            handle.end_modification_transaction()
            record_task.wait()
            task.wait()
            assert record_task.state() == rs.RSE_WORLD_TASK_SUCCESS
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
            assert (
                "rec" not in handle.get_world_characterization_names().get().recorders
            )
            assert handle.is_running() is True
        finally:
            handle.terminate()
            handle.wait_for_end()

        with open(path, "rb") as file:
            assert file.read(8) == HDF5_SIGNATURE
        assert os.path.getsize(path) >= size


# ---------------------------------------------------------------------------
# 2. Reusing a recorder name after it was dropped
# ---------------------------------------------------------------------------


def test_a_recorder_name_can_be_taken_again_after_it_is_removed():
    with tempfile.TemporaryDirectory() as directory:
        first = os.path.join(directory, "first.h5")
        second = os.path.join(directory, "second.h5")
        origin = rs.RiseOrigin("cpu")
        handle, _ = origin.hello(_make_recorded_world("reuse_name", first))
        assert handle.wait_for_running() is True
        try:
            _wait_for_a_written_file(first)
            # The record is built on the recorder, so the two go and come back in one
            # transaction: record, recorder, then the recorder under the same name, then the
            # record on it again.
            handle.begin_modification_transaction()
            tasks = [
                handle.remove_record("region"),
                handle.remove_recorder("rec"),
                handle.add_recorder(
                    rs.RSC_RecorderVariant(rsc.recorder.RecorderHDF5("rec", path=second))
                ),
                handle.add_record(_make_region_record()),
            ]
            handle.end_modification_transaction()
            for task in tasks:
                task.wait()
                assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
            assert "rec" in handle.get_world_characterization_names().get().recorders
            _wait_for_a_written_file(second)
        finally:
            handle.terminate()
            handle.wait_for_end()

        for one in (first, second):
            with open(one, "rb") as file:
                assert file.read(8) == HDF5_SIGNATURE


def test_a_recorder_survives_being_added_and_removed_in_a_row():
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "churn.h5")
        origin = rs.RiseOrigin("cpu")
        handle, _ = origin.hello(_make_recorded_world("add_remove_repeatedly", path))
        assert handle.wait_for_running() is True
        try:
            _wait_for_a_written_file(path)
            for index in range(10):
                handle.begin_modification_transaction()
                tasks = [
                    handle.remove_record("region"),
                    handle.remove_recorder("rec"),
                    handle.add_recorder(
                        rs.RSC_RecorderVariant(
                            rsc.recorder.RecorderHDF5(
                                "rec", path=os.path.join(directory, f"round{index}.h5")
                            )
                        )
                    ),
                    handle.add_record(_make_region_record()),
                ]
                handle.end_modification_transaction()
                for task in tasks:
                    task.wait()
                    assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
            assert handle.is_running() is True
        finally:
            handle.terminate()
            handle.wait_for_end()


# ---------------------------------------------------------------------------
# 3. Terminating with commands still queued
# ---------------------------------------------------------------------------


def test_every_queued_command_settles_when_the_world_is_terminated():
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(_make_world("terminate_with_queue"))
    assert handle.wait_for_running() is True

    tasks = []
    for index in range(20):
        tasks.append(
            handle.add_entity(
                rs.RSC_EntityVariant(
                    rsc.entity.StructureVoxel(
                        f"cube{index}",
                        origin_position=(0.0, 0.0, 0.3 + 0.05 * index),
                        material_references=["m"],
                        bodies=[
                            rsc.entity.StructureVoxelBody.box(2, 2, 2, voxel_size=0.01)
                        ],
                    )
                )
            )
        )
    handle.terminate()
    handle.wait_for_end()

    # Closing the queue answers whatever was left in it, so nothing waits for ever.
    for task in tasks:
        task.wait()
        assert task.is_finished() is True


# ---------------------------------------------------------------------------
# 4. Removing an entity a record hangs off
# ---------------------------------------------------------------------------


def test_an_entity_a_record_hangs_off_is_removed_only_after_the_record():
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(_make_world("held_entity"))
    assert handle.wait_for_running() is True
    try:
        controller = rs.RSC_ControllerVariant(rsc.controller.ControllerLocal("c"))
        added = handle.add_controller(controller)
        added.wait()
        assert added.state() == rs.RSE_WORLD_TASK_SUCCESS

        record = rs.RSC_RecordVariant(
            rsc.record.IntersectRegionSphereRigidBodyLinked(
                "linked_region",
                radius=1.0,
                structure_name="cube",
                target_controller_reference="c",
            )
        )
        task = handle.add_record(record)
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS

        # The record is built on the cube, so the cube cannot go first, and the refusal names
        # the record.
        task = handle.remove_entity("cube")
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
        assert "linked_region" in task.get_data().value.error
        assert "cube" in handle.get_world_characterization_names().get().entities
        assert handle.is_running() is True

        # Dropping the record releases the reference, and the cube goes.
        task = handle.remove_record("linked_region")
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS

        task = handle.remove_entity("cube")
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        assert "cube" not in handle.get_world_characterization_names().get().entities
        assert handle.is_running() is True
    finally:
        handle.terminate()
        handle.wait_for_end()


# ---------------------------------------------------------------------------
# 5. A structure that leaves the world's range
# ---------------------------------------------------------------------------


def test_a_structure_falling_out_of_range_is_purged_with_what_hangs_off_it():
    # The cube starts one meter inside the dynamic range and falls out of it.
    start_height = -(rs.RS_WORLD_MAX_DYNAMIC_RANGE - 1.0)
    world = rsc.World(
        "out_of_range",
        essences=[
            rsc.essence.Material("m"),
            rsc.essence.MaterialPhysicalPropertyRigid(
                "mp", material_reference="m", density=1000.0
            ),
        ],
        entities=[
            rsc.entity.StructureVoxel(
                "cube",
                origin_position=(0.0, 0.0, start_height),
                material_references=["m"],
                bodies=[rsc.entity.StructureVoxelBody.box(2, 2, 2, voxel_size=0.01)],
            ),
            rsc.entity.CameraPerspectiveRigidBodyLinked(
                "cam",
                structure_name="cube",
                image_width=8,
                image_height=8,
                samples_per_pixel=1,
                record=rsc.entity.CameraPerspectiveRecord(
                    target_controller_reference="c"
                ),
            ),
        ],
        signals=[
            rsc.signal.Force(
                "f",
                structure_name="cube",
                body_sid=0,
                segment_bid=0,
                source_controller_reference="c",
            )
        ],
        controllers=[rsc.controller.ControllerLocal("c")],
        simulation=rsc.simulation.Simulation(
            runtime=rsc.simulation.Runtime(log_level="warn")
        ),
    )
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(world)
    assert handle.wait_for_running() is True
    try:
        names = _wait_for_a_purged_entity(handle, "cube")
        assert "cube" not in names.entities
        # The camera rides the cube and the signal drives it, so both go with it.
        assert "cam" not in names.entities
        assert "f" not in names.signals
        assert handle.is_running() is True
    finally:
        handle.terminate()
        handle.wait_for_end()


def _wait_for_a_purged_entity(handle, name, timeout_seconds=20.0):
    """Block until the world stops listing the entity, then answer every name."""
    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        names = handle.get_world_characterization_names().get()
        if name not in names.entities:
            return names
        time.sleep(0.02)
    return handle.get_world_characterization_names().get()


def _wait_for_a_written_file(path, min_size=1024, timeout_seconds=10.0):
    """Block until the recorder's file holds frames, then answer its size."""
    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        if os.path.exists(path) and os.path.getsize(path) >= min_size:
            return os.path.getsize(path)
        time.sleep(0.01)
    raise AssertionError(f"'{path}' never grew past {min_size} bytes")
