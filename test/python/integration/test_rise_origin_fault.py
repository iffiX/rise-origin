# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Tests for the world fault chain: the sentinel, the supervisor and the purge.

The tests walk what happens when a structure goes bad while a world runs, in order:

1. A structure that leaves the dynamic world range is purged together with the
   camera mounted on it, and the world keeps running.
2. The purge is posted to the message log as a warning naming the structure and
   the reason.
3. What the purged structure was built on, its material and its recorder, stays,
   and the database no longer lists the structure under them.
4. The world after a purge takes new modifications and ends on request.
5. More structures at fault in one probe than the sentinel's ceiling end the
   world with a failed status instead of a purge.
6. A purge lands while transactions keep arriving, and the world takes more
   after it.

The world: a two-voxel cube resting in the middle, and a two-voxel structure
hanging one meter inside the lower edge of the dynamic range with a camera
mounted on it, whose record goes to an HDF5 recorder. Gravity pulls the hanging
structure out of range after a little under half a second of simulated time,
which the wall clock paces, so the probe finds it well after the test has
started waiting for the message. Every test builds its own world inline; there
are no shared fixtures by design.
"""

import os
import tempfile
import threading
import time

import rise_origin as rs
from rise_origin import rsc

# One meter above the lower edge of the dynamic world range.
HANGING_HEIGHT = -(rs.RS_WORLD_MAX_DYNAMIC_RANGE - 1.0)

# Structures one fault report may purge before the world ends instead, RS_WORLD_SENTINEL_PURGE_CEILING in rs_conf.h.
PURGE_CEILING = 100


def _make_structure(name, x, z):
    """Build a 2x2x2 rigid structure of 1 cm voxels at a place."""
    return rsc.entity.StructureVoxel(
        name,
        origin_position=(x, 0.0, z),
        material_references=["m"],
        bodies=[rsc.entity.StructureVoxelBody.box(2, 2, 2, voxel_size=0.01)],
    )


def _make_world(name, recorder_path, hanging_num=1):
    """Build the cube, the hanging structures, the camera on the first, and the recorder.

    Args:
        name: World name.
        recorder_path: Path of the HDF5 file the recorder writes.
        hanging_num: How many structures hang at the edge, spread along x.
    """
    hanging = [
        _make_structure(f"hanging{i}", 0.05 * i, HANGING_HEIGHT)
        for i in range(hanging_num)
    ]
    return rsc.World(
        name,
        essences=[
            rsc.essence.Material("m"),
            rsc.essence.MaterialPhysicalPropertyRigid(
                "mp", material_reference="m", density=1000.0
            ),
        ],
        entities=[
            _make_structure("cube", 0.0, 0.2),
            *hanging,
            rsc.entity.CameraPerspectiveRigidBodyLinked(
                "cam",
                structure_name="hanging0",
                image_width=1,
                image_height=1,
                samples_per_pixel=1,
                record=rsc.entity.CameraPerspectiveRecord(
                    has_rgb=True, target_recorder_reference="rec"
                ),
            ),
        ],
        recorders=[rsc.recorder.RecorderHDF5("rec", path=recorder_path)],
        simulation=rsc.simulation.Simulation(
            time=rsc.simulation.Time(
                is_aligned_to_wallclock=True, dt_sentinel_update=0.01
            ),
            runtime=rsc.simulation.Runtime(log_level="warn", record_buffer_size=1),
        ),
    )


def _is_found(task):
    """Wait for a find and answer whether the world found what was asked for."""
    task.wait()
    return task.state() == rs.RSE_WORLD_TASK_SUCCESS


def _run_until_purged(name, directory):
    """Start the world and wait for its purge; answer the engine, the handle and the message."""
    engine = rs.RiseOrigin("cpu")
    handle, _ = engine.hello(_make_world(name, os.path.join(directory, f"{name}.h5")))
    assert handle.wait_for_running() is True
    message = handle.wait_for_message(rs.RSE_WORLD_MESSAGE_WARNING)
    while message.text and "purged" not in message.text:
        message = handle.wait_for_message(rs.RSE_WORLD_MESSAGE_WARNING)
    assert "purged" in message.text
    return engine, handle, message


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


def test_a_structure_leaving_the_world_range_is_purged_with_its_camera():
    """The structure and the camera on it are gone, the cube and the run are not."""
    with tempfile.TemporaryDirectory() as directory:
        engine, handle, _ = _run_until_purged("purge", directory)
        try:
            assert not _is_found(handle.find_entity_gid("hanging0"))
            assert not _is_found(handle.find_entity_gid("cam"))
            assert _is_found(handle.find_entity_gid("cube"))
            assert handle.is_running() is True
        finally:
            engine.stop()


def test_the_purge_is_posted_as_a_warning_naming_the_structure():
    """The one message says which structure went and why."""
    with tempfile.TemporaryDirectory() as directory:
        engine, handle, message = _run_until_purged("purge_message", directory)
        try:
            assert message.level == rs.RSE_WORLD_MESSAGE_WARNING
            assert message.text.startswith("structure hanging0 purged: ")
            assert "world range" in message.text
        finally:
            engine.stop()


def test_what_the_purged_structure_was_built_on_stays():
    """The material and the recorder stay, and neither lists the structure any more."""
    with tempfile.TemporaryDirectory() as directory:
        engine, handle, _ = _run_until_purged("purge_keeps", directory)
        try:
            material = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ESSENCE, "m")
            recorder = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_RECORDER, "rec")
            cube = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ENTITY, "cube")
            hanging = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ENTITY, "hanging0")
            assert _is_found(handle.find_essence_gid("m"))
            assert _is_found(handle.find_recorder_gid("rec"))
            dependents = handle.find_direct_dependents(material).get()
            assert cube in dependents
            assert hanging not in dependents
            assert handle.find_direct_dependents(recorder).get() == []
        finally:
            engine.stop()


def test_the_world_takes_new_modifications_after_a_purge():
    """An addition after the purge lands, and the world ends cleanly on request."""
    with tempfile.TemporaryDirectory() as directory:
        engine, handle, _ = _run_until_purged("purge_continues", directory)
        try:
            task = handle.add_entity(_make_structure("after", 0.1, 0.2))
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
            assert _is_found(handle.find_entity_gid("after"))
            handle.terminate()
            handle.wait_for_end()
            assert handle.get_status() == rs.RSE_WORLD_END_TERMINATED
        finally:
            engine.stop()


def test_a_signal_on_the_purged_structure_goes_with_it():
    """The force built on the structure is purged with it, by the database's dependents."""
    with tempfile.TemporaryDirectory() as directory:
        engine = rs.RiseOrigin("cpu")
        handle, _ = engine.hello(
            _make_world("purge_signal", os.path.join(directory, "purge_signal.h5"))
        )
        try:
            assert handle.wait_for_running() is True
            handle.add_controller(
                rs.RSC_ControllerVariant(rsc.controller.ControllerLocal("c"))
            ).wait()
            task = handle.add_signal(
                rs.RSC_SignalVariant(
                    rsc.signal.Force(
                        "push",
                        structure_name="hanging0",
                        source_controller_reference="c",
                        body_sid=0,
                        segment_bid=0,
                    )
                )
            )
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
            message = handle.wait_for_message(rs.RSE_WORLD_MESSAGE_WARNING)
            while message.text and "purged" not in message.text:
                message = handle.wait_for_message(rs.RSE_WORLD_MESSAGE_WARNING)
            assert not _is_found(handle.find_entity_gid("hanging0"))
            assert not _is_found(handle.find_signal_gid("push"))
            assert handle.is_running() is True
        finally:
            engine.stop()


