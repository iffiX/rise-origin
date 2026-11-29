# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Tests for the records a running world writes into its HDF5 recorders.

The smallest world with one of every recordable kind runs to its own end, then
the file it wrote is opened with the HDF5 reader and every dataset is checked
against what the world's physics says it must hold, in order:

1. Every recordable kind writes one group under its own name, of its own kind.
2. Every group has the same frames, with steps and times that only grow.
3. The structure's voxel, link, rigid body and joint datasets hold the cube
   at rest.
4. The perspective camera's datasets hold the cube's near face one meter away.
5. The stereo camera's datasets hold that face from each eye.
6. The ray sensor's datasets hold one ray per frame that hits the cube.
7. The region's membership datasets hold the cube inside the sphere.
8. Two recorders each get only the records that name them, and a record that
   names no recorder is written nowhere.
9. The file is closed once the world has ended.

The world: a 3x3x3 rigid cube of 1 cm voxels filling [0, 0.03] on every axis, no
gravity and nothing pushing it, so it never moves. The ray sensor and both cameras
sit one meter before its near face at x = 0 and look along +x. There is no light.

Every test builds its own world inline; there are no shared fixtures by design.
"""

import os
import tempfile

import numpy as np

import rise_origin as rs
from rise_origin import rsc
from rise_origin.runtime.hdf5_reader import (
    CameraPerspectiveReader,
    CameraStereoReader,
    HDF5Reader,
    IntersectRegionReader,
    RaySensorReader,
    StructureVoxelReader,
)

# An HDF5 file opens with this signature, so a file that keeps it was closed as one.
HDF5_SIGNATURE = b"\x89HDF\r\n\x1a\n"

VOXEL_SIZE = 0.01

# A rigid body keeps its surface voxels only, so the one inside the 3x3x3 cube is not recorded.
CUBE_VOXEL_NUM = 26

# The cube is 27 voxels of the rigid material, so its mass is the density times the volume,
# and its center of mass is the middle voxel's center.
DENSITY = 1000.0
CUBE_MASS = DENSITY * 27 * VOXEL_SIZE**3
CUBE_CENTER = (0.015, 0.015, 0.015)

# One meter from the cube along x, on the line through the cube's middle voxel; the ray
# sensor and both cameras sit here and look along +x at the cube's near face at x = 0.
VIEW_POSITION = (-1.0, 0.015, 0.015)
VIEW_DISTANCE = 1.0
NEAR_FACE_NORMAL = (-1.0, 0.0, 0.0)
NEAR_FACE_HIT = (0.0, 0.015, 0.015)

# The voxel the view line hits, the middle of the near face.
HIT_VOXEL_INDEX = (0, 1, 1)

CAMERA_FIELD_OF_VIEW = 60.0
CAMERA_FOCUS_DISTANCE = 1.0

# Narrower than the cube, so both eyes' center rays hit its near face; the left eye is +y.
STEREO_INTERPUPILLARY_DISTANCE = 0.02
LEFT_EYE_OFFSET = (0.0, STEREO_INTERPUPILLARY_DISTANCE / 2, 0.0)

# The sphere sits at the origin, so the closest voxel center is the corner voxel's.
REGION_RADIUS = 1.0
CLOSEST_VOXEL_CENTER = (0.005, 0.005, 0.005)

# No light in the world, so every color pixel is black.
BLACK = (0, 0, 0)

UNIT_QUATERNION = (0.0, 0.0, 0.0, 1.0)

RECORD_FREQUENCY = 100.0


def _make_world(
    name, recorders, cube="rec", camera="rec", stereo="rec", ray="rec", region="rec"
):
    """Build a 3x3x3 cube with a camera, a stereo camera, a ray sensor and a region on it.

    Args:
        name: World name.
        recorders: The HDF5 recorders of the world.
        cube: Recorder name the cube's record goes to.
        camera: Recorder name the perspective camera's record goes to.
        stereo: Recorder name the stereo camera's record goes to.
        ray: Recorder name the ray sensor's record goes to.
        region: Recorder name the region record goes to.
    """
    return rsc.World(
        name,
        essences=[
            rsc.essence.Material("m"),
            rsc.essence.MaterialPhysicalPropertyRigid(
                "mp", material_reference="m", density=DENSITY
            ),
        ],
        entities=[
            rsc.entity.StructureVoxel(
                "cube",
                material_references=["m"],
                bodies=[
                    rsc.entity.StructureVoxelBody.box(3, 3, 3, voxel_size=VOXEL_SIZE)
                ],
                record=rsc.entity.StructureVoxelRecord(
                    voxel_record_range=rs.RSE_STRUCTURE_VOXEL_RECORD_VOXEL_RANGE_ALL,
                    link_record_range=rs.RSE_STRUCTURE_VOXEL_RECORD_LINK_RANGE_ALL,
                    rigid_body_record_range=rs.RSE_STRUCTURE_VOXEL_RECORD_RIGID_BODY_RANGE_ALL,
                    joint_record_range=rs.RSE_STRUCTURE_VOXEL_RECORD_JOINT_RANGE_ALL,
                    target_recorder_reference=cube,
                ),
            ),
            rsc.entity.CameraPerspectiveRigidBodyLinked(
                "cam",
                structure_name="cube",
                relative_anchor=rs.RVec3rf(*VIEW_POSITION),
                image_width=1,
                image_height=1,
                samples_per_pixel=1,
                field_of_view=CAMERA_FIELD_OF_VIEW,
                focus_distance=CAMERA_FOCUS_DISTANCE,
                record=rsc.entity.CameraPerspectiveRecord(
                    has_rgb=True,
                    has_depth=True,
                    has_normal=True,
                    has_motion=True,
                    has_entity_info=True,
                    target_recorder_reference=camera,
                ),
            ),
            rsc.entity.CameraStereoRigidBodyLinked(
                "stereo",
                structure_name="cube",
                relative_anchor=rs.RVec3rf(*VIEW_POSITION),
                image_width=1,
                image_height=1,
                samples_per_pixel=1,
                interpupillary_distance=STEREO_INTERPUPILLARY_DISTANCE,
                record=rsc.entity.CameraStereoRecord(
                    has_rgb=True,
                    has_depth=True,
                    has_normal=True,
                    has_motion=True,
                    has_entity_info=True,
                    target_recorder_reference=stereo,
                ),
            ),
            rsc.entity.RaySensorFree(
                "ray",
                ray_directions=[rs.RVec3rf(1.0, 0.0, 0.0)],
                origin_position=rs.RVec3rf(*VIEW_POSITION),
                record=rsc.entity.RaySensorRecord(
                    has_hit=True,
                    has_entity_info=True,
                    has_entity_detail=True,
                    has_material=True,
                    has_normal=True,
                    has_velocity=True,
                    target_recorder_reference=ray,
                ),
            ),
        ],
        records=[
            rsc.record.IntersectRegionSphere(
                "region", radius=REGION_RADIUS, target_recorder_reference=region
            )
        ],
        recorders=recorders,
        simulation=rsc.simulation.Simulation(
            environment=rsc.simulation.Environment(gravity_acceleration=0.0),
            record=rsc.simulation.Record(frequency=RECORD_FREQUENCY),
            runtime=rsc.simulation.Runtime(
                log_level="warn", max_time=0.05, record_buffer_size=1
            ),
        ),
    )


def _run_to_the_end(world):
    """Run the world until its own max time and answer the cube's and the material's gid."""
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(world)
    assert handle.wait_for_running() is True
    cube_gid = handle.find_entity_gid("cube")
    material_gid = handle.find_essence_gid("m")
    handle.wait_for_end()
    assert handle.get_status() == rs.RSE_WORLD_END_SUCCESS
    return cube_gid, material_gid


def _run_recorded_world(name, directory):
    """Run the one recorder world and answer its file path and the two gids."""
    path = os.path.join(directory, f"{name}.h5")
    cube_gid, material_gid = _run_to_the_end(
        _make_world(name, recorders=[rsc.recorder.RecorderHDF5("rec", path=path)])
    )
    return path, cube_gid, material_gid


def test_every_recordable_kind_writes_its_own_group():
    """One group per name, each read back as the reader of its kind."""
    with tempfile.TemporaryDirectory() as directory:
        path, _, _ = _run_recorded_world("kinds", directory)
        with HDF5Reader(path) as reader:
            assert sorted(reader.get_names()) == [
                "cam",
                "cube",
                "ray",
                "region",
                "stereo",
            ]
            assert isinstance(reader["cube"], StructureVoxelReader)
            assert isinstance(reader["cam"], CameraPerspectiveReader)
            assert isinstance(reader["stereo"], CameraStereoReader)
            assert isinstance(reader["ray"], RaySensorReader)
            assert isinstance(reader["region"], IntersectRegionReader)


def test_every_group_shares_the_frames_and_time_only_grows():
    """Every name has the same steps, time is step times one time step, and frames are
    exactly one record period apart."""
    with tempfile.TemporaryDirectory() as directory:
        path, _, _ = _run_recorded_world("frames", directory)
        with HDF5Reader(path) as reader:
            steps = {}
            for name in reader.get_names():
                one = reader[name]
                step = one.time.step
                time_point = one.time.time_point
                assert len(one) >= 2
                assert len(step) == len(one)
                assert len(time_point) == len(one)
                assert np.all(np.diff(step) > 0)
                assert np.allclose(np.diff(time_point), 1.0 / RECORD_FREQUENCY)
                time_step = time_point[0] / step[0]
                assert np.allclose(time_point, step * time_step)
                steps[name] = step
            for step in steps.values():
                assert np.array_equal(step, steps["cube"])


def test_structure_datasets_hold_the_cube_at_rest():
    """The cube's 26 surface voxels sit at their grid centers with no motion, no strain
    and no links, its one rigid body has the cube's mass and center, and it has no joints.
    """
    with tempfile.TemporaryDirectory() as directory:
        path, _, material_gid = _run_recorded_world("structure", directory)
        with HDF5Reader(path) as reader:
            cube = reader["cube"]
            frame_num = len(cube)
            assert sorted(cube.get_group_names()) == [
                "joints",
                "links",
                "rigid_bodies",
                "voxels",
            ]

            voxels = cube.voxels
            assert np.all(voxels.voxel_num == CUBE_VOXEL_NUM)
            assert np.array_equal(
                voxels.voxel_offset, np.arange(frame_num) * CUBE_VOXEL_NUM
            )
            row_num = frame_num * CUBE_VOXEL_NUM
            assert voxels.connectivity.shape == (row_num,)
            assert voxels.connectivity.dtype == np.uint8
            assert np.all(voxels.body_sid == 0)
            assert np.all(voxels.segment_bid == 0)
            assert np.all(voxels.is_rigid)
            assert np.all(voxels.is_surface)
            assert np.all(voxels.material == material_gid)
            assert voxels.material.dtype == np.uint64
            assert np.all(voxels.expansion == 0.0)
            assert np.allclose(voxels.orientation, UNIT_QUATERNION)
            assert np.allclose(
                voxels.position, (voxels.index_xyz + 0.5) * VOXEL_SIZE, atol=1e-6
            )
            assert np.allclose(voxels.ppp_offset, VOXEL_SIZE / 2)
            assert np.allclose(voxels.nnn_offset, -VOXEL_SIZE / 2)
            assert np.all(voxels.linear_velocity == 0.0)
            assert np.all(voxels.angular_velocity == 0.0)
            assert np.all(voxels.poissons_strain == 0.0)

            first = cube.voxels[0]
            assert first.voxel_num == CUBE_VOXEL_NUM
            assert first.voxel_offset == 0
            assert first.position.shape == (CUBE_VOXEL_NUM, 3)
            # Every recorded voxel is on the surface; the one at (1, 1, 1) is not recorded.
            assert sorted(map(tuple, first.index_xyz.tolist())) == [
                (x, y, z)
                for x in range(3)
                for y in range(3)
                for z in range(3)
                if (x, y, z) != (1, 1, 1)
            ]
            assert len(set(map(int, first.voxel_sid))) == CUBE_VOXEL_NUM

            # A rigid body has no links between its voxels.
            links = cube.links
            assert np.all(links.link_num == 0)
            assert np.all(links.link_offset == 0)
            for key in (
                "voxel_neg_sid",
                "voxel_pos_sid",
                "is_failed",
                "strain",
                "stress",
            ):
                assert getattr(links, key).shape == (0,)

            rigid_bodies = cube.rigid_bodies
            assert np.all(rigid_bodies.rigid_body_num == 1)
            assert np.array_equal(rigid_bodies.rigid_body_offset, np.arange(frame_num))
            assert np.all(rigid_bodies.rigid_body_sid == 0)
            assert np.all(rigid_bodies.body_sid == 0)
            assert np.all(rigid_bodies.segment_bid == 0)
            assert np.allclose(rigid_bodies.mass, CUBE_MASS)
            assert np.allclose(rigid_bodies.com, CUBE_CENTER, atol=1e-6)
            assert np.allclose(rigid_bodies.orientation, UNIT_QUATERNION)
            assert np.all(rigid_bodies.linear_velocity == 0.0)
            assert np.all(rigid_bodies.angular_velocity == 0.0)

            joints = cube.joints
            assert np.all(joints.joint_num == 0)
            assert np.all(joints.joint_offset == 0)
            for key in (
                "rigid_body_a_sid",
                "rigid_body_b_sid",
                "type",
                "hinge_signal_sid",
                "hinge_min",
                "hinge_max",
                "hinge_angle",
                "hinge_torque",
                "prismatic_signal_sid",
                "prismatic_min",
                "prismatic_max",
                "prismatic_distance",
                "prismatic_force",
            ):
                assert getattr(joints, key).shape == (0,)
            for key in ("position", "axis"):
                assert getattr(joints, key).shape == (0, 3)


def _check_camera_pixels(frame_num, camera, cube_gid, position):
    """Check the six groups of a camera at the position looking at the cube's near face."""
    assert camera.rgb.pixel.shape == (frame_num, 1, 1, 3)
    assert camera.rgb.pixel.dtype == np.uint8
    assert np.all(camera.rgb.pixel == BLACK)
    assert camera.depth.pixel.shape == (frame_num, 1, 1)
    assert np.allclose(camera.depth.pixel, VIEW_DISTANCE, atol=1e-5)
    assert camera.normal.pixel.shape == (frame_num, 1, 1, 3)
    assert np.allclose(camera.normal.pixel, NEAR_FACE_NORMAL, atol=1e-5)
    assert camera.motion.pixel.shape == (frame_num, 1, 1, 2)
    assert np.all(camera.motion.pixel == 0.0)
    assert camera.entity_info.entity_type.shape == (frame_num, 1, 1)
    assert np.all(
        camera.entity_info.entity_type == rs.RSE_WORLD_ENTITY_TYPE_STRUCTURE_VOXEL
    )
    assert camera.entity_info.entity_gid.shape == (frame_num, 1, 1)
    assert camera.entity_info.entity_gid.dtype == np.uint64
    assert np.all(camera.entity_info.entity_gid == cube_gid)
    assert camera.camera_state.position.shape == (frame_num, 3)
    assert np.allclose(camera.camera_state.position, position, atol=1e-6)
    assert camera.camera_state.orientation.shape == (frame_num, 4)
    assert np.allclose(camera.camera_state.orientation, UNIT_QUATERNION)
    assert camera.camera_state.focus_distance.shape == (frame_num,)
    assert camera.camera_state.field_of_view.shape == (frame_num,)
    assert camera.rgb[0].pixel.shape == (1, 1, 3)
    assert camera.camera_state[frame_num - 1].position.shape == (3,)


