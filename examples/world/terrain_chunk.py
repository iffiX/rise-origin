# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The chunk emitter: one square patch of the field, one voxel body.

A column is not filled to the bottom of the world. It keeps a thin shell
under its own top and, where a neighbour column drops away, it keeps
enough more to close the cliff face it just made. That is what lets a
twenty kilometer landscape stand as voxels at all: the mountains are
hollow, and only what a viewer could ever see is written.

The patch also carries the cover the field asked for, the soil under it,
the strata under that, and one water slab wherever the ground lies under
the water level.
"""

from typing import Optional

import numpy as np

from rise_origin import RS_NULL_INDEX, RVec3rf
from rise_origin.rsc import entity

from .terrain_field import TerrainField
from .terrain_material import TerrainMaterialTable

# How many voxels the still water slab keeps under its surface.
WATER_SLAB_DEPTH = 2


class TerrainChunkEmitter:
    """Emits voxel bodies for square patches of one terrain field."""

    def __init__(
        self,
        field: TerrainField,
        *,
        voxel_size: float,
        shell_depth: int,
        soil_depth: int,
        max_depth: int,
    ) -> None:
        """Hold the field and the fill rules every patch is written with.

        Args:
            field: The terrain field the patches are read from.
            voxel_size: The voxel edge length of this patch set (unit: m).
            shell_depth: How many voxels a column keeps under its top.
            soil_depth: How many voxels of soil lie under the grass.
            max_depth: The deepest a cliff column ever fills, in voxels.
        """
        self.field = field
        self.voxel_size = float(voxel_size)
        self.shell_depth = int(shell_depth)
        self.soil_depth = int(soil_depth)
        self.max_depth = int(max_depth)
        self.voxel_num = 0

    def make_body(
        self,
        min_x: float,
        min_y: float,
        cell_num: int,
        *,
        hole_half_size: float = 0.0,
        ring_half_size: float = 0.0,
        hole_seam_depth: int = 0,
        edge_seam_depth: int = 0,
    ) -> Optional[entity.StructureVoxelBody]:
        """Return the body of one square patch, or None when it holds nothing.

        Args:
            min_x: X of the patch's low corner, in meters.
            min_y: Y of the patch's low corner, in meters.
            cell_num: How many voxel columns the patch spans per side.
            hole_half_size: Half size of the middle square a finer ring
                already covers; columns inside it are skipped (unit: m).
            ring_half_size: Half size of the ring's own square; columns
                outside it are skipped (unit: m).
            hole_seam_depth: Extra voxels of fill along the hole's edge,
                where the finer ring inside takes over.
            edge_seam_depth: Extra voxels of fill along the ring's outer
                edge, where the coarser ring outside takes over.
        """
        size = self.voxel_size
        border = np.arange(-1, cell_num + 1) + 0.5
        grid_x, grid_y = np.meshgrid(
            min_x + border * size, min_y + border * size, indexing="ij"
        )
        heights = self.field.get_height(grid_x, grid_y)
        tops = np.floor(heights / size).astype(np.int64)
        top = tops[1:-1, 1:-1]
        low_neighbour = np.minimum.reduce(
            [tops[:-2, 1:-1], tops[2:, 1:-1], tops[1:-1, :-2], tops[1:-1, 2:]]
        )
        point_x = grid_x[1:-1, 1:-1]
        point_y = grid_y[1:-1, 1:-1]
        is_kept = self._make_kept(point_x, point_y, hole_half_size, ring_half_size)
        if not is_kept.any():
            return None

        depth = np.clip(
            np.maximum(self.shell_depth, top - low_neighbour + 1)
            + self._make_seam_extra(
                point_x,
                point_y,
                hole_half_size,
                ring_half_size,
                hole_seam_depth,
                edge_seam_depth,
            ),
            self.shell_depth,
            self.max_depth,
        )
        water_top = int(np.floor(self.field.water_height / size))
        is_sunk = is_kept & (top < water_top - 1)
        z_low = int((top - depth + 1)[is_kept].min())
        z_high = int(top[is_kept].max())
        if is_sunk.any():
            z_high = max(z_high, water_top)
        level = np.arange(z_low, z_high + 1)

        fall = top[:, :, None] - level[None, None, :]
        is_ground = is_kept[:, :, None] & (fall >= 0) & (fall < depth[:, :, None])
        is_water = (
            is_sunk[:, :, None]
            & (level[None, None, :] <= water_top)
            & (level[None, None, :] > water_top - WATER_SLAB_DEPTH)
            & (fall < 0)
        )
        material_grid = np.full(is_ground.shape, RS_NULL_INDEX, dtype=np.uint32)
        optical_grid = np.zeros(is_ground.shape, dtype=np.uint32)
        surface = self.field.get_surface_material_id(
            point_x,
            point_y,
            heights[1:-1, 1:-1],
            self.field.get_ground_slope_deg(point_x, point_y),
        )
        self._write_ground(
            material_grid,
            optical_grid,
            is_ground,
            top,
            point_x,
            point_y,
            surface,
            z_low,
        )
        self._write_water(
            material_grid, optical_grid, is_water, point_x, point_y, z_low
        )

        filled_num = int((material_grid != RS_NULL_INDEX).sum())
        if filled_num == 0:
            return None
        self.voxel_num += filled_num
        return entity.StructureVoxelBody.from_grid(
            material_grid,
            material_optical_reference_mid_grid=optical_grid,
            voxel_size=size,
            relative_origin_position=RVec3rf((min_x, min_y, z_low * size)),
        )

    def _write_ground(
        self,
        material_grid,
        optical_grid,
        is_ground,
        top,
        point_x,
        point_y,
        surface,
        z_low,
    ) -> None:
        """Write the cover, the soil, and the strata into the ground cells."""
        cell_x, cell_y, cell_z = np.nonzero(is_ground)
        if cell_x.size == 0:
            return
        world_x = point_x[cell_x, cell_y]
        world_y = point_y[cell_x, cell_y]
        world_z = (z_low + cell_z + 0.5) * self.voxel_size
        fall = top[cell_x, cell_y] - (z_low + cell_z)
        cover = surface[cell_x, cell_y]
        strata = self.field.get_strata_material_id_at(
            world_z + self.field.get_strata_offset(world_x, world_y)
        )
        is_soft = (cover == TerrainMaterialTable.GRASS_ID) | (
            cover == TerrainMaterialTable.SOIL_ID
        )
        under = np.where(
            is_soft & (fall <= self.soil_depth),
            np.uint32(TerrainMaterialTable.SOIL_ID),
            strata,
        )
        material = np.where(fall == 0, cover, under).astype(np.uint32)
        material_grid[cell_x, cell_y, cell_z] = material
        optical_grid[cell_x, cell_y, cell_z] = self.field.get_shade_mid(
            material, world_x, world_y, world_z
        )

    def _write_water(
        self, material_grid, optical_grid, is_water, point_x, point_y, z_low
    ) -> None:
        """Write the still water slab into the sunken cells."""
        cell_x, cell_y, cell_z = np.nonzero(is_water)
        if cell_x.size == 0:
            return
        world_x = point_x[cell_x, cell_y]
        world_y = point_y[cell_x, cell_y]
        world_z = (z_low + cell_z + 0.5) * self.voxel_size
        water = np.full(cell_x.shape, TerrainMaterialTable.WATER_ID, dtype=np.uint32)
        material_grid[cell_x, cell_y, cell_z] = water
        optical_grid[cell_x, cell_y, cell_z] = self.field.get_shade_mid(
            water, world_x, world_y, world_z
        )

    @staticmethod
    def _make_kept(point_x, point_y, hole_half_size: float, ring_half_size: float):
        """Return which columns of the patch this ring is the one to write."""
        reach = np.maximum(np.abs(point_x), np.abs(point_y))
        is_kept = reach <= ring_half_size
        if hole_half_size > 0.0:
            is_kept = is_kept & (reach > hole_half_size)
        return is_kept

    def _make_seam_extra(
        self,
        point_x,
        point_y,
        hole_half_size: float,
        ring_half_size: float,
        hole_seam_depth: int,
        edge_seam_depth: int,
    ) -> np.ndarray:
        """Return the extra fill depth of the columns along the ring edges."""
        extra = np.zeros(point_x.shape, dtype=np.int64)
        band = 2.0 * self.voxel_size
        reach = np.maximum(np.abs(point_x), np.abs(point_y))
        if edge_seam_depth > 0:
            extra = np.where(reach > ring_half_size - band, edge_seam_depth, extra)
        if hole_seam_depth > 0 and hole_half_size > 0.0:
            extra = np.where(
                reach < hole_half_size + band,
                np.maximum(extra, hole_seam_depth),
                extra,
            )
        return extra.astype(np.int64)