def test_more_faults_than_the_ceiling_end_the_world():
    """One structure over the ceiling fall out together, and the world ends failed."""
    with tempfile.TemporaryDirectory() as directory:
        engine = rs.RiseOrigin("cpu")
        handle, _ = engine.hello(
            _make_world(
                "purge_ceiling",
                os.path.join(directory, "purge_ceiling.h5"),
                hanging_num=PURGE_CEILING + 1,
            )
        )
        try:
            assert handle.wait_for_running() is True
            handle.wait_for_end()
            assert handle.get_status() == rs.RSE_WORLD_END_FAILED_WITH_SIMULATION_EXCEPTION
            messages = handle.get_messages_matching(level=rs.RSE_WORLD_MESSAGE_ERROR)
            assert any("purge ceiling" in message.text for message in messages)
        finally:
            engine.stop()


def test_a_structure_is_purged_while_transactions_keep_arriving():
    """The purge lands with transactions in flight, in three worlds in a row."""
    # A fault meets a transaction in flight in about half the worlds, so one is
    # not enough to see it.
    for world_index in range(3):
        name = f"purge_under_load{world_index}"
        with tempfile.TemporaryDirectory() as directory:
            engine = rs.RiseOrigin("cpu")
            handle, _ = engine.hello(
                _make_world(name, os.path.join(directory, f"{name}.h5"))
            )
            try:
                assert handle.wait_for_running() is True
                is_stopped = threading.Event()
                tasks = []
                submitter = threading.Thread(
                    target=_keep_materials_in_flight,
                    args=(handle, is_stopped, tasks, 4),
                )
                submitter.start()
                try:
                    is_purged = _wait_until(
                        lambda: not _is_found(handle.find_entity_gid("hanging0"))
                    )
                finally:
                    is_stopped.set()
                    submitter.join()
                assert is_purged is True

                # A transaction the fault interrupted fails, and every one finishes.
                for task in tasks:
                    task.wait()
                assert handle.is_running() is True
                task = handle.add_entity(_make_structure("after", 0.1, 0.2))
                task.wait()
                assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
            finally:
                engine.stop()
