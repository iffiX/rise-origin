# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The terrain's material table: ids in, world material wiring out.

A terrain voxel carries a small id, from the grass on top down to the
granite at the bottom of the strata. This table is the one place that
knows what those ids mean in world terms: which module releases the
material, which optical looks it owns, and which slice of that look run
a terrain voxel dithers over. The ground cover comes from the demo's own
ground package, the rock from the first-party mineral package.
"""

from typing import Sequence, Tuple

from rise_origin import create as cr
from rise_origin.create.modules.material.nature import mineral

from . import ground


class TerrainMaterialTable:
    """The terrain material ids and the world wiring behind each one."""

    GRASS_ID = 0
    SOIL_ID = 1
    SNOW_ID = 2
    WATER_ID = 3
    GRANITE_ID = 4
    SLATE_ID = 5
    LIMESTONE_ID = 6
    SANDSTONE_HARD_ID = 7
    SANDSTONE_SOFT_ID = 8

    # The rock ids in strata order, deepest first; the field bands over them.
    ROCK_IDS = (
        GRANITE_ID,
        SLATE_ID,
        LIMESTONE_ID,
        SANDSTONE_HARD_ID,
        SANDSTONE_SOFT_ID,
    )

    # Material name per id, in id order.
    NAMES = (
        "grass",
        "soil",
        "snow",
        "water",
        "granite",
        "slate",
        "limestone",
        "sandstone_hard",
        "sandstone_soft",
    )

    # Releasing module per id, in id order.
    MODULES = (
        ground.MODULE,
        ground.MODULE,
        ground.MODULE,
        ground.MODULE,
        mineral.MODULE,
        mineral.MODULE,
        mineral.MODULE,
        mineral.MODULE,
        mineral.MODULE,
    )

    # The optical looks a voxel of each id dithers over, in id order. Rock
    # takes one tone family out of its mineral run, so a band reads as one
    # stone shading over itself rather than the mineral's whole palette.
    SHADE_MIDS = (
        ground.GRASS_MIDS,
        ground.SOIL_MIDS,
        ground.SNOW_MIDS,
        ground.WATER_MIDS,
        mineral.GRANITE_PLAGIOCLASE_MIDS + mineral.GRANITE_ORTHOCLASE_MIDS,
        mineral.SLATE_FAMILY_MIDS[0],
        mineral.LIMESTONE_BODY_MIDS,
        mineral.SANDSTONE_HARD_TONE_MIDS[1],
        mineral.SANDSTONE_SOFT_TONE_MIDS[2],
    )

    @staticmethod
    def get_material_references() -> Tuple[str, ...]:
        """Return the world material reference per id, in id order."""
        return tuple(
            f"{module}:{name}"
            for module, name in zip(
                TerrainMaterialTable.MODULES, TerrainMaterialTable.NAMES
            )
        )

    @staticmethod
    def get_optical_references() -> Tuple[Tuple[str, ...], ...]:
        """Return the optical look list per id, in id order."""
        references = []
        for identifier, name in enumerate(TerrainMaterialTable.NAMES):
            table = (
                ground.OPTICAL_REFERENCES_BY_NAME
                if TerrainMaterialTable.MODULES[identifier] == ground.MODULE
                else TerrainMaterialTable._MINERAL_OPTICAL_REFERENCES
            )
            references.append(tuple(table[name]))
        return tuple(references)

    @staticmethod
    def make_requires(voxel_sizes: Sequence[float]) -> Tuple[cr.MaterialRequire, ...]:
        """Return the material requires covering every id at every size.

        Args:
            voxel_sizes: The voxel edge lengths the terrain is authored at.
        """
        sizes = tuple(float(size) for size in voxel_sizes)
        return tuple(
            cr.MaterialRequire(f"{module}@^1", name, sizes)
            for module, name in zip(
                TerrainMaterialTable.MODULES, TerrainMaterialTable.NAMES
            )
        )

    _MINERAL_OPTICAL_REFERENCES = {
        "granite": mineral.GRANITE_OPTICAL_REFERENCES,
        "slate": mineral.SLATE_OPTICAL_REFERENCES,
        "limestone": mineral.LIMESTONE_OPTICAL_REFERENCES,
        "sandstone_hard": mineral.SANDSTONE_HARD_OPTICAL_REFERENCES,
        "sandstone_soft": mineral.SANDSTONE_SOFT_OPTICAL_REFERENCES,
    }
