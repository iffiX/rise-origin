# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Tests for the records a running world writes into its HDF5 recorders.

The smallest world with one of every recordable kind runs to its own end, then
the file it wrote is opened with the HDF5 reader and every dataset is checked,
in order:

1. Every recordable kind writes one group under its own name, of its own kind.
2. Every group has the same frames, with steps and times that only grow.
3. The structure's voxel, link, rigid body and joint datasets hold the cube.
4. The perspective camera's datasets hold one pixel per frame.
5. The stereo camera's datasets hold one pixel per eye per frame.
6. The ray sensor's datasets hold one ray per frame that hits the cube.
7. The region's membership datasets hold the cube inside the sphere.
8. Two recorders each get only the records that name them, and a record that
   names no recorder is written nowhere.
9. The file is closed once the world has ended.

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

# One meter from the cube along x, on the line through the cube's middle voxel.
SENSOR_POSITION = (-1.0, 0.015, 0.015)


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
                "mp", material_reference="m", density=1000.0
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
                image_width=1,
                image_height=1,
                samples_per_pixel=1,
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
                image_width=1,
                image_height=1,
                samples_per_pixel=1,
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
                origin_position=rs.RVec3rf(*SENSOR_POSITION),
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
                "region", radius=1.0, target_recorder_reference=region
            )
        ],
        recorders=recorders,
        simulation=rsc.simulation.Simulation(
            environment=rsc.simulation.Environment(gravity_acceleration=0.0),
            record=rsc.simulation.Record(frequency=100.0),
            runtime=rsc.simulation.Runtime(
                log_level="warn", max_time=0.05, record_buffer_size=1
            ),
        ),
    )


def _run_to_the_end(world):
    """Run the world until its own max time and answer the cube's gid."""
    origin = rs.RiseOrigin("cpu")
    handle, _ = origin.hello(world)
    assert handle.wait_for_running() is True
    cube_gid = handle.find_entity_gid("cube")
    handle.wait_for_end()
    assert handle.get_status() == rs.RSE_WORLD_END_SUCCESS
    return cube_gid


def _run_recorded_world(name, directory):
    """Run the one recorder world and answer its file path and the cube's gid."""
    path = os.path.join(directory, f"{name}.h5")
    cube_gid = _run_to_the_end(
        _make_world(name, recorders=[rsc.recorder.RecorderHDF5("rec", path=path)])
    )
    return path, cube_gid


def test_every_recordable_kind_writes_its_own_group():
    """One group per name, each read back as the reader of its kind."""
    with tempfile.TemporaryDirectory() as directory:
        path, _ = _run_recorded_world("kinds", directory)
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
    """Every name has the same steps, and steps and times are strictly increasing."""
    with tempfile.TemporaryDirectory() as directory:
        path, _ = _run_recorded_world("frames", directory)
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
                assert np.all(np.diff(time_point) > 0)
                steps[name] = step
            for step in steps.values():
                assert np.array_equal(step, steps["cube"])


def test_structure_datasets_hold_the_cube():
    """The cube's 26 surface voxels, its links, its one rigid body and no joints, every frame."""
    with tempfile.TemporaryDirectory() as directory:
        path, _ = _run_recorded_world("structure", directory)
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
            for key in (
                "body_sid",
                "voxel_sid",
                "segment_bid",
                "material",
                "expansion",
            ):
                assert getattr(voxels, key).shape == (row_num,)
            assert voxels.connectivity.shape == (row_num,)
            assert voxels.connectivity.dtype == np.uint8
            assert voxels.is_surface.shape == (row_num,)
            assert voxels.is_rigid.shape == (row_num,)
            assert voxels.index_xyz.shape == (row_num, 3)
            assert voxels.orientation.shape == (row_num, 4)
            for key in (
                "position",
                "ppp_offset",
                "nnn_offset",
                "linear_velocity",
                "angular_velocity",
                "poissons_strain",
            ):
                assert getattr(voxels, key).shape == (row_num, 3)
            assert np.all(voxels.body_sid == 0)
            assert np.all(voxels.segment_bid == 0)
            assert np.all(voxels.is_rigid)
            assert np.all(voxels.material == voxels.material[0])

            first = cube.voxels[0]
            assert first.voxel_num == CUBE_VOXEL_NUM
            assert first.voxel_offset == 0
            assert first.position.shape == (CUBE_VOXEL_NUM, 3)
            # Every recorded voxel is on the surface; the one at (1, 1, 1) is not recorded.
            assert np.all(first.is_surface)
            assert sorted(map(tuple, first.index_xyz.tolist())) == [
                (x, y, z)
                for x in range(3)
                for y in range(3)
                for z in range(3)
                if (x, y, z) != (1, 1, 1)
            ]
            assert np.allclose(np.linalg.norm(first.orientation, axis=1), 1.0)
            assert len(set(map(int, first.voxel_sid))) == CUBE_VOXEL_NUM

            links = cube.links
            assert links.link_num.shape == (frame_num,)
            assert links.link_offset.shape == (frame_num,)
            link_row_num = int(np.sum(links.link_num))
            for key in (
                "voxel_neg_sid",
                "voxel_pos_sid",
                "is_failed",
                "strain",
                "stress",
            ):
                assert getattr(links, key).shape == (link_row_num,)

            rigid_bodies = cube.rigid_bodies
            assert np.all(rigid_bodies.rigid_body_num == 1)
            assert np.array_equal(rigid_bodies.rigid_body_offset, np.arange(frame_num))
            for key in ("rigid_body_sid", "body_sid", "segment_bid", "mass"):
                assert getattr(rigid_bodies, key).shape == (frame_num,)
            assert rigid_bodies.orientation.shape == (frame_num, 4)
            for key in ("com", "linear_velocity", "angular_velocity"):
                assert getattr(rigid_bodies, key).shape == (frame_num, 3)
            assert np.all(rigid_bodies.mass > 0.0)
            assert np.all(rigid_bodies.body_sid == 0)

            joints = cube.joints
            assert np.all(joints.joint_num == 0)
            assert joints.joint_offset.shape == (frame_num,)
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


