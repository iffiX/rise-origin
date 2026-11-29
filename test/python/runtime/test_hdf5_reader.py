# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Tests for the HDF5 reader on files written by hand.

The reader is checked against the smallest files that carry the recorder's
layout, without running a world, in order:

1. Opening a file and naming what it holds, and refusing a file without /entity.
2. Reading every row and one frame of a group counted by number and offset.
3. Reading one frame of an image group and of a state group.
4. Reading one frame of a ray sensor, whose rows per frame is constant.
5. Reading one eye of a stereo camera.
6. Refusing a missing group, a missing dataset, a frame out of range and a name
   of no known kind.
7. Closing on leaving the context.

Every test writes its own file inline; there are no shared fixtures by design.
"""

import os
import tempfile

import h5py
import numpy as np
import pytest

from rise_origin import (
    RS_InvalidArgumentException,
    RS_NotFoundException,
    RS_OutOfBoundsException,
)
from rise_origin.runtime.hdf5_reader import (
    CameraPerspectiveReader,
    CameraStereoReader,
    HDF5Reader,
    IntersectRegionReader,
    RaySensorReader,
    StructureVoxelReader,
)

FRAME_NUM = 2
VOXEL_NUM = 3
RAY_NUM = 2


def _write_time(root):
    """Write two frames of step and time under the root."""
    time = root.create_group("frames/time")
    time.create_dataset("step", data=np.arange(FRAME_NUM, dtype=np.int64) * 10)
    time.create_dataset("time_point", data=np.arange(FRAME_NUM, dtype=np.float64) * 0.1)


def _write_structure(file, name):
    """Write a structure with three voxels per frame and no links."""
    root = file.create_group(f"/entity/{name}")
    _write_time(root)
    voxels = root.create_group("frames/voxels")
    voxels.create_dataset(
        "voxel_num", data=np.full(FRAME_NUM, VOXEL_NUM, dtype=np.uint64)
    )
    voxels.create_dataset(
        "voxel_offset", data=np.arange(FRAME_NUM, dtype=np.uint64) * VOXEL_NUM
    )
    row_num = FRAME_NUM * VOXEL_NUM
    voxels.create_dataset("voxel_sid", data=np.arange(row_num, dtype=np.uint32))
    voxels.create_dataset(
        "position", data=np.arange(row_num * 3, dtype=np.float32).reshape(row_num, 3)
    )
    links = root.create_group("frames/links")
    links.create_dataset("link_num", data=np.zeros(FRAME_NUM, dtype=np.uint64))
    links.create_dataset("link_offset", data=np.zeros(FRAME_NUM, dtype=np.uint64))
    links.create_dataset("strain", data=np.zeros(0, dtype=np.float32))


def _write_camera(file, name, prefix=""):
    """Write a one pixel camera with rgb and camera state, per eye when prefixed."""
    root = file.require_group(f"/entity/{name}")
    if "frames/time" not in root:
        _write_time(root)
    rgb = root.create_group(f"frames/{prefix}rgb")
    rgb.create_dataset(
        "pixel",
        data=np.arange(FRAME_NUM * 3, dtype=np.uint8).reshape(FRAME_NUM, 1, 1, 3),
    )
    state = root.create_group(f"frames/{prefix}camera_state")
    state.create_dataset(
        "position",
        data=np.arange(FRAME_NUM * 3, dtype=np.float32).reshape(FRAME_NUM, 3),
    )
    state.create_dataset("focus_distance", data=np.ones(FRAME_NUM, dtype=np.float32))


def _write_ray_sensor(file, name):
    """Write a two ray sensor with hits and sensor state."""
    root = file.create_group(f"/entity/{name}")
    _write_time(root)
    hit = root.create_group("frames/hit")
    row_num = FRAME_NUM * RAY_NUM
    hit.create_dataset("is_hit", data=np.ones(row_num, dtype=np.uint8))
    hit.create_dataset("distance", data=np.arange(row_num, dtype=np.float32))
    state = root.create_group("frames/sensor_state")
    state.create_dataset("position", data=np.zeros((FRAME_NUM, 3), dtype=np.float32))


def _write_region(file, name):
    """Write a region with one membership per frame."""
    root = file.create_group(f"/entity/{name}")
    _write_time(root)
    memberships = root.create_group("frames/memberships")
    memberships.create_dataset(
        "membership_num", data=np.ones(FRAME_NUM, dtype=np.uint64)
    )
    memberships.create_dataset(
        "membership_offset", data=np.arange(FRAME_NUM, dtype=np.uint64)
    )
    memberships.create_dataset(
        "structure_gid", data=np.full(FRAME_NUM, 7, dtype=np.uint64)
    )


def _write_every_kind(path):
    """Write one name of every kind into the file at the path."""
    with h5py.File(path, "w") as file:
        _write_structure(file, "cube")
        _write_camera(file, "cam")
        _write_camera(file, "stereo", prefix="left_")
        _write_camera(file, "stereo", prefix="right_")
        _write_ray_sensor(file, "ray")
        _write_region(file, "region")


def test_opens_a_file_and_names_every_kind():
    """Every name is listed and answered with the reader of its kind."""
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "kinds.h5")
        _write_every_kind(path)
        with HDF5Reader(path) as reader:
            assert sorted(reader.get_names()) == [
                "cam",
                "cube",
                "ray",
                "region",
                "stereo",
            ]
            assert sorted(reader) == sorted(reader.get_names())
            assert len(reader) == 5
            assert "cube" in reader
            assert "nobody" not in reader
            assert isinstance(reader["cube"], StructureVoxelReader)
            assert isinstance(reader["cam"], CameraPerspectiveReader)
            assert isinstance(reader["stereo"], CameraStereoReader)
            assert isinstance(reader["ray"], RaySensorReader)
            assert isinstance(reader["region"], IntersectRegionReader)
            assert reader["cube"].get_name() == "cube"
            assert reader["cube"] is reader["cube"]
            with pytest.raises(RS_NotFoundException):
                reader["nobody"]


def test_refuses_a_file_without_an_entity_root():
    """A file that is not a recorder's file is refused on open."""
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "empty.h5")
        with h5py.File(path, "w") as file:
            file.create_group("/other")
        with pytest.raises(RS_InvalidArgumentException):
            HDF5Reader(path)


