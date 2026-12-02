# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Tests for RiseOrigin and RS_WorldHandle.

The tests walk the lifecycle of using the engine, in order:

1. Constructing a RiseOrigin engine.
2. Validating a world, and surfacing validation failures as typed exceptions,
   before anything runs.
3. Running a world: letting it finish on its own and stopping one early.
4. Driving a running world through its handle, where invalid input is rejected.
5. Guarding a world that has ended, where every call that reaches the world raises,
   terminate does nothing, and what the handle holds still reads.
6. Running one world per process, where a second world is refused rather than served.

The headless engine steps with no real-time pacing, so a world cannot be parked
in the running state from the test thread. Tests that need a finished world give
it a small max_time and wait for it to end; tests that need a live world hand it
the default max_time and stop it with terminate. Every test builds its own world
inline; there are no shared fixtures or helpers by design.
"""

import json
import os

import pytest

import rise_origin as rs
from rise_origin import rsc


# ---------------------------------------------------------------------------
# 1. Constructing the engine
# ---------------------------------------------------------------------------


def test_constructs_engine_with_default_device():
    assert rs.RiseOrigin() is not None


def test_constructs_engine_from_device_string():
    assert rs.RiseOrigin("cpu") is not None


# ---------------------------------------------------------------------------
# 2. Validating a world before it runs
# ---------------------------------------------------------------------------


def test_validator_accepts_a_valid_world():
    world = rsc.World(
        "valid",
        essences=[
            rsc.essence.Material("m"),
            rsc.essence.MaterialPhysicalPropertyRigid(
                "mp", material_reference="m", density=1000.0
            ),
        ],
    )
    rs.RS_RSCValidator().validate(world)  # must not raise


def test_validator_rejects_an_invalid_world():
    world = rsc.World(
        "invalid",
        essences=[
            rsc.essence.Material("m"),
            rsc.essence.MaterialPhysicalPropertyRigid(
                "mp", material_reference="m", density=-1.0
            ),
        ],
    )
    with pytest.raises(rs.RS_InvalidCharacterizationException):
        rs.RS_RSCValidator().validate(world)


def test_invalid_characterization_is_a_data_exception():
    # The two registered exceptions form the same hierarchy as their C++ types,
    # so catching the broad RS_LogicException catches either failure.
    assert issubclass(rs.RS_InvalidCharacterizationException, rs.RS_LogicException)


def test_a_world_file_without_a_simulation_is_refused(tmp_path):
    # A world file without the simulation key holds parts for assemble_from. Loaded alone it has
    # no simulation, and neither the validator nor the engine accepts it.
    path = os.path.join(tmp_path, "parts.rsct")
    rsc.World("parts", entities=[rsc.entity.FloorFlat("ground")]).save(path)
    with open(path) as file:
        document = json.load(file)
    del document["body"]["simulation"]
    with open(path, "w") as file:
        json.dump(document, file)

    world = rsc.World.load(path)
    assert world.simulation is None
    with pytest.raises(rs.RS_InvalidCharacterizationException):
        rs.RS_RSCValidator().validate(world)
    with pytest.raises(rs.RS_InvalidCharacterizationException):
        rs.RiseOrigin("cpu").hello(world)


# ---------------------------------------------------------------------------
# 3. Running a world and stopping it
# ---------------------------------------------------------------------------


def test_world_runs_to_completion_on_its_own():
    world = rsc.World(
        "completion",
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
            runtime=rsc.simulation.Runtime(max_time=0.05, log_level="warn")
        ),
    )
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(world)
    handle.wait_for_end()
    assert handle.is_end() is True
    assert handle.is_running() is False
    assert handle.get_status() == rs.RSE_WorldStatus.RSE_WORLD_END_SUCCESS


def test_terminate_ends_a_running_world():
    world = rsc.World(
        "terminate",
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
            runtime=rsc.simulation.Runtime(log_level="warn")
        ),
    )
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(world)
    assert handle.wait_for_running() is True
    handle.terminate()
    handle.wait_for_end()
    assert handle.is_end() is True
    assert handle.is_running() is False


# ---------------------------------------------------------------------------
# 4. Driving a running world through the handle
# ---------------------------------------------------------------------------


def test_adding_an_invalid_characterization_fails_its_task():
    world = rsc.World(
        "invalid_add",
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
            runtime=rsc.simulation.Runtime(log_level="warn")
        ),
    )
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(world)
    assert handle.wait_for_running() is True
    try:
        # The handle validates a characterization before forwarding it, so an
        # invalid one (a sphere record with no target and a non-positive radius)
        # comes back as a failed task carrying why.
        task = handle.add_record(
            rs.RSC_RecordVariant(rsc.record.IntersectRegionSphere("bad", radius=-1.0))
        )
        task.wait()
        assert task.state() == rs.RSE_WORLD_TASK_FAIL
        refusal = task.get_data().value
        assert "Invalid" in refusal.error
        assert refusal.reason == rs.RSE_WORLD_TASK_FAIL_INVALID_CHARACTERIZATION
        with pytest.raises(rs.RS_InvalidCharacterizationException):
            task.get()
    finally:
        handle.terminate()
        handle.wait_for_end()


# ---------------------------------------------------------------------------
# 5. Guarding a world that has ended
# ---------------------------------------------------------------------------


def test_mutators_raise_after_the_world_ends():
    world = rsc.World(
        "mutators",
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
            runtime=rsc.simulation.Runtime(max_time=0.05, log_level="warn")
        ),
    )
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(world)
    assert handle.wait_for_end() is True
    assert handle.is_end() is True
    assert handle.is_valid() is False

    essence = rs.RSC_EssenceVariant(rsc.essence.Material("m2"))
    signal = rs.RSC_SignalVariant(rsc.signal.Force("f", structure_name="cube"))
    recorder = rs.RSC_RecorderVariant(
        rsc.recorder.RecorderHDF5("rec", path="/tmp/guard.h5")
    )
    controller = rs.RSC_ControllerVariant(rsc.controller.ControllerLocal("c"))
    calls = (
        ("set_simulation", rsc.simulation.Simulation()),
        ("add_resource", rs.RSC_ResourceVariant(rsc.resource.TextureConstant("t"))),
        ("remove_resource", "t"),
        ("add_essence", essence),
        ("update_essence", "m2", essence),
        ("remove_essence", "m2"),
        ("add_entity", rs.RSC_EntityVariant(rsc.entity.FloorFlat("floor"))),
        ("remove_entity", "cube"),
        ("freeze_entity", "cube"),
        ("unfreeze_entity", "cube"),
        (
            "add_record",
            rs.RSC_RecordVariant(rsc.record.IntersectRegionSphere("z", radius=1.0)),
        ),
        ("remove_record", "z"),
        ("add_signal", signal),
        ("remove_signal", "f"),
        ("add_recorder", recorder),
        ("remove_recorder", "rec"),
        ("add_controller", controller),
        ("remove_controller", "c"),
    )

    # No task is made for a world that ended, so nothing is queued against it.
    for name, *arguments in calls:
        with pytest.raises(rs.RS_ClosedException):
            getattr(handle, name)(*arguments)


def test_finders_raise_after_the_world_ends():
    world = rsc.World(
        "finders",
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
            runtime=rsc.simulation.Runtime(max_time=0.05, log_level="warn")
        ),
    )
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(world)
    assert handle.wait_for_end() is True
    assert handle.is_end() is True

    cube = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ENTITY, "cube")
    calls = (
        ("get_world",),
        ("get_world_characterization_names",),
        ("get_modifiable_characterization_names",),
        ("get_owned_characterization_names",),
        ("find_direct_dependencies", cube),
        ("find_direct_dependents", cube),
        ("find_entity", "cube"),
        ("find_essence", "m"),
        ("find_entity_gid", "cube"),
        ("find_entity_name", 0),
        ("is_entity_frozen", "cube"),
    )
    for name, *arguments in calls:
        with pytest.raises(rs.RS_ClosedException):
            getattr(handle, name)(*arguments)

    # What the handle holds itself still reads.
    assert handle.name() == "finders"
    assert handle.get_status() == rs.RSE_WorldStatus.RSE_WORLD_END_SUCCESS
    assert handle.get_info("nothing") == ""
    assert handle.wait_for_message().index == rs.RS_NULL_BIG_INDEX


def test_lifecycle_controls_after_the_world_ends():
    world = rsc.World(
        "controls",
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
            runtime=rsc.simulation.Runtime(max_time=0.05, log_level="warn")
        ),
    )
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(world)
    assert handle.wait_for_end() is True
    assert handle.is_end() is True

    for name in (
        "pause",
        "resume",
        "begin_modification_transaction",
        "end_modification_transaction",
    ):
        with pytest.raises(rs.RS_ClosedException):
            getattr(handle, name)()

    # A world that ended needs no terminate.
    assert handle.terminate().state() == rs.RSE_WORLD_TASK_SUCCESS
    assert handle.is_end() is True
    assert handle.wait_for_end() is True
    assert handle.wait_for_running() is False


# ---------------------------------------------------------------------------
# 6. Running one world per process
# ---------------------------------------------------------------------------


def _make_guard_world(name):
    """Build a world that keeps running, so the engine holding it stays held."""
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
            runtime=rsc.simulation.Runtime(log_level="warn")
        ),
    )


def test_a_second_engine_is_refused_a_world():
    first = rs.RiseOrigin("cpu")
    handle, _ = first.hello(_make_guard_world("held"))
    try:
        assert handle.wait_for_running() is True
        second = rs.RiseOrigin("cpu")
        with pytest.raises(rs.RS_ExecutionException):
            second.hello(_make_guard_world("refused"))
    finally:
        first.stop()


def test_one_engine_is_refused_a_second_world():
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(_make_guard_world("first"))
    try:
        assert handle.wait_for_running() is True
        with pytest.raises(rs.RS_ExecutionException):
            origin.hello(_make_guard_world("second"))
    finally:
        origin.stop()


def test_a_world_is_served_again_after_the_one_before_it_stopped():
    first = rs.RiseOrigin("cpu")
    handle, _ = first.hello(_make_guard_world("before"))
    assert handle.wait_for_running() is True
    first.stop()

    # The world before it is gone, so the process is free to run another one.
    second = rs.RiseOrigin("cpu")
    handle, _ = second.hello(_make_guard_world("after"))
    try:
        assert handle.wait_for_running() is True
    finally:
        second.stop()