def test_perspective_camera_datasets_hold_the_near_face():
    """Six groups, one pixel per frame, holding the cube's near face one meter away."""
    with tempfile.TemporaryDirectory() as directory:
        path, cube_gid, _ = _run_recorded_world("camera", directory)
        with HDF5Reader(path) as reader:
            cam = reader["cam"]
            assert sorted(cam.get_group_names()) == [
                "camera_state",
                "depth",
                "entity_info",
                "motion",
                "normal",
                "rgb",
            ]
            _check_camera_pixels(len(cam), cam, cube_gid, VIEW_POSITION)
            assert np.all(cam.camera_state.focus_distance == CAMERA_FOCUS_DISTANCE)
            assert np.all(cam.camera_state.field_of_view == CAMERA_FIELD_OF_VIEW)


def test_stereo_camera_datasets_hold_the_near_face_per_eye():
    """Twelve groups, six per eye, each eye half the interpupillary distance off the view
    line along y and seeing the near face one meter away."""
    with tempfile.TemporaryDirectory() as directory:
        path, cube_gid, _ = _run_recorded_world("stereo", directory)
        with HDF5Reader(path) as reader:
            stereo = reader["stereo"]
            assert sorted(stereo.get_group_names()) == sorted(
                f"{eye}_{group}"
                for eye in ("left", "right")
                for group in (
                    "camera_state",
                    "depth",
                    "entity_info",
                    "motion",
                    "normal",
                    "rgb",
                )
            )
            left_position = np.add(VIEW_POSITION, LEFT_EYE_OFFSET)
            right_position = np.subtract(VIEW_POSITION, LEFT_EYE_OFFSET)
            _check_camera_pixels(len(stereo), stereo.left, cube_gid, left_position)
            _check_camera_pixels(len(stereo), stereo.right, cube_gid, right_position)


