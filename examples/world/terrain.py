# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The mountain valley terrain: four rings of voxels out to the world edge.

One resolution cannot carry twenty kilometers of landscape, so the terrain
stands as four square rings around the middle: fine voxels where a viewer
walks, coarser ones as the ground falls away toward the horizon. Every ring
reads the same field, so the surface is one landscape however it is cut,
and each ring keeps a little extra fill along its two edges so the step in
resolution cannot open a crack.

Every ring is one fixed structure, and all four ride one draft node: an
identity node carrying no rscs of its own comes back from the cache
already marked realized, and its children then never load their content.
The terrain never moves, never falls, and only its visible shell is
written.
"""

import math
from typing import List, Tuple

from rise_origin import create as cr
from rise_origin.create.modules.material.nature import mineral
from rise_origin.rsc import entity

from . import ground
from .terrain_chunk import TerrainChunkEmitter
from .terrain_field import TerrainField
from .terrain_material import TerrainMaterialTable

MODULE = "example.nature.terrain.mountain_valley"

# How many voxel columns one emitted patch spans per side. A patch is the
# working set of the build, so it stays small enough to hold in memory at
# every ring resolution.
CHUNK_CELL_NUM = 128

# Extra voxels of fill along the edge a finer ring takes over at; two of
# this ring's own voxels cover its own quantization step.
HOLE_SEAM_DEPTH = 2

# The deepest a cliff column ever fills, in voxels.
MAX_FILL_DEPTH = 64


class TerrainRingBuild:
    """Builds one ring of the terrain: patches in, one fixed structure out."""

    @staticmethod
    def make_ring(
        editor_access,
        field: TerrainField,
        *,
        name: str,
        voxel_size: float,
        half_size: float,
        hole_half_size: float,
        outer_voxel_size: float,
        shell_depth: int,
        soil_depth: int,
    ):
        """Return one ring's structure, its cover boxes, and its requires.

        The rings all ride one draft node rather than a node each: an
        identity node carrying no rscs of its own comes back from the
        cache already marked realized, and its children then never load.

        Args:
            editor_access: The build wall handed to the module body.
            field: The terrain field every patch is read from.
            name: The ring's draft and entity name.
            voxel_size: The ring's voxel edge length (unit: m).
            half_size: Half the ring's square, measured from the middle
                (unit: m).
            hole_half_size: Half the square a finer ring already covers
                (unit: m).
            outer_voxel_size: The voxel edge of the coarser ring outside
                this one, 0 for the outermost ring (unit: m).
            shell_depth: How many voxels a column keeps under its top.
            soil_depth: How many voxels of soil lie under the grass.
        """
        emitter = TerrainChunkEmitter(
            field,
            voxel_size=voxel_size,
            shell_depth=shell_depth,
            soil_depth=soil_depth,
            max_depth=MAX_FILL_DEPTH,
        )
        edge_seam_depth = (
            int(math.ceil(outer_voxel_size / voxel_size)) + 1
            if outer_voxel_size > 0.0
            else 0
        )
        # The engine refuses static matter past its own world range, and a
        # column sits on the far side of the line it is kept by, so the
        # outermost ring stops one voxel short of the ring's own square.
        keep_half_size = half_size - (voxel_size if outer_voxel_size <= 0.0 else 0.0)
        patch_size = CHUNK_CELL_NUM * voxel_size
        corners = TerrainRingBuild._make_corners(half_size, patch_size)
        bodies, boxes = [], []
        for corner_x in corners:
            for corner_y in corners:
                if TerrainRingBuild._check_inside_hole(
                    corner_x, corner_y, patch_size, hole_half_size
                ):
                    continue
                body = emitter.make_body(
                    corner_x,
                    corner_y,
                    CHUNK_CELL_NUM,
                    hole_half_size=hole_half_size,
                    ring_half_size=keep_half_size,
                    hole_seam_depth=HOLE_SEAM_DEPTH,
                    edge_seam_depth=edge_seam_depth,
                )
                if body is None:
                    continue
                bodies.append(body)
                boxes.append(TerrainRingBuild._make_box(body, voxel_size))
        editor_access.logger.info(
            "ring '%s' at %.3gm emitted %d patches, %d voxels",
            name,
            voxel_size,
            len(bodies),
            emitter.voxel_num,
        )
        if not bodies:
            return None, [], []
        structure = entity.StructureVoxel(
            name,
            material_references=list(TerrainMaterialTable.get_material_references()),
            material_optical_references=[
                list(references)
                for references in TerrainMaterialTable.get_optical_references()
            ],
            bodies=bodies,
            is_fixed=True,
        )
        return (
            structure,
            boxes,
            list(TerrainMaterialTable.make_requires([voxel_size])),
        )

    @staticmethod
    def make_ring_row(settings) -> Tuple[Tuple[str, float, float, float, float], ...]:
        """Return each ring as name, half size, hole, voxel, and outer voxel.

        Args:
            settings: The validated terrain settings.
        """
        half_sizes = (
            settings.detail_half_size,
            settings.near_half_size,
            settings.far_half_size,
            settings.size,
        )
        if list(half_sizes) != sorted(half_sizes):
            raise ValueError(
                "ring half sizes must grow outward, got "
                f"{tuple(float(size) for size in half_sizes)}"
            )
        voxel_sizes = (
            settings.detail_voxel_size,
            settings.near_voxel_size,
            settings.far_voxel_size,
            settings.edge_voxel_size,
        )
        names = ("detail", "near", "far", "edge")
        holes = (0.0,) + half_sizes[:-1]
        outer_voxel_sizes = voxel_sizes[1:] + (0.0,)
        return tuple(zip(names, half_sizes, holes, voxel_sizes, outer_voxel_sizes))

    @staticmethod
    def _make_corners(half_size: float, patch_size: float) -> List[float]:
        """Return the low corner of every patch column covering the ring."""
        corners = []
        corner = -half_size
        while corner < half_size:
            corners.append(corner)
            corner += patch_size
        return corners

    @staticmethod
    def _check_inside_hole(
        corner_x: float, corner_y: float, patch_size: float, hole_half_size: float
    ) -> bool:
        """Return whether a whole patch lies inside the ring's middle hole."""
        if hole_half_size <= 0.0:
            return False
        return (
            abs(corner_x) < hole_half_size
            and abs(corner_x + patch_size) <= hole_half_size
            and abs(corner_y) < hole_half_size
            and abs(corner_y + patch_size) <= hole_half_size
        )

    @staticmethod
    def _make_box(body: entity.StructureVoxelBody, voxel_size: float) -> cr.Box:
        """Return the cover box of one emitted patch."""
        origin = body.relative_origin_position
        low = (float(origin.x), float(origin.y), float(origin.z))
        high = (
            low[0] + int(body.x_voxels) * voxel_size,
            low[1] + int(body.y_voxels) * voxel_size,
            low[2] + int(body.z_voxels) * voxel_size,
        )
        return cr.Box(low, high, "static")


