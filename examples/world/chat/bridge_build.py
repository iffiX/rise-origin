# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The bridge: a span standing on piers that reach the ground.

The span is one voxel body: a pier at each end, one halfway along if it is
asked for, a column under every pier that runs down to whatever height the
ground is at that spot, and the deck between them, quartered so its length
reads from a distance.

All of it is fixed matter, so the span stands where it is put and costs
the world nothing to run. Sizes are in meters and the body is written at
one voxel edge, ten centimeters by default.
"""

import math
from typing import Dict, List, Sequence, Tuple

import numpy as np

from rise_origin import RS_NULL_INDEX, RQuat3rf, RVec3rf
from rise_origin.rsc import entity as rsc_entity
from rise_origin.rsc import essence as rsc_essence
from rise_origin.rsc import resource as rsc_resource

# The materials the span is written from; a voxel's id indexes this row.
PIER_MATERIAL = "chat.pier"
DECK_MATERIALS = ("chat.deck0", "chat.deck1", "chat.deck2", "chat.deck3")
MATERIAL_REFERENCES = (PIER_MATERIAL,) + DECK_MATERIALS

# The pier: stone gray.
PIER_ALBEDO = (0.20, 0.21, 0.23)

# The four deck quarters, so its length reads from a distance.
DECK_ALBEDOS = (
    (0.14, 0.42, 0.55),
    (0.10, 0.33, 0.47),
    (0.52, 0.40, 0.12),
    (0.58, 0.28, 0.08),
)

# How far the pier columns sink into the ground so they meet it cleanly,
# and the deepest a column ever runs (unit: m).
PIER_SINK = 1.2
PIER_MAX_DROP = 60.0


class BridgeBuild:
    """Writes one span and the materials it is made of."""

    @staticmethod
    def make_material_rscs() -> List[object]:
        """Return the pier and deck materials, looks first."""
        rscs: List[object] = [
            rsc_resource.TextureConstant(f"{PIER_MATERIAL}#albedo", value=PIER_ALBEDO),
            rsc_essence.Material(PIER_MATERIAL),
            rsc_essence.MaterialPhysicalPropertyFixed(
                f"{PIER_MATERIAL}#fixed", material_reference=PIER_MATERIAL
            ),
            rsc_essence.MaterialOpticalPropertySimpleMicrofacet(
                f"{PIER_MATERIAL}#optic",
                material_reference=PIER_MATERIAL,
                albedo_texture_reference=f"{PIER_MATERIAL}#albedo",
            ),
        ]
        for material, albedo in zip(DECK_MATERIALS, DECK_ALBEDOS):
            rscs.extend(
                [
                    rsc_resource.TextureConstant(f"{material}#albedo", value=albedo),
                    rsc_essence.Material(material),
                    rsc_essence.MaterialPhysicalPropertyFixed(
                        f"{material}#fixed", material_reference=material
                    ),
                    rsc_essence.MaterialOpticalPropertySimpleMicrofacet(
                        f"{material}#optic",
                        material_reference=material,
                        albedo_texture_reference=f"{material}#albedo",
                    ),
                ]
            )
        return rscs

    @staticmethod
    def make_structure(
        field,
        *,
        name: str,
        middle: Sequence[float],
        span: float = 12.0,
        width: float = 2.0,
        thickness: float = 0.4,
        pier_length: float = 1.6,
        turn_deg: float = 0.0,
        voxel_size: float = 0.10,
        is_middle_pier: bool = True,
    ) -> Tuple[object, Dict]:
        """Return the span standing at a point, and a note about its shape.

        The deck's top face sits at the middle's height. Each pier stands
        along the span with a column under it long enough to reach the
        ground the field reports there, so the span meets the ground
        however uneven it is.

        Args:
            field: The terrain field the ground heights are read from.
            name: The structure's name in the world.
            middle: Where the deck's top face is centered, in meters.
            span: The deck's length, in meters.
            width: The deck's width, in meters.
            thickness: The deck's thickness, in meters.
            pier_length: How much of each end is pier rather than deck,
                in meters.
            turn_deg: Which way the span runs, in degrees about z.
            voxel_size: The voxel edge the body is written at, in meters.
            is_middle_pier: Whether a third pier stands halfway along.
        """
        deck_cells = max(8, int(round(span / voxel_size)))
        width_cells = max(4, int(round(width / voxel_size)))
        thick_cells = max(2, int(round(thickness / voxel_size)))
        pier_cells = max(2, int(round(pier_length / voxel_size)))
        turn = math.radians(turn_deg)

        alongs = [-(span - pier_length) * 0.5, (span - pier_length) * 0.5]
        if is_middle_pier:
            alongs.insert(1, 0.0)
        ends = []
        for along in alongs:
            point_x = middle[0] + along * math.cos(turn)
            point_y = middle[1] + along * math.sin(turn)
            ends.append(
                float(field.get_height(np.array([point_x]), np.array([point_y]))[0])
            )
        deck_top = float(middle[2])
        drop = min(PIER_MAX_DROP, max(0.4, deck_top - min(ends) + PIER_SINK))
        drop_cells = max(1, int(round(drop / voxel_size)))

        height_cells = thick_cells + drop_cells
        materials = np.full(
            (deck_cells, width_cells, height_cells), RS_NULL_INDEX, dtype=np.uint32
        )
        deck_low = height_cells - thick_cells
        quarter = max(1, deck_cells // len(DECK_MATERIALS))
        for cell in range(deck_cells):
            part = min(len(DECK_MATERIALS) - 1, cell // quarter)
            materials[cell, :, deck_low:] = np.uint32(1 + part)
        # Each pier owns its stretch of the deck and the column under it,
        # which runs down to a little below the ground the field reports
        # there.
        for along, ground in zip(alongs, ends):
            bottom = int(
                math.floor(height_cells - (deck_top - ground + PIER_SINK) / voxel_size)
            )
            bottom = max(0, min(bottom, deck_low))
            start = int(round((along + span * 0.5) / voxel_size - pier_cells * 0.5))
            start = max(0, min(start, deck_cells - pier_cells))
            materials[start : start + pier_cells, :, bottom:height_cells] = np.uint32(0)

        # Every material region stands as its own segment, so the segment
        # id simply tracks the material id.
        segments = materials.copy()
        body = rsc_entity.StructureVoxelBody.from_grid(
            materials,
            segment_grid=segments,
            voxel_size=voxel_size,
            relative_origin_position=RVec3rf(
                (
                    -deck_cells * voxel_size * 0.5,
                    -width_cells * voxel_size * 0.5,
                    -height_cells * voxel_size,
                )
            ),
        )
        structure = rsc_entity.StructureVoxel(
            name,
            origin_position=RVec3rf(tuple(float(part) for part in middle)),
            orientation=RQuat3rf(
                (0.0, 0.0, math.sin(turn * 0.5), math.cos(turn * 0.5))
            ),
            material_references=list(MATERIAL_REFERENCES),
            is_fixed=True,
            bodies=[body],
        )
        note = {
            "span": deck_cells * voxel_size,
            "bay": (span - pier_length * len(alongs)) / (len(alongs) - 1),
            "width": width_cells * voxel_size,
            "thickness": thick_cells * voxel_size,
            "drop": drop_cells * voxel_size,
            "voxel_num": int((materials != RS_NULL_INDEX).sum()),
            "ground": (round(ends[0], 1), round(ends[1], 1)),
        }
        return structure, note