def _make_floor_world(name, path):
    """Build a floor with a two-ray sensor above it: one ray down onto the floor, one ray up into
    an empty sky."""
    return rsc.World(
        name,
        essences=[
            rsc.essence.Material("m"),
            rsc.essence.MaterialPhysicalPropertyRigid(
                "mp", material_reference="m", density=DENSITY
            ),
        ],
        entities=[
            rsc.entity.FloorFlat("floor", material_reference="m", height=0.0),
            rsc.entity.RaySensorFree(
                "ray",
                ray_directions=[rs.RVec3rf(0.0, 0.0, -1.0), rs.RVec3rf(0.0, 0.0, 1.0)],
                origin_position=rs.RVec3rf(0.0, 0.0, 0.5),
                record=rsc.entity.RaySensorRecord(
                    has_hit=True, has_entity_info=True, target_recorder_reference="rec"
                ),
            ),
        ],
        recorders=[rsc.recorder.RecorderHDF5("rec", path=path)],
        simulation=rsc.simulation.Simulation(
            environment=rsc.simulation.Environment(gravity_acceleration=0.0),
            record=rsc.simulation.Record(frequency=RECORD_FREQUENCY),
            runtime=rsc.simulation.Runtime(
                log_level="warn", max_time=0.05, record_buffer_size=1
            ),
        ),
    )