def _check_camera_groups(frame_num, camera):
    """Check the six camera groups of the perspective camera or of one stereo eye."""
    assert camera.rgb.pixel.shape == (frame_num, 1, 1, 3)
    assert camera.rgb.pixel.dtype == np.uint8
    assert camera.depth.pixel.shape == (frame_num, 1, 1)
    assert camera.normal.pixel.shape == (frame_num, 1, 1, 3)
    assert camera.motion.pixel.shape == (frame_num, 1, 1, 2)
    assert camera.entity_info.entity_type.shape == (frame_num, 1, 1)
    assert camera.entity_info.entity_gid.shape == (frame_num, 1, 1)
    assert camera.camera_state.position.shape == (frame_num, 3)
    assert camera.camera_state.orientation.shape == (frame_num, 4)
    assert np.allclose(np.linalg.norm(camera.camera_state.orientation, axis=1), 1.0)
    assert camera.camera_state.focus_distance.shape == (frame_num,)
    assert camera.camera_state.field_of_view.shape == (frame_num,)
    assert camera.rgb[0].pixel.shape == (1, 1, 3)
    assert camera.camera_state[frame_num - 1].position.shape == (3,)


def test_perspective_camera_datasets_hold_one_pixel():
    """Six groups, each one pixel per frame, and a frame reads back as one pixel."""
    with tempfile.TemporaryDirectory() as directory:
        path, _ = _run_recorded_world("camera", directory)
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
            _check_camera_groups(len(cam), cam)
            assert np.all(cam.camera_state.field_of_view > 0.0)


def test_stereo_camera_datasets_hold_one_pixel_per_eye():
    """Twelve groups, six per eye, each one pixel per frame, and the eyes sit apart."""
    with tempfile.TemporaryDirectory() as directory:
        path, _ = _run_recorded_world("stereo", directory)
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
            _check_camera_groups(len(stereo), stereo.left)
            _check_camera_groups(len(stereo), stereo.right)
            left = stereo.left.camera_state.position
            right = stereo.right.camera_state.position
            assert np.all(np.linalg.norm(left - right, axis=1) > 0.0)


def test_ray_sensor_datasets_hold_one_ray_that_hits_the_cube():
    """Seven groups, one ray per frame, and the ray hits the cube one meter away."""
    with tempfile.TemporaryDirectory() as directory:
        path, cube_gid = _run_recorded_world("ray", directory)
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
            assert hit.distance.shape == (frame_num,)
            assert hit.hit_position.shape == (frame_num, 3)
            assert np.all(hit.is_hit == 1)
            # The sensor sits one meter from the cube's near face, give or take a voxel.
            assert np.all(hit.distance > 0.98)
            assert np.all(hit.distance <= 1.0)
            assert np.allclose(
                hit.hit_position[:, 0], SENSOR_POSITION[0] + hit.distance
            )

            entity_info = ray.entity_info
            assert entity_info.entity_gid.shape == (frame_num,)
            assert entity_info.entity_type.shape == (frame_num,)
            assert np.all(entity_info.entity_gid == cube_gid)

            entity_detail = ray.entity_detail
            for key in ("body_sid", "segment_bid", "voxel_sid"):
                assert getattr(entity_detail, key).shape == (frame_num,)
            assert np.all(entity_detail.body_sid == 0)
            assert np.all(entity_detail.segment_bid == 0)

            material = ray.material
            assert material.material_id.shape == (frame_num,)
            assert material.emission.shape == (frame_num,)

            normal = ray.normal.normal
            assert normal.shape == (frame_num, 3)
            assert np.allclose(normal[:, 0], -1.0, atol=1e-3)

            velocity = ray.velocity
            assert velocity.v_hit.shape == (frame_num, 3)
            assert velocity.v_rel.shape == (frame_num, 3)
            assert velocity.v_radial.shape == (frame_num,)

            sensor_state = ray.sensor_state
            assert sensor_state.position.shape == (frame_num, 3)
            assert sensor_state.orientation.shape == (frame_num, 4)
            assert np.allclose(sensor_state.position, SENSOR_POSITION)

            assert ray.hit[0].distance.shape == (1,)
            assert ray.sensor_state[0].position.shape == (3,)


def test_region_datasets_hold_the_cube_inside_the_sphere():
    """One membership per frame, the cube's gid, and where its closest point is."""
    with tempfile.TemporaryDirectory() as directory:
        path, cube_gid = _run_recorded_world("region", directory)
        with HDF5Reader(path) as reader:
            region = reader["region"]
            frame_num = len(region)
            assert region.get_group_names() == ["memberships"]

            memberships = region.memberships
            assert np.all(memberships.membership_num == 1)
            assert np.array_equal(memberships.membership_offset, np.arange(frame_num))
            assert memberships.structure_gid.shape == (frame_num,)
            assert np.all(memberships.structure_gid == cube_gid)
            assert memberships.closest_relative_position.shape == (frame_num, 3)
            assert np.all(
                np.linalg.norm(memberships.closest_relative_position, axis=1) <= 1.0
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
        path, _ = _run_recorded_world("closed", directory)
        with open(path, "rb") as file:
            assert file.read(8) == HDF5_SIGNATURE
        with HDF5Reader(path) as reader:
            assert len(reader["cube"]) >= 2
