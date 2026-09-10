# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Reading back the HDF5 files the engine's HDF5 recorder writes.

Every record sits under ``/entity/<name>/frames``, with a ``time`` group holding the
step and the time point of each frame and one group per record part. ``HDF5Reader``
opens a file and answers a record reader per name; a record reader answers its groups
as attributes, a group answers its datasets as attributes and one frame by index, and a
frame answers that frame's rows of each dataset.

Example:
    with HDF5Reader("run.h5") as reader:
        reader.get_names()             # ["cube", "cam", "stereo", "ray", "region"]
        cube = reader["cube"]          # StructureVoxelReader
        len(cube)                      # number of frames
        cube.time.step                 # (frame_num,)
        cube.voxels.position           # (row_num, 3), every frame back to back
        cube.voxels[3].position        # (voxel_num, 3), the rows of frame 3
        cube.voxels[3].voxel_num       # scalar
        reader["cam"].rgb[2].pixel     # (height, width, 3)
        reader["stereo"].left.rgb[2].pixel
        reader["ray"].hit[2].distance  # (ray_num,)
        reader["region"].memberships[2].structure_gid
"""

import h5py
import numpy as np

from rise_origin import (
    RS_InvalidArgumentException,
    RS_NotFoundException,
    RS_OutOfBoundsException,
)

__all__ = [
    "HDF5Frame",
    "HDF5FrameGroup",
    "StructureVoxelReader",
    "CameraPerspectiveReader",
    "CameraStereoReader",
    "RaySensorReader",
    "IntersectRegionReader",
    "HDF5Reader",
]


class HDF5Frame:
    """One frame of a frame group: each dataset answers its rows of that frame.

    Args:
        group: The ``frames/<group name>`` group.
        frame_index: The frame this object cuts out.
        rows: The row slice of the frame in the row datasets, ``None`` when every
            dataset holds one row per frame.
        frame_dataset_names: Datasets holding one value per frame even in a group of
            row datasets, the row count and the row offset.
    """

    def __init__(
        self,
        group: h5py.Group,
        frame_index: int,
        rows: slice | None,
        frame_dataset_names: tuple[str, ...],
    ) -> None:
        self._group = group
        self._frame_index = frame_index
        self._rows = rows
        self._frame_dataset_names = frame_dataset_names

    def get_frame_index(self) -> int:
        """Return the index of this frame."""
        return self._frame_index

    def get_dataset_names(self) -> list[str]:
        """Return the datasets of the group."""
        return list(self._group)

    def __getattr__(self, name: str) -> np.ndarray:
        if name.startswith("_"):
            raise AttributeError(name)
        if name not in self._group:
            raise RS_NotFoundException(
                f"Group {self._group.name} holds no dataset named {name!r}"
            )
        if self._rows is None or name in self._frame_dataset_names:
            return self._group[name][self._frame_index]
        return self._group[name][self._rows]


class HDF5FrameGroup:
    """One frame group of a record: its datasets whole, or one frame of them by index.

    A group either counts its rows per frame with a number and an offset dataset, or
    appends a fixed number of rows per frame, or holds one row per frame.

    Args:
        group: The ``frames/<group name>`` group.
        frame_num: Number of frames the record holds.
        num_dataset_name: Dataset holding the row count of each frame.
        offset_dataset_name: Dataset holding the first row of each frame.
        is_frame_row_fixed: Whether every frame appends the same number of rows.
    """

    def __init__(
        self,
        group: h5py.Group,
        frame_num: int,
        num_dataset_name: str | None = None,
        offset_dataset_name: str | None = None,
        is_frame_row_fixed: bool = False,
    ) -> None:
        self._group = group
        self._frame_num = frame_num
        self._num_dataset_name = num_dataset_name
        self._offset_dataset_name = offset_dataset_name
        self._is_frame_row_fixed = is_frame_row_fixed
        self._frame_row_num = 0
        dataset_names = list(group)
        if is_frame_row_fixed and frame_num > 0 and dataset_names:
            self._frame_row_num = len(group[dataset_names[0]]) // frame_num

    def get_name(self) -> str:
        """Return the group name under ``frames``."""
        return self._group.name.rsplit("/", 1)[-1]

    def get_dataset_names(self) -> list[str]:
        """Return the datasets of the group."""
        return list(self._group)

    def __len__(self) -> int:
        return self._frame_num

    def __getitem__(self, frame_index: int) -> HDF5Frame:
        if frame_index < 0 or frame_index >= self._frame_num:
            raise RS_OutOfBoundsException(
                f"Frame index {frame_index} is out of range in {self._group.name}, "
                f"which holds {self._frame_num} frames"
            )
        if self._num_dataset_name is not None:
            row_num = int(self._group[self._num_dataset_name][frame_index])
            row_offset = int(self._group[self._offset_dataset_name][frame_index])
            rows = slice(row_offset, row_offset + row_num)
            frame_dataset_names = (self._num_dataset_name, self._offset_dataset_name)
        elif self._is_frame_row_fixed:
            row_offset = frame_index * self._frame_row_num
            rows = slice(row_offset, row_offset + self._frame_row_num)
            frame_dataset_names = ()
        else:
            rows = None
            frame_dataset_names = ()
        return HDF5Frame(self._group, frame_index, rows, frame_dataset_names)

    def __getattr__(self, name: str) -> np.ndarray:
        if name.startswith("_"):
            raise AttributeError(name)
        if name not in self._group:
            raise RS_NotFoundException(
                f"Group {self._group.name} holds no dataset named {name!r}"
            )
        return self._group[name][:]


class _HDF5RecordReader:
    """The frames of one record: its name, its frame count, its time and its groups.

    Args:
        name: Entity name the record was written under.
        group: The ``/entity/<name>`` group.
    """

    def __init__(self, name: str, group: h5py.Group) -> None:
        self._name = name
        self._frames_group = group["frames"]
        self._frame_num = len(self._frames_group["time"]["step"])
        self._time = HDF5FrameGroup(self._frames_group["time"], self._frame_num)
        self._groups: dict[str, HDF5FrameGroup] = {}

    @property
    def time(self) -> HDF5FrameGroup:
        """The time group: ``step`` and ``time_point``, one per frame."""
        return self._time

    def get_name(self) -> str:
        """Return the entity name of this record."""
        return self._name

    def get_group_names(self) -> list[str]:
        """Return the frame groups this record holds, without the time group."""
        return list(self._groups)

    def __len__(self) -> int:
        return self._frame_num

    def _add_group(
        self,
        group_name: str,
        num_dataset_name: str | None = None,
        offset_dataset_name: str | None = None,
        is_frame_row_fixed: bool = False,
    ) -> None:
        """Register one frame group when the file holds it."""
        if group_name not in self._frames_group:
            return
        self._groups[group_name] = HDF5FrameGroup(
            self._frames_group[group_name],
            self._frame_num,
            num_dataset_name=num_dataset_name,
            offset_dataset_name=offset_dataset_name,
            is_frame_row_fixed=is_frame_row_fixed,
        )

    def _get_group(self, group_name: str) -> HDF5FrameGroup:
        """Return one frame group, or raise when the record does not hold it."""
        if group_name not in self._groups:
            raise RS_NotFoundException(
                f"Record {self._name!r} holds no frames/{group_name} group"
            )
        return self._groups[group_name]


class StructureVoxelReader(_HDF5RecordReader):
    """The frames of one structure voxel record.

    Every group counts its rows per frame with a ``<row>_num`` and a ``<row>_offset``
    dataset, which a frame answers as scalars.

    Args:
        name: Entity name the record was written under.
        group: The ``/entity/<name>`` group.
    """

    def __init__(self, name: str, group: h5py.Group) -> None:
        super().__init__(name, group)
        self._add_group("voxels", "voxel_num", "voxel_offset")
        self._add_group("links", "link_num", "link_offset")
        self._add_group("rigid_bodies", "rigid_body_num", "rigid_body_offset")
        self._add_group("joints", "joint_num", "joint_offset")

    @property
    def voxels(self) -> HDF5FrameGroup:
        """The voxel group, one row per voxel: ``voxel_num``, ``voxel_offset``,
        ``body_sid``, ``voxel_sid``, ``segment_bid``, ``index_xyz``, ``connectivity``,
        ``is_surface``, ``is_rigid``, ``material``, ``expansion``, ``orientation``,
        ``position``, ``ppp_offset``, ``nnn_offset``, ``linear_velocity``,
        ``angular_velocity``, ``poissons_strain``."""
        return self._get_group("voxels")

    @property
    def links(self) -> HDF5FrameGroup:
        """The link group, one row per link: ``link_num``, ``link_offset``,
        ``voxel_neg_sid``, ``voxel_pos_sid``, ``is_failed``, ``strain``, ``stress``."""
        return self._get_group("links")

    @property
    def rigid_bodies(self) -> HDF5FrameGroup:
        """The rigid body group, one row per body: ``rigid_body_num``,
        ``rigid_body_offset``, ``rigid_body_sid``, ``body_sid``, ``segment_bid``, ``mass``,
        ``orientation``, ``com``, ``linear_velocity``, ``angular_velocity``."""
        return self._get_group("rigid_bodies")

    @property
    def joints(self) -> HDF5FrameGroup:
        """The joint group, one row per joint: ``joint_num``, ``joint_offset``,
        ``rigid_body_a_sid``, ``rigid_body_b_sid``, ``type``, ``position``, ``axis``, the
        ``hinge_*`` signal sid, limits, angle and torque, and the ``prismatic_*`` signal
        sid, limits, distance and force."""
        return self._get_group("joints")


class CameraPerspectiveReader(_HDF5RecordReader):
    """The frames of one perspective camera record, or of one eye of a stereo camera.

    Every group holds one row per frame, so a frame answers each dataset's slice along
    its first axis.

    Args:
        name: Entity name the record was written under.
        group: The ``/entity/<name>`` group.
        prefix: The eye prefix of the groups, ``"left_"`` or ``"right_"`` for a stereo
            camera, empty for a perspective camera.
    """

    def __init__(self, name: str, group: h5py.Group, prefix: str = "") -> None:
        super().__init__(name, group)
        self._prefix = prefix
        self._add_group(prefix + "rgb")
        self._add_group(prefix + "depth")
        self._add_group(prefix + "normal")
        self._add_group(prefix + "motion")
        self._add_group(prefix + "entity_info")
        self._add_group(prefix + "camera_state")

    @property
    def rgb(self) -> HDF5FrameGroup:
        """The color group: ``pixel`` of shape (frame, height, width, 3), uint8."""
        return self._get_group(self._prefix + "rgb")

    @property
    def depth(self) -> HDF5FrameGroup:
        """The depth group: ``pixel`` of shape (frame, height, width), float."""
        return self._get_group(self._prefix + "depth")

    @property
    def normal(self) -> HDF5FrameGroup:
        """The normal group: ``pixel`` of shape (frame, height, width, 3), float."""
        return self._get_group(self._prefix + "normal")

    @property
    def motion(self) -> HDF5FrameGroup:
        """The motion group: ``pixel`` of shape (frame, height, width, 3), float."""
        return self._get_group(self._prefix + "motion")

    @property
    def entity_info(self) -> HDF5FrameGroup:
        """The entity info group: ``entity_type`` and ``entity_gid`` of shape
        (frame, height, width)."""
        return self._get_group(self._prefix + "entity_info")

    @property
    def camera_state(self) -> HDF5FrameGroup:
        """The camera state group: ``position``, ``orientation``, ``focus_distance``,
        ``field_of_view``, one per frame."""
        return self._get_group(self._prefix + "camera_state")


class CameraStereoReader(_HDF5RecordReader):
    """The frames of one stereo camera record, one set of camera groups per eye.

    Args:
        name: Entity name the record was written under.
        group: The ``/entity/<name>`` group.
    """

    _EYE_GROUP_NAMES = (
        "rgb",
        "depth",
        "normal",
        "motion",
        "entity_info",
        "camera_state",
    )

    def __init__(self, name: str, group: h5py.Group) -> None:
        super().__init__(name, group)
        for eye in ("left_", "right_"):
            for group_name in self._EYE_GROUP_NAMES:
                self._add_group(eye + group_name)
        self._left = CameraPerspectiveReader(name, group, "left_")
        self._right = CameraPerspectiveReader(name, group, "right_")

    @property
    def left(self) -> CameraPerspectiveReader:
        """The left eye, answering the camera groups of the ``left_`` prefix."""
        return self._left

    @property
    def right(self) -> CameraPerspectiveReader:
        """The right eye, answering the camera groups of the ``right_`` prefix."""
        return self._right


class RaySensorReader(_HDF5RecordReader):
    """The frames of one ray sensor record.

    Every ray group appends one row per ray per frame, and the sensor state group holds
    one row per frame.

    Args:
        name: Entity name the record was written under.
        group: The ``/entity/<name>`` group.
    """

    def __init__(self, name: str, group: h5py.Group) -> None:
        super().__init__(name, group)
        self._add_group("hit", is_frame_row_fixed=True)
        self._add_group("entity_info", is_frame_row_fixed=True)
        self._add_group("entity_detail", is_frame_row_fixed=True)
        self._add_group("material", is_frame_row_fixed=True)
        self._add_group("normal", is_frame_row_fixed=True)
        self._add_group("velocity", is_frame_row_fixed=True)
        self._add_group("sensor_state")

    @property
    def hit(self) -> HDF5FrameGroup:
        """The hit group, one row per ray: ``is_hit``, ``distance``, ``hit_position``."""
        return self._get_group("hit")

    @property
    def entity_info(self) -> HDF5FrameGroup:
        """The entity info group, one row per ray: ``entity_gid``, ``entity_type``."""
        return self._get_group("entity_info")

    @property
    def entity_detail(self) -> HDF5FrameGroup:
        """The entity detail group, one row per ray: ``body_sid``, ``segment_bid``,
        ``voxel_sid``."""
        return self._get_group("entity_detail")

    @property
    def material(self) -> HDF5FrameGroup:
        """The material group, one row per ray: ``material_id``, ``emission``."""
        return self._get_group("material")

    @property
    def normal(self) -> HDF5FrameGroup:
        """The normal group, one row per ray: ``normal``."""
        return self._get_group("normal")

    @property
    def velocity(self) -> HDF5FrameGroup:
        """The velocity group, one row per ray: ``v_hit``, ``v_rel``, ``v_radial``."""
        return self._get_group("velocity")

    @property
    def sensor_state(self) -> HDF5FrameGroup:
        """The sensor state group: ``position``, ``orientation``, one per frame."""
        return self._get_group("sensor_state")


class IntersectRegionReader(_HDF5RecordReader):
    """The frames of one intersect region record.

    Args:
        name: Entity name the record was written under.
        group: The ``/entity/<name>`` group.
    """

    def __init__(self, name: str, group: h5py.Group) -> None:
        super().__init__(name, group)
        self._add_group("memberships", "membership_num", "membership_offset")

    @property
    def memberships(self) -> HDF5FrameGroup:
        """The membership group, one row per structure inside the region:
        ``membership_num``, ``membership_offset``, ``structure_gid``,
        ``closest_relative_position``."""
        return self._get_group("memberships")


class HDF5Reader:
    """One recorded HDF5 file, opened for reading.

    Args:
        file_path: Path of the file to open.

    Raises:
        RS_InvalidArgumentException: If the file holds no ``/entity`` group.
    """

    _STRUCTURE_GROUP_NAMES = frozenset({"voxels", "links", "rigid_bodies", "joints"})

    def __init__(self, file_path: str) -> None:
        self._file_path = file_path
        self._file = h5py.File(file_path, "r")
        if "/entity" not in self._file:
            self._file.close()
            raise RS_InvalidArgumentException(
                f"File {file_path!r} holds no /entity group"
            )
        self._entity_group = self._file["/entity"]
        self._readers: dict[
            str,
            StructureVoxelReader
            | CameraPerspectiveReader
            | CameraStereoReader
            | RaySensorReader
            | IntersectRegionReader,
        ] = {}

    def get_names(self) -> list[str]:
        """Return every name written under /entity."""
        return list(self._entity_group)

    def close(self) -> None:
        """Close the file."""
        self._file.close()

    def __len__(self) -> int:
        return len(self._entity_group)

    def __iter__(self):
        return iter(self._entity_group)

    def __contains__(self, name: str) -> bool:
        return name in self._entity_group

    def __getitem__(
        self, name: str
    ) -> (
        StructureVoxelReader
        | CameraPerspectiveReader
        | CameraStereoReader
        | RaySensorReader
        | IntersectRegionReader
    ):
        """Return the record reader of one name.

        Args:
            name: A name listed by ``get_names``.

        Returns:
            The reader of the record kind written under that name.

        Raises:
            RS_NotFoundException: If the file holds no record under that name.
            RS_InvalidArgumentException: If the frame groups match no record kind.
        """
        if name in self._readers:
            return self._readers[name]
        if name not in self._entity_group:
            raise RS_NotFoundException(
                f"File {self._file_path!r} holds no entity named {name!r}"
            )

        group = self._entity_group[name]
        if "frames" not in group:
            raise RS_NotFoundException(f"Entity {name!r} holds no frames group")
        group_names = set(group["frames"])

        # A camera and a ray sensor share group names, so the state group each one
        # always writes decides between them.
        if group_names & self._STRUCTURE_GROUP_NAMES:
            reader = StructureVoxelReader(name, group)
        elif "left_camera_state" in group_names:
            reader = CameraStereoReader(name, group)
        elif "camera_state" in group_names:
            reader = CameraPerspectiveReader(name, group)
        elif "sensor_state" in group_names:
            reader = RaySensorReader(name, group)
        elif "memberships" in group_names:
            reader = IntersectRegionReader(name, group)
        else:
            raise RS_InvalidArgumentException(
                f"Entity {name!r} holds no known record frame group, "
                f"only {sorted(group_names)}"
            )

        self._readers[name] = reader
        return reader

    def __enter__(self) -> "HDF5Reader":
        return self

    def __exit__(self, exc_type, exc_value, traceback) -> None:
        self.close()