def test_ray_sensor_names_the_floor_it_hits_and_the_sky_it_misses():
    """The floor ray carries the floor's own gid; the sky ray carries the null gid, since the
    world has no cosmic background, and the entity type says which is which."""
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "floor.h5")
        origin = rs.RiseOrigin("cpu")
        handle, _ = origin.hello(_make_floor_world("floor", path))
        assert handle.wait_for_running() is True
        floor_gid = handle.find_entity_gid("floor")
        assert floor_gid != rs.RS_NULL_GID
        handle.wait_for_end()
        assert handle.get_status() == rs.RSE_WORLD_END_SUCCESS
        with HDF5Reader(path) as reader:
            ray = reader["ray"]
            frame_num = len(ray)
            entity_info = ray.entity_info
            gids = np.asarray(entity_info.entity_gid).reshape(frame_num, 2)
            types = np.asarray(entity_info.entity_type).reshape(frame_num, 2)
            assert np.all(gids[:, 0] == floor_gid)
            assert np.all(types[:, 0] == rs.RSE_WORLD_ENTITY_TYPE_FLOOR)
            assert np.all(gids[:, 1] == rs.RS_NULL_GID)
            assert np.all(types[:, 1] == rs.RSE_WORLD_ENTITY_TYPE_COSMIC_BACKGROUND)