@cr.module(
    name=MODULE,
    version="1.0.0",
    settings=cr.settings(
        size=cr.Float(
            800.0,
            10000.0,
            default=10000.0,
            doc="Half the whole terrain's square, measured from the middle "
            "(unit: m).",
        ),
        height=cr.Float(
            100.0,
            1200.0,
            default=800.0,
            doc="The height of the highest ridge (unit: m).",
        ),
        terrace_step=cr.Float(
            1.0,
            24.0,
            default=6.0,
            doc="The height of one bench step the ground snaps onto (unit: m).",
        ),
        terrace_strength=cr.Float(
            0.0,
            1.0,
            default=0.55,
            doc="How far the ground snaps onto the bench steps, 0 smooth "
            "to 1 fully stepped.",
        ),
        snow_height=cr.Float(
            100.0, 1200.0, default=520.0, doc="The height snow starts at (unit: m)."
        ),
        rock_height=cr.Float(
            50.0,
            1000.0,
            default=330.0,
            doc="The height grass gives way to bare rock (unit: m).",
        ),
        water_height=cr.Float(
            -20.0, 60.0, default=5.0, doc="The still water level (unit: m)."
        ),
        valley_width=cr.Float(
            60.0,
            800.0,
            default=260.0,
            doc="Half the width of the flat valley floor (unit: m).",
        ),
        detail_half_size=cr.Float(
            100.0,
            2000.0,
            default=400.0,
            doc="Half the square the finest ring covers (unit: m).",
        ),
        near_half_size=cr.Float(
            200.0,
            4000.0,
            default=1200.0,
            doc="Half the square the second ring covers (unit: m).",
        ),
        far_half_size=cr.Float(
            400.0,
            8000.0,
            default=4000.0,
            doc="Half the square the third ring covers (unit: m).",
        ),
        detail_voxel_size=cr.VoxelSize(
            default="1m", min="20cm", max="2m", doc="The finest ring's voxel edge."
        ),
        near_voxel_size=cr.VoxelSize(
            default="2m", min="50cm", max="5m", doc="The second ring's voxel edge."
        ),
        far_voxel_size=cr.VoxelSize(
            default="5m", min="1m", max="10m", doc="The third ring's voxel edge."
        ),
        edge_voxel_size=cr.VoxelSize(
            default="20m", min="5m", max="50m", doc="The outermost ring's voxel edge."
        ),
        shell_depth=cr.Int(
            1, 8, default=2, doc="How many voxels a column keeps under its top."
        ),
        soil_depth=cr.Int(
            0, 4, default=2, doc="How many voxels of soil lie under the grass."
        ),
    ),
    dependencies=(f"{ground.MODULE}@^1", f"{mineral.MODULE}@^1"),
    tags=("nature", "terrain", "mountain", "valley", "voxel"),
)
def mountain_valley(editor_access, settings):
    """A voxel landscape of ridges, benched cliffs, and one winding valley.

    Layered noise sets where land rises, ridges cut the massif up to
    ``height``, and a valley winds through the middle at ``valley_width``.
    The height snaps partway onto ``terrace_step`` benches, which is what
    gives the cliffs their blocky steps. Rock strata band by height and
    show on every cut face; grass, bare rock above ``rock_height``, snow
    above ``snow_height``, and still water at ``water_height`` cover the
    top. Four rings carry the ground outward, from ``detail_voxel_size``
    inside ``detail_half_size`` to ``edge_voxel_size`` at ``size``.
    """
    field = TerrainField(
        seed=settings.seed,
        peak_height=settings.height,
        terrace_step=settings.terrace_step,
        terrace_strength=settings.terrace_strength,
        snow_height=settings.snow_height,
        rock_height=settings.rock_height,
        water_height=settings.water_height,
        valley_width=settings.valley_width,
    )
    structures, boxes, requires = [], [], []
    for ring in TerrainRingBuild.make_ring_row(settings):
        name, half_size, hole_half_size, voxel_size, outer_voxel_size = ring
        structure, ring_boxes, ring_requires = TerrainRingBuild.make_ring(
            editor_access,
            field,
            name=name,
            voxel_size=voxel_size,
            half_size=half_size,
            hole_half_size=hole_half_size,
            outer_voxel_size=outer_voxel_size,
            shell_depth=settings.shell_depth,
            soil_depth=settings.soil_depth,
        )
        if structure is None:
            continue
        structures.append(structure)
        boxes.extend(ring_boxes)
        requires.extend(ring_requires)
    return cr.Draft(
        editor_access,
        "mountain_valley",
        boxes=boxes,
        rscs=structures,
        requires=requires,
        is_fixed=True,
        tags=("terrain",),
    )
