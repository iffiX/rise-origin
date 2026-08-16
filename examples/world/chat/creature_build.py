# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The creature: a four legged walker carrying one big glass eye.

The body follows the quadruped example: a torso and four legs, each leg an
upper and a lower part, hinged at hip and knee and driven by one signal per
joint. What is new is the head. A column rises off the torso and carries a
ball, and over the ball sits a cover of tinted blue glass. The eye camera
is mounted inside that cover, so every ray it gathers crosses the glass
first and bends there: the creature does not see a picture pasted over its
eye, it sees the world through a lens the renderer actually traces.

The whole body also carries a voxel record, so the same run can read what
its skin is being pressed by.
"""

import math
from typing import Dict, List, Sequence, Tuple

import numpy as np

from rise_origin import (
    RS_NULL_INDEX,
    RSE_StructureVoxelConstraintType,
    RSE_StructureVoxelRecordLinkRange,
    RSE_StructureVoxelRecordRigidBodyRange,
    RSE_StructureVoxelRecordVoxelRange,
    RVec3rf,
)
from rise_origin.rsc import entity as rsc_entity
from rise_origin.rsc import essence as rsc_essence
from rise_origin.rsc import resource as rsc_resource

# The materials the body is written from; a voxel's id indexes this row.
CORE_MATERIAL = "chat.creature_core"
SKIN_MATERIAL = "chat.creature_skin"
EYE_MATERIAL = "chat.creature_eye"
GLASS_MATERIAL = "chat.creature_glass"
LENS_MATERIAL = "chat.creature_lens"
MATERIAL_REFERENCES = (
    CORE_MATERIAL,
    SKIN_MATERIAL,
    EYE_MATERIAL,
    GLASS_MATERIAL,
    LENS_MATERIAL,
)
CORE_ID, SKIN_ID, EYE_ID, GLASS_ID, LENS_ID = range(5)

# The looks: a dark body, a paler skin, a bright eye, and the blue glass
# the eye watches the world through.
CORE_ALBEDO = (0.11, 0.21, 0.34)
SKIN_ALBEDO = (0.16, 0.34, 0.44)
EYE_ALBEDO = (0.86, 0.90, 0.94)
# The iris is an opaque ring, so it keeps its color instead of showing the
# dark hollow behind it; the pupil in its middle is the clear lens the
# camera actually looks out through.
IRIS_ALBEDO = (0.09, 0.38, 0.82)
IRIS_ROUGHNESS = 0.12
LENS_ALBEDO = (0.84, 0.92, 0.97)
LENS_IOR = 1.5
LENS_ROUGHNESS = 0.0

# The body's matter (unit: kg/m3, Pa). The skin stays soft but slow: a
# heavy, gentle soft body keeps its pressure wave under the step the rest
# of the world runs at.
CORE_DENSITY = 900.0
EYE_DENSITY = 700.0
GLASS_DENSITY = 2500.0
SKIN_MODULUS = 1.5e4
SKIN_DENSITY = 2000.0
SKIN_POISSONS_RATIO = 0.35

# The shape, in meters. Cells come from whatever voxel edge the caller
# asks for, so the creature keeps its proportions at any resolution.
TORSO_SIZE = (1.10, 0.44, 0.32)
LEG_SIZE = (0.11, 0.11, 0.46)
STUB_SIZE = (0.10, 0.10, 0.12)
EYE_RADIUS = 0.16
EYE_SHELL = 0.04

# The face of the eye: the iris covers the front cap out to this angle off
# the way it looks, and the pupil inside it is a paler, barely tinted lens
# the camera behind it looks out through (unit: deg).
IRIS_ANGLE_DEG = 48.0
PUPIL_ANGLE_DEG = 17.0

# How far down the stub the ball sits, in voxels, so the two weld.
EYE_SINK_CELLS = 2.0


# How the legs are set and driven.
UPPER_ANGLE = math.radians(45.0)
LOWER_ANGLE = math.radians(-45.0)
UPPER_LATERAL = 0.07
LOWER_LATERAL = 0.16
HIP_MIN, HIP_MAX = -0.7, 0.7
KNEE_MIN, KNEE_MAX = -1.0, 1.0
HINGE_TORQUE = 40.0

# The eye camera: how wide it sees and how many rays it spends.
EYE_IMAGE_SIZE = 260
EYE_FIELD_OF_VIEW = 70.0
EYE_SAMPLES = 4
EYE_MAX_DEPTH = 6


class CreatureBuild:
    """Writes one walker, its glass eye, and the materials both are made of."""

    @staticmethod
    def make_soft_step(voxel_size: float) -> float:
        """Return the largest step the skin stays stable at (unit: s).

        Args:
            voxel_size: The body's voxel edge, in meters.
        """
        ratio = SKIN_POISSONS_RATIO
        wave = math.sqrt(
            SKIN_MODULUS
            * (1.0 - ratio)
            / ((1.0 + ratio) * (1.0 - 2.0 * ratio) * SKIN_DENSITY)
        )
        return voxel_size / (6.0 * wave)

    @staticmethod
    def make_material_rscs(is_soft: bool = False) -> List[object]:
        """Return the body's materials, looks first.

        Args:
            is_soft: Whether the skin material is released as soft matter;
                False keeps the whole body rigid, which needs no small step.
        """
        rscs: List[object] = []
        for material, albedo in (
            (CORE_MATERIAL, CORE_ALBEDO),
            (SKIN_MATERIAL, SKIN_ALBEDO),
            (EYE_MATERIAL, EYE_ALBEDO),
        ):
            rscs.append(
                rsc_resource.TextureConstant(f"{material}#albedo", value=albedo)
            )
            rscs.append(rsc_essence.Material(material))
            rscs.append(
                rsc_essence.MaterialOpticalPropertySimpleMicrofacet(
                    f"{material}#optic",
                    material_reference=material,
                    albedo_texture_reference=f"{material}#albedo",
                )
            )
        rscs.append(
            rsc_essence.MaterialPhysicalPropertyRigid(
                f"{CORE_MATERIAL}#rigid",
                material_reference=CORE_MATERIAL,
                density=CORE_DENSITY,
            )
        )
        rscs.append(
            rsc_essence.MaterialPhysicalPropertyRigid(
                f"{EYE_MATERIAL}#rigid",
                material_reference=EYE_MATERIAL,
                density=EYE_DENSITY,
            )
        )
        if is_soft:
            rscs.append(
                rsc_essence.MaterialPhysicalPropertySoft(
                    f"{SKIN_MATERIAL}#soft",
                    material_reference=SKIN_MATERIAL,
                    elastic_modulus=SKIN_MODULUS,
                    density=SKIN_DENSITY,
                    poissons_ratio=SKIN_POISSONS_RATIO,
                )
            )
        else:
            rscs.append(
                rsc_essence.MaterialPhysicalPropertyRigid(
                    f"{SKIN_MATERIAL}#rigid",
                    material_reference=SKIN_MATERIAL,
                    density=SKIN_DENSITY,
                )
            )
        for material, albedo, roughness, is_clear in (
            (GLASS_MATERIAL, IRIS_ALBEDO, IRIS_ROUGHNESS, False),
            (LENS_MATERIAL, LENS_ALBEDO, LENS_ROUGHNESS, True),
        ):
            rscs.extend(
                [
                    rsc_resource.TextureConstant(f"{material}#albedo", value=albedo),
                    rsc_resource.TextureConstant(
                        f"{material}#rm", value=(roughness, 0.0, 0.0)
                    ),
                    rsc_essence.Material(material),
                    rsc_essence.MaterialPhysicalPropertyRigid(
                        f"{material}#rigid",
                        material_reference=material,
                        density=GLASS_DENSITY,
                    ),
                    rsc_essence.MaterialOpticalPropertySimpleMicrofacet(
                        f"{material}#optic",
                        material_reference=material,
                        albedo_texture_reference=f"{material}#albedo",
                        roughness_metalness_texture_reference=f"{material}#rm",
                        is_transparent=is_clear,
                        ior=LENS_IOR,
                    ),
                ]
            )
        return rscs

    @staticmethod
    def make_structure(
        *,
        name: str,
        camera_name: str,
        controller_name: str,
        stand: Sequence[float],
        voxel_size: float = 0.02,
        turn_deg: float = 0.0,
        is_soft: bool = False,
    ) -> Tuple[object, object, Dict]:
        """Return the creature, its eye camera, and a note about its shape.

        Args:
            name: The structure's name in the world.
            camera_name: The eye camera's name in the world.
            controller_name: The controller its records and signals ride.
            stand: Where the creature's feet meet the ground, in meters.
            voxel_size: The body's voxel edge, in meters.
            turn_deg: Which way the creature faces, in degrees about z.
            is_soft: Whether the skin is soft matter rather than rigid.
        """
        torso_cells = CreatureBuild._make_cells(TORSO_SIZE, voxel_size)
        leg_cells = CreatureBuild._make_cells(LEG_SIZE, voxel_size)
        torso_size = np.asarray(torso_cells) * voxel_size
        leg_size = np.asarray(leg_cells) * voxel_size
        shell = 1 if is_soft else 0
        lift = torso_size[2] / 2.0 + leg_size[2] * math.cos(UPPER_ANGLE) * 2.0
        torso_corner = (
            -torso_size[0] / 2.0,
            -torso_size[1] / 2.0,
            lift - torso_size[2] / 2.0,
        )
        bodies = [
            CreatureBuild._make_shelled_box(
                torso_cells, shell, CORE_ID, SKIN_ID, torso_corner, voxel_size
            )
        ]
        constraints = []
        CreatureBuild._add_legs(
            bodies,
            constraints,
            torso_corner,
            torso_size,
            leg_cells,
            leg_size,
            shell,
            voxel_size,
        )
        head_anchor = (
            torso_corner[0] + torso_size[0] * 0.72,
            0.0,
            torso_corner[2] + torso_size[2],
        )
        eye_middle = CreatureBuild._add_head(bodies, head_anchor, voxel_size)
        # A body of a structure only rides along when something holds it, so
        # the head is bolted to the torso rather than left to fall off.
        constraints.append(
            rsc_entity.StructureVoxelConstraint(
                RSE_StructureVoxelConstraintType.RSE_STRUCTURE_VOXEL_FIXED_JOINT,
                a_body_sid=0,
                a_segment_bid=0,
                b_body_sid=len(bodies) - 1,
                b_segment_bid=0,
                relative_anchor=head_anchor,
            )
        )

        creature = rsc_entity.StructureVoxel(
            name,
            origin_position=RVec3rf(tuple(float(part) for part in stand)),
            orientation=CreatureBuild._make_turn(turn_deg),
            material_references=list(MATERIAL_REFERENCES),
            bodies=bodies,
            constraints=constraints,
            signal=rsc_entity.StructureVoxelSignal(
                f"{name}#signal",
                source_controller_reference=controller_name,
                hinge_signal_num=8,
            ),
            record=rsc_entity.StructureVoxelRecord(
                f"{name}#feel",
                voxel_record_range=(
                    RSE_StructureVoxelRecordVoxelRange.RSE_STRUCTURE_VOXEL_RECORD_VOXEL_RANGE_ALL
                ),
                link_record_range=(
                    RSE_StructureVoxelRecordLinkRange.RSE_STRUCTURE_VOXEL_RECORD_LINK_RANGE_NONE
                ),
                rigid_body_record_range=(
                    RSE_StructureVoxelRecordRigidBodyRange.RSE_STRUCTURE_VOXEL_RECORD_RIGID_BODY_RANGE_ALL
                ),
                target_controller_reference=controller_name,
            ),
        )
        camera = rsc_entity.CameraPerspectiveRigidBodyLinked(
            camera_name,
            structure_name=name,
            body_sid=len(bodies) - 1,
            relative_anchor=RVec3rf(
                (float(eye_middle[0]), float(eye_middle[1]), float(eye_middle[2]))
            ),
            relative_orientation=(0.0, 0.0, 0.0, 1.0),
            image_width=EYE_IMAGE_SIZE,
            image_height=EYE_IMAGE_SIZE,
            samples_per_pixel=EYE_SAMPLES,
            max_depth=EYE_MAX_DEPTH,
            field_of_view=EYE_FIELD_OF_VIEW,
            record=rsc_entity.CameraPerspectiveRecord(
                f"{camera_name}#rec",
                has_rgb=True,
                target_controller_reference=controller_name,
            ),
        )
        note = {
            "length": float(torso_size[0]),
            "stand_height": float(lift),
            "body_num": len(bodies),
            "joint_num": len(constraints),
            "voxel_size": voxel_size,
            "is_soft": bool(is_soft),
        }
        return creature, camera, note

    @staticmethod
    def _add_legs(
        bodies: List[object],
        constraints: List[object],
        torso_corner,
        torso_size,
        leg_cells,
        leg_size,
        shell: int,
        voxel_size: float,
    ) -> None:
        """Hang four legs off the torso, each hinged at hip and knee."""
        corners = [
            (leg_size[0] / 2.0, 0.0, True),
            (torso_size[0] - leg_size[0] / 2.0, 0.0, True),
            (leg_size[0] / 2.0, torso_size[1], False),
            (torso_size[0] - leg_size[0] / 2.0, torso_size[1], False),
        ]
        top_local = np.array(
            [leg_size[0] / 2.0, leg_size[1] / 2.0, leg_size[2]], dtype=np.float64
        )
        for leg_index, (corner_x, corner_y, is_front) in enumerate(corners):
            lateral = -1.0 if is_front else 1.0
            turn = (0.0, 1.0 if is_front else -1.0, 0.0)
            upper_quat = CreatureBuild._make_axis_turn((0.0, 1.0, 0.0), UPPER_ANGLE)
            hip_anchor = (
                torso_corner[0] + corner_x,
                torso_corner[1] + corner_y + lateral * UPPER_LATERAL,
                torso_corner[2] + torso_size[2] / 2.0,
            )
            upper_corner = np.array(hip_anchor) - CreatureBuild._turn_vector(
                top_local, upper_quat
            )
            upper = CreatureBuild._make_shelled_box(
                leg_cells,
                shell,
                CORE_ID,
                SKIN_ID,
                tuple(upper_corner),
                voxel_size,
                upper_quat,
            )
            knee_local = np.array(
                [leg_size[0] / 2.0, leg_size[1] / 2.0, 0.0], dtype=np.float64
            )
            knee_anchor = upper_corner + CreatureBuild._turn_vector(
                knee_local, upper_quat
            )
            lower_quat = CreatureBuild._make_axis_turn((0.0, 1.0, 0.0), LOWER_ANGLE)
            lower_corner = np.array(knee_anchor) - CreatureBuild._turn_vector(
                top_local, lower_quat
            )
            lower_corner[1] += lateral * (LOWER_LATERAL - UPPER_LATERAL)
            lower = CreatureBuild._make_shelled_box(
                leg_cells,
                shell,
                CORE_ID,
                SKIN_ID,
                tuple(lower_corner),
                voxel_size,
                lower_quat,
            )
            upper_sid = len(bodies)
            bodies.extend([upper, lower])
            constraints.append(
                CreatureBuild._make_hinge(
                    0, upper_sid, turn, hip_anchor, leg_index, HIP_MIN, HIP_MAX
                )
            )
            constraints.append(
                CreatureBuild._make_hinge(
                    upper_sid,
                    upper_sid + 1,
                    turn,
                    tuple(knee_anchor),
                    4 + leg_index,
                    KNEE_MIN,
                    KNEE_MAX,
                )
            )

    @staticmethod
    def _add_head(bodies: List[object], anchor, voxel_size: float):
        """Stand a short stub on the torso and cap it with the eye.

        The eye is a hollow ball: a white shell, a blue iris ring across
        the front of it, and a paler lens in the middle of that ring. The
        camera sits at the ball's own middle, so the only way light
        reaches it is through the lens, and the frame it gathers carries
        the aperture and the bend of that glass rather than a picture
        pasted over the eye.
        """
        stub_x, stub_y, stub_z = CreatureBuild._make_cells(STUB_SIZE, voxel_size)
        radius = max(2, int(round(EYE_RADIUS / voxel_size)))
        shell = max(1, int(round(EYE_SHELL / voxel_size)))
        size_x = max(stub_x, 2 * radius + 2)
        size_y = max(stub_y, 2 * radius + 2)
        size_z = stub_z + 2 * radius + 2
        materials = np.full((size_x, size_y, size_z), RS_NULL_INDEX, dtype=np.uint32)

        low_x = (size_x - stub_x) // 2
        low_y = (size_y - stub_y) // 2
        materials[low_x : low_x + stub_x, low_y : low_y + stub_y, :stub_z] = np.uint32(
            CORE_ID
        )
        # The ball sits a couple of voxels down the stub rather than on its
        # tip, so the two share cells and read as one welded head.
        middle = np.array(
            [size_x / 2.0, size_y / 2.0, stub_z + radius - EYE_SINK_CELLS],
            dtype=np.float64,
        )
        grid_x, grid_y, grid_z = np.meshgrid(
            np.arange(size_x) + 0.5,
            np.arange(size_y) + 0.5,
            np.arange(size_z) + 0.5,
            indexing="ij",
        )
        reach = np.sqrt(
            (grid_x - middle[0]) ** 2
            + (grid_y - middle[1]) ** 2
            + (grid_z - middle[2]) ** 2
        )
        is_wall = (reach <= radius) & (reach > radius - shell)
        # The angle off the way the eye looks tells the face apart: the
        # middle is carved to a pupil, the ring around it is the iris, and
        # everything behind that is the white of the ball.
        forward = np.divide(
            grid_x - middle[0], np.maximum(reach, 1e-6), dtype=np.float64
        )
        is_iris = is_wall & (forward >= math.cos(math.radians(IRIS_ANGLE_DEG)))
        is_pupil = is_wall & (forward >= math.cos(math.radians(PUPIL_ANGLE_DEG)))
        materials = np.where(is_wall, np.uint32(EYE_ID), materials)
        materials = np.where(is_iris, np.uint32(GLASS_ID), materials)
        materials = np.where(is_pupil, np.uint32(LENS_ID), materials)
        corner = (
            anchor[0] - size_x * voxel_size / 2.0,
            anchor[1] - size_y * voxel_size / 2.0,
            anchor[2],
        )
        bodies.append(
            rsc_entity.StructureVoxelBody.from_grid(
                materials,
                segment_grid=np.where(
                    materials != RS_NULL_INDEX, np.uint32(0), np.uint32(RS_NULL_INDEX)
                ),
                voxel_size=voxel_size,
                relative_origin_position=RVec3rf(corner),
            )
        )
        return (
            corner[0] + middle[0] * voxel_size,
            corner[1] + middle[1] * voxel_size,
            corner[2] + middle[2] * voxel_size,
        )

    @staticmethod
    def _make_cells(size, voxel_size: float):
        """Return how many voxels a size in meters spans, at least one."""
        return tuple(max(1, int(round(part / voxel_size))) for part in size)

    @staticmethod
    def _make_shelled_box(
        core_cells,
        shell: int,
        core_id: int,
        skin_id: int,
        corner,
        voxel_size: float,
        orientation=(0.0, 0.0, 0.0, 1.0),
    ):
        """Return a rigid core box, wrapped in a skin shell when asked for."""
        core_x, core_y, core_z = core_cells
        full = (core_x + 2 * shell, core_y + 2 * shell, core_z + 2 * shell)
        materials = np.full(full, np.uint32(skin_id), dtype=np.uint32)
        segments = np.ones(full, dtype=np.uint32)
        materials[
            shell : shell + core_x, shell : shell + core_y, shell : shell + core_z
        ] = np.uint32(core_id)
        segments[
            shell : shell + core_x, shell : shell + core_y, shell : shell + core_z
        ] = np.uint32(0)
        if shell == 0:
            segments[:] = np.uint32(0)
        offset = CreatureBuild._turn_vector(
            np.array([shell * voxel_size] * 3, dtype=np.float64), orientation
        )
        return rsc_entity.StructureVoxelBody.from_grid(
            materials,
            segment_grid=segments,
            voxel_size=voxel_size,
            relative_origin_position=RVec3rf(
                tuple(np.asarray(corner, dtype=np.float64) - offset)
            ),
            relative_orientation=orientation,
        )

    @staticmethod
    def _make_hinge(
        a_body_sid: int,
        b_body_sid: int,
        turn,
        anchor,
        signal_sid: int,
        angle_min: float,
        angle_max: float,
    ):
        """Return one motorized hinge between two bodies."""
        return rsc_entity.StructureVoxelConstraint(
            RSE_StructureVoxelConstraintType.RSE_STRUCTURE_VOXEL_HINGE_JOINT,
            a_body_sid=a_body_sid,
            a_segment_bid=0,
            b_body_sid=b_body_sid,
            b_segment_bid=0,
            relative_anchor=anchor,
            hinge_relative_axis=turn,
            hinge_min=angle_min,
            hinge_max=angle_max,
            hinge_max_torque=HINGE_TORQUE,
            hinge_signal_sid=signal_sid,
        )

    @staticmethod
    def _make_axis_turn(axis, angle: float):
        """Return the turn of an angle about an axis, as (x, y, z, w)."""
        axis = np.asarray(axis, dtype=np.float64)
        axis = axis / np.linalg.norm(axis)
        half = math.sin(angle / 2.0)
        return (
            float(axis[0] * half),
            float(axis[1] * half),
            float(axis[2] * half),
            float(math.cos(angle / 2.0)),
        )

    @staticmethod
    def _make_turn(turn_deg: float):
        """Return the turn about z of an angle in degrees."""
        turn = math.radians(turn_deg)
        return (0.0, 0.0, math.sin(turn * 0.5), math.cos(turn * 0.5))

    @staticmethod
    def _turn_vector(vector, turn):
        """Return a vector turned by a quaternion given as (x, y, z, w)."""
        vector = np.asarray(vector, dtype=np.float64)
        part = np.asarray(turn[:3], dtype=np.float64)
        return vector + 2.0 * np.cross(
            part, np.cross(part, vector) + float(turn[3]) * vector
        )