def test_reads_every_row_and_one_frame_of_a_counted_group():
    """A counted group answers all rows, or the rows of one frame by offset and number."""
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "counted.h5")
        _write_every_kind(path)
        with HDF5Reader(path) as reader:
            cube = reader["cube"]
            assert len(cube) == FRAME_NUM
            assert sorted(cube.get_group_names()) == ["links", "voxels"]
            assert cube.time.step.tolist() == [0, 10]
            assert np.allclose(cube.time.time_point, [0.0, 0.1])
            assert cube.time[1].step == 10

            voxels = cube.voxels
            assert len(voxels) == FRAME_NUM
            assert voxels.get_name() == "voxels"
            assert sorted(voxels.get_dataset_names()) == [
                "position",
                "voxel_num",
                "voxel_offset",
                "voxel_sid",
            ]
            assert voxels.voxel_num.tolist() == [VOXEL_NUM, VOXEL_NUM]
            assert voxels.voxel_sid.shape == (FRAME_NUM * VOXEL_NUM,)
            assert voxels.position.shape == (FRAME_NUM * VOXEL_NUM, 3)

            second = voxels[1]
            assert second.get_frame_index() == 1
            assert second.get_dataset_names() == voxels.get_dataset_names()
            assert second.voxel_num == VOXEL_NUM
            assert second.voxel_offset == VOXEL_NUM
            assert second.voxel_sid.tolist() == [3, 4, 5]
            assert second.position.shape == (VOXEL_NUM, 3)
            assert second.position[0].tolist() == [9.0, 10.0, 11.0]

            links = cube.links[0]
            assert links.link_num == 0
            assert links.strain.shape == (0,)


def test_reads_one_frame_of_an_image_and_a_state_group():
    """An image or state group answers the frame's slice along its first axis."""
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "camera.h5")
        _write_every_kind(path)
        with HDF5Reader(path) as reader:
            cam = reader["cam"]
            assert sorted(cam.get_group_names()) == ["camera_state", "rgb"]
            assert cam.rgb.pixel.shape == (FRAME_NUM, 1, 1, 3)
            assert cam.rgb[1].pixel.tolist() == [[[3, 4, 5]]]
            state = cam.camera_state[1]
            assert state.position.tolist() == [3.0, 4.0, 5.0]
            assert state.focus_distance == 1.0


def test_reads_one_frame_of_a_ray_sensor():
    """A ray sensor group answers the frame's rays, as many per frame as the file holds."""
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "ray.h5")
        _write_every_kind(path)
        with HDF5Reader(path) as reader:
            ray = reader["ray"]
            assert ray.hit.distance.shape == (FRAME_NUM * RAY_NUM,)
            assert ray.hit[1].distance.tolist() == [2.0, 3.0]
            assert ray.hit[1].is_hit.tolist() == [1, 1]
            assert ray.sensor_state[0].position.shape == (3,)


def test_reads_one_eye_of_a_stereo_camera():
    """A stereo camera answers each eye's groups under the eye."""
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "stereo.h5")
        _write_every_kind(path)
        with HDF5Reader(path) as reader:
            stereo = reader["stereo"]
            assert len(stereo) == FRAME_NUM
            assert sorted(stereo.get_group_names()) == [
                "left_camera_state",
                "left_rgb",
                "right_camera_state",
                "right_rgb",
            ]
            assert sorted(stereo.left.get_group_names()) == [
                "left_camera_state",
                "left_rgb",
            ]
            assert stereo.left.rgb.pixel.shape == (FRAME_NUM, 1, 1, 3)
            assert stereo.right.rgb[0].pixel.tolist() == [[[0, 1, 2]]]
            assert stereo.left.camera_state[1].position.tolist() == [3.0, 4.0, 5.0]
            assert stereo.left.time.step.tolist() == stereo.time.step.tolist()


def test_refuses_a_missing_group_a_missing_dataset_a_frame_out_of_range_and_an_unknown_kind():
    """What the file lacks, a frame past the end and a name of no kind are refused."""
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "refused.h5")
        _write_every_kind(path)
        with h5py.File(path, "a") as file:
            root = file.create_group("/entity/odd")
            _write_time(root)
            root.create_group("frames/something_else")
        with HDF5Reader(path) as reader:
            cube = reader["cube"]
            with pytest.raises(RS_NotFoundException):
                cube.joints
            with pytest.raises(RS_NotFoundException):
                cube.voxels.mass
            with pytest.raises(RS_NotFoundException):
                cube.voxels[0].mass
            with pytest.raises(RS_OutOfBoundsException):
                cube.voxels[FRAME_NUM]
            with pytest.raises(RS_OutOfBoundsException):
                reader["cam"].rgb[-1]
            with pytest.raises(RS_InvalidArgumentException):
                reader["odd"]


def test_closes_on_leaving_the_context():
    """Leaving the context closes the file, so the datasets cannot be read any more."""
    with tempfile.TemporaryDirectory() as directory:
        path = os.path.join(directory, "closed.h5")
        _write_every_kind(path)
        with HDF5Reader(path) as reader:
            cube = reader["cube"]
            assert len(cube) == FRAME_NUM
        with pytest.raises(Exception):
            cube.voxels.position