def test_ray_sensor_datasets_hold_one_ray_that_hits_the_cube():
    """Seven groups, one ray per frame, hitting the middle voxel of the near face one meter
    away with the face's normal, the cube's material, and no motion."""
    with tempfile.TemporaryDirectory() as directory:
        path, cube_gid, material_gid = _run_recorded_world("ray", directory)
        with HDF5Reader(path) as reader:
            ray = reader["ray"]
            frame_num = len(ray)
            assert sorted(ray.get_group_names()) == [
                "entity_detail",
                "entity_info",
                "hit",
                "material",
                "normal",
                "sensor_state",
                "velocity",
            ]

            hit = ray.hit
            assert hit.is_hit.shape == (frame_num,)
            assert np.all(hit.is_hit == 1)
            assert hit.distance.shape == (frame_num,)
            assert np.allclose(hit.distance, VIEW_DISTANCE, atol=1e-5)
            assert hit.hit_position.shape == (frame_num, 3)
            assert np.allclose(hit.hit_position, NEAR_FACE_HIT, atol=1e-5)

            entity_info = ray.entity_info
            assert entity_info.entity_gid.shape == (frame_num,)
            assert entity_info.entity_gid.dtype == np.uint64
            assert np.all(entity_info.entity_gid == cube_gid)
            assert entity_info.entity_type.shape == (frame_num,)
            assert np.all(
                entity_info.entity_type == rs.RSE_WORLD_ENTITY_TYPE_STRUCTURE_VOXEL
            )

            entity_detail = ray.entity_detail
            assert np.all(entity_detail.body_sid == 0)
            assert np.all(entity_detail.segment_bid == 0)
            assert entity_detail.voxel_sid.shape == (frame_num,)
            # The hit voxel's sid names the middle voxel of the near face in the cube's table.
            first = reader["cube"].voxels[0]
            hit_row = first.voxel_sid.tolist().index(int(entity_detail.voxel_sid[0]))
            assert tuple(first.index_xyz[hit_row].tolist()) == HIT_VOXEL_INDEX
            assert np.all(entity_detail.voxel_sid == entity_detail.voxel_sid[0])

            material = ray.material
            assert material.material_id.shape == (frame_num,)
            assert material.material_id.dtype == np.uint64
            assert np.all(material.material_id == material_gid)
            assert material.emission.shape == (frame_num,)
            assert np.all(material.emission == 0.0)

            normal = ray.normal.normal
            assert normal.shape == (frame_num, 3)
            assert np.allclose(normal, NEAR_FACE_NORMAL, atol=1e-5)

            velocity = ray.velocity
            assert velocity.v_hit.shape == (frame_num, 3)
            assert np.all(velocity.v_hit == 0.0)
            assert velocity.v_rel.shape == (frame_num, 3)
            assert np.all(velocity.v_rel == 0.0)
            assert velocity.v_radial.shape == (frame_num,)
            assert np.all(velocity.v_radial == 0.0)

            sensor_state = ray.sensor_state
            assert sensor_state.position.shape == (frame_num, 3)
            assert np.allclose(sensor_state.position, VIEW_POSITION)
            assert sensor_state.orientation.shape == (frame_num, 4)
            assert np.allclose(sensor_state.orientation, UNIT_QUATERNION)

            assert ray.hit[0].distance.shape == (1,)
            assert ray.sensor_state[0].position.shape == (3,)


def test_region_datasets_hold_the_cube_inside_the_sphere():
    """One membership per frame, the cube's gid, and the corner voxel's center as the
    closest point to the sphere's center."""
    with tempfile.TemporaryDirectory() as directory:
        path, cube_gid, _ = _run_recorded_world("region", directory)
        with HDF5Reader(path) as reader:
            region = reader["region"]
            frame_num = len(region)
            assert region.get_group_names() == ["memberships"]

            memberships = region.memberships
            assert np.all(memberships.membership_num == 1)
            assert np.array_equal(memberships.membership_offset, np.arange(frame_num))
            assert memberships.structure_gid.shape == (frame_num,)
            assert memberships.structure_gid.dtype == np.uint64
            assert np.all(memberships.structure_gid == cube_gid)
            assert memberships.closest_relative_position.shape == (frame_num, 3)
            assert np.allclose(
                memberships.closest_relative_position, CLOSEST_VOXEL_CENTER, atol=1e-6
            )

            first = region.memberships[0]
            assert first.membership_num == 1
            assert first.structure_gid.shape == (1,)


def test_two_recorders_get_only_the_records_that_name_them():
    """Each file holds the names that chose it, and an unnamed record is written nowhere."""
    with tempfile.TemporaryDirectory() as directory:
        first = os.path.join(directory, "first.h5")
        second = os.path.join(directory, "second.h5")
        _run_to_the_end(
            _make_world(
                "two",
                recorders=[
                    rsc.recorder.RecorderHDF5("rec_a", path=first),
                    rsc.recorder.RecorderHDF5("rec_b", path=second),
                ],
                cube="rec_a",
                camera="rec_a",
                stereo="",
                ray="rec_b",
                region="rec_b",
            )
        )
        with HDF5Reader(first) as reader:
            assert sorted(reader.get_names()) == ["cam", "cube"]
        with HDF5Reader(second) as reader:
            assert sorted(reader.get_names()) == ["ray", "region"]


def test_the_file_is_closed_when_the_world_ends():
    """The file carries the HDF5 signature and opens once the world has ended."""
    with tempfile.TemporaryDirectory() as directory:
        path, _, _ = _run_recorded_world("closed", directory)
        with open(path, "rb") as file:
            assert file.read(8) == HDF5_SIGNATURE
        with HDF5Reader(path) as reader:
            assert len(reader["cube"]) >= 2
