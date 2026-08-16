# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The terrain field: what the ground does at any point of the world.

Everything the demo knows about its landscape is answered here. The shape
is layered noise: a warped low band sets where land rises at all, a ridged
band cuts the massif and its peaks, a fine band roughens the surface, and a
winding valley is carved back down through all of it. The height then
snaps partway onto a step ladder, which is what gives the world its benches
and block cliffs. The look follows the same field: strata bands run through
the rock by height, and the cover on top is snow, bare rock, shore soil, or
grass depending on how high and how steep the point is.

The field is pure and seeded, so the terrain module and the demo's own
scatter both read the same landscape without sharing any state.
"""

import math
from typing import Tuple

import numpy as np

from rise_origin import create as cr

from .terrain_material import TerrainMaterialTable

# Where the valley floor sits before any relief is added (unit: m).
FLOOR_HEIGHT = 8.0

# The low band deciding where land rises at all (unit: m).
LAND_CELL_SIZE = 7000.0
LAND_OCTAVE_NUM = 4

# The warp bending every later band off the grid, so ridges wander
# instead of running straight (unit: m).
WARP_CELL_SIZE = 2600.0
WARP_REACH = 640.0

# The ridged band cutting the massif (unit: m).
RIDGE_CELL_SIZE = 3400.0
RIDGE_OCTAVE_NUM = 6

# How hard the ridge is sharpened; above one, ridges thin and valleys widen.
RIDGE_SHARPNESS = 1.7

# The fine band roughening the surface (unit: m).
DETAIL_CELL_SIZE = 240.0
DETAIL_OCTAVE_NUM = 4
DETAIL_REACH = 11.0

# The finest band, the one the valley floor keeps when the carve has
# taken the mountains away (unit: m).
GRAIN_CELL_SIZE = 90.0
GRAIN_OCTAVE_NUM = 3
GRAIN_REACH = 2.6

# How much of the roughening band survives on the carved floor.
FLOOR_DETAIL_SHARE = 0.3

# The stream channel cut along the middle of the valley: how deep it
# runs and how wide it spreads (unit: m).
CHANNEL_DEPTH = 5.5
CHANNEL_WIDTH = 45.0

# The land band range mapped onto no mountains at all up to full height.
LAND_LOW = -0.20
LAND_HIGH = 0.50

# The valley winds along y as two waves; reach is the sideways swing and
# pace the length of one wave (unit: m).
VALLEY_FIRST_REACH = 380.0
VALLEY_FIRST_PACE = 2300.0
VALLEY_SECOND_REACH = 150.0
VALLEY_SECOND_PACE = 780.0

# The shoulder over which the valley floor climbs back into the walls
# (unit: m).
VALLEY_SHOULDER = 1150.0

# Strata band tops in height order, and the rock standing between them
# (unit: m). The last id carries everything above the last top.
BAND_TOPS = (34.0, 96.0, 168.0, 244.0, 330.0, 432.0, 560.0)
BAND_MATERIAL_IDS = (
    TerrainMaterialTable.GRANITE_ID,
    TerrainMaterialTable.SLATE_ID,
    TerrainMaterialTable.LIMESTONE_ID,
    TerrainMaterialTable.SANDSTONE_HARD_ID,
    TerrainMaterialTable.LIMESTONE_ID,
    TerrainMaterialTable.SANDSTONE_SOFT_ID,
    TerrainMaterialTable.SANDSTONE_HARD_ID,
    TerrainMaterialTable.GRANITE_ID,
)

# How far the strata wave off level, and over what length (unit: m).
BAND_WARP_REACH = 26.0
BAND_CELL_SIZE = 1400.0
BAND_OCTAVE_NUM = 3

# The gentle dip of the whole strata pile along x, in meters per meter.
BAND_DIP = 0.011

# A face steeper than this stays bare rock however low it lies (unit: deg).
ROCK_SLOPE_DEG = 34.0

# How wide a stride the cover grade is measured over, wide enough that a
# single bench riser does not read as a cliff (unit: m).
COVER_SLOPE_STRIDE = 9.0

# How far the snow and rock lines wave, and over what length (unit: m).
LINE_WAVE_REACH = 55.0
LINE_CELL_SIZE = 1900.0

# How wide a shade patch runs before the next tone takes over (unit: m).
SHADE_CELL_SIZE = 26.0
SHADE_OCTAVE_NUM = 2


class TerrainFieldNoise:
    """A seeded smooth noise band read over the plane."""

    def __init__(self, seed: int) -> None:
        """Hold the seed every lookup of this band hashes against.

        Args:
            seed: The band's own seed.
        """
        self.seed = int(seed) & 0xFFFFFFFF

    def get_value(self, x, y, cell_size: float) -> np.ndarray:
        """Return smooth gradient noise in -1 to 1 at the given points.

        Args:
            x: X of the points, in meters.
            y: Y of the points, in meters.
            cell_size: The length of one noise cell, in meters.
        """
        px = np.asarray(x, dtype=np.float64) / cell_size
        py = np.asarray(y, dtype=np.float64) / cell_size
        low_x = np.floor(px)
        low_y = np.floor(py)
        part_x = px - low_x
        part_y = py - low_y
        blend_x = TerrainFieldNoise._make_blend(part_x)
        blend_y = TerrainFieldNoise._make_blend(part_y)
        corners = []
        for step_x, step_y in ((0, 0), (1, 0), (0, 1), (1, 1)):
            angle = self._make_angle(low_x + step_x, low_y + step_y)
            corners.append(
                np.cos(angle) * (part_x - step_x) + np.sin(angle) * (part_y - step_y)
            )
        low = corners[0] + blend_x * (corners[1] - corners[0])
        high = corners[2] + blend_x * (corners[3] - corners[2])
        return (low + blend_y * (high - low)) * 1.4

    def get_fbm(self, x, y, cell_size: float, octave_num: int) -> np.ndarray:
        """Return stacked noise bands in about -1 to 1 at the given points.

        Args:
            x: X of the points, in meters.
            y: Y of the points, in meters.
            cell_size: The length of the first band's cell, in meters.
            octave_num: How many bands stack, each half as tall and twice
                as fine as the one before.
        """
        total = np.zeros(np.shape(np.asarray(x, dtype=np.float64)))
        weight = 1.0
        weight_sum = 0.0
        size = cell_size
        for _ in range(octave_num):
            total = total + weight * self.get_value(x, y, size)
            weight_sum += weight
            weight *= 0.5
            size *= 0.5
        return total / weight_sum

    def get_ridge(self, x, y, cell_size: float, octave_num: int) -> np.ndarray:
        """Return stacked ridge bands in 0 to 1 at the given points.

        Every band is folded at zero so its zero line becomes a crest,
        which is what turns smooth hills into a ridged massif.

        Args:
            x: X of the points, in meters.
            y: Y of the points, in meters.
            cell_size: The length of the first band's cell, in meters.
            octave_num: How many bands stack.
        """
        total = np.zeros(np.shape(np.asarray(x, dtype=np.float64)))
        weight = 1.0
        weight_sum = 0.0
        size = cell_size
        for _ in range(octave_num):
            fold = 1.0 - np.abs(np.clip(self.get_value(x, y, size), -1.0, 1.0))
            total = total + weight * fold * fold
            weight_sum += weight
            weight *= 0.5
            size *= 0.5
        return total / weight_sum

    def get_cell_jitter(self, cell_x, cell_y, cell_z) -> np.ndarray:
        """Return a steady per-cell draw in 0 to 1 for whole-number cells.

        Args:
            cell_x: X cell index of the points.
            cell_y: Y cell index of the points.
            cell_z: Z cell index of the points.
        """
        first = TerrainFieldNoise._make_hash(cell_x, cell_y, np.uint32(self.seed))
        second = TerrainFieldNoise._make_hash(
            np.asarray(cell_z, dtype=np.int64),
            first.astype(np.int64),
            np.uint32(0x9E37),
        )
        return second.astype(np.float64) / float(0xFFFFFFFF)

    def _make_angle(self, cell_x, cell_y) -> np.ndarray:
        """Return the gradient angle of the noise cell corners."""
        value = TerrainFieldNoise._make_hash(
            cell_x.astype(np.int64), cell_y.astype(np.int64), np.uint32(self.seed)
        )
        return value.astype(np.float64) * (2.0 * math.pi / float(1 << 32))

    @staticmethod
    def _make_hash(first, second, seed: np.uint32) -> np.ndarray:
        """Return a scrambled unsigned draw from two whole numbers."""
        value = np.asarray(first, dtype=np.int64).astype(np.uint32) * np.uint32(
            0x27D4EB2D
        )
        value = value ^ (
            np.asarray(second, dtype=np.int64).astype(np.uint32) * np.uint32(0x165667B1)
        )
        value = value ^ seed
        value = value ^ (value >> np.uint32(15))
        value = value * np.uint32(0x2C1B3C6D)
        value = value ^ (value >> np.uint32(12))
        value = value * np.uint32(0x297A2D39)
        return value ^ (value >> np.uint32(15))

    @staticmethod
    def _make_blend(part: np.ndarray) -> np.ndarray:
        """Return the smooth blend weight of a within-cell part."""
        return part * part * part * (part * (part * 6.0 - 15.0) + 10.0)


class TerrainField:
    """The landscape: its height, its cover, and the rock under the cover."""

    def __init__(
        self,
        *,
        seed: int,
        peak_height: float,
        terrace_step: float,
        terrace_strength: float,
        snow_height: float,
        rock_height: float,
        water_height: float,
        valley_width: float,
    ) -> None:
        """Hold the dials and the seeded noise bands the landscape reads.

        Args:
            seed: The seed every noise band splits from.
            peak_height: The height of the highest ridge (unit: m).
            terrace_step: The height of one bench step (unit: m).
            terrace_strength: How far the height snaps onto the step
                ladder, 0 smooth to 1 fully stepped.
            snow_height: The height snow starts at (unit: m).
            rock_height: The height grass gives way to bare rock
                (unit: m).
            water_height: The still water level in the valley (unit: m).
            valley_width: The half width of the flat valley floor
                (unit: m).
        """
        self.peak_height = float(peak_height)
        self.terrace_step = float(terrace_step)
        self.terrace_strength = float(terrace_strength)
        self.snow_height = float(snow_height)
        self.rock_height = float(rock_height)
        self.water_height = float(water_height)
        self.valley_width = float(valley_width)

        rng = cr.Rng(int(seed))
        self._land_noise = TerrainFieldNoise(rng.split("land").get_seed_value())
        self._warp_x_noise = TerrainFieldNoise(rng.split("warp_x").get_seed_value())
        self._warp_y_noise = TerrainFieldNoise(rng.split("warp_y").get_seed_value())
        self._ridge_noise = TerrainFieldNoise(rng.split("ridge").get_seed_value())
        self._detail_noise = TerrainFieldNoise(rng.split("detail").get_seed_value())
        self._grain_noise = TerrainFieldNoise(rng.split("grain").get_seed_value())
        self._band_noise = TerrainFieldNoise(rng.split("band").get_seed_value())
        self._line_noise = TerrainFieldNoise(rng.split("line").get_seed_value())
        self._shade_noise = TerrainFieldNoise(rng.split("shade").get_seed_value())
        self._shade_starts, self._shade_lengths = TerrainField._make_shade_runs()

    def get_height(self, x, y) -> np.ndarray:
        """Return the ground height at the given points (unit: m).

        Args:
            x: X of the points, in meters.
            y: Y of the points, in meters.
        """
        x = np.asarray(x, dtype=np.float64)
        y = np.asarray(y, dtype=np.float64)
        warp_x = x + WARP_REACH * self._warp_x_noise.get_fbm(x, y, WARP_CELL_SIZE, 2)
        warp_y = y + WARP_REACH * self._warp_y_noise.get_fbm(x, y, WARP_CELL_SIZE, 2)
        land = self._land_noise.get_fbm(warp_x, warp_y, LAND_CELL_SIZE, LAND_OCTAVE_NUM)
        mask = TerrainField._make_ramp(land, LAND_LOW, LAND_HIGH)
        ridge = self._ridge_noise.get_ridge(
            warp_x, warp_y, RIDGE_CELL_SIZE, RIDGE_OCTAVE_NUM
        )
        relief = np.power(ridge, RIDGE_SHARPNESS) * mask * self.peak_height
        detail = DETAIL_REACH * self._detail_noise.get_fbm(
            x, y, DETAIL_CELL_SIZE, DETAIL_OCTAVE_NUM
        )
        grain = GRAIN_REACH * self._grain_noise.get_fbm(
            x, y, GRAIN_CELL_SIZE, GRAIN_OCTAVE_NUM
        )
        gap = np.abs(x - self.get_valley_center_x(y))
        carve = TerrainField._make_ramp(
            gap, self.valley_width, self.valley_width + VALLEY_SHOULDER
        )
        channel = CHANNEL_DEPTH * (
            1.0 - TerrainField._make_ramp(gap, 0.0, CHANNEL_WIDTH)
        )
        floor_share = FLOOR_DETAIL_SHARE + (1.0 - FLOOR_DETAIL_SHARE) * carve
        rise = relief * carve + detail * floor_share
        return FLOOR_HEIGHT + self._make_terraced(rise) + grain - channel

    def get_valley_center_x(self, y) -> np.ndarray:
        """Return the x the valley runs through at the given y (unit: m).

        Args:
            y: Y of the points, in meters.
        """
        y = np.asarray(y, dtype=np.float64)
        return VALLEY_FIRST_REACH * np.sin(
            y / VALLEY_FIRST_PACE
        ) + VALLEY_SECOND_REACH * np.sin(y / VALLEY_SECOND_PACE + 1.3)

    def get_ground_slope_deg(self, x, y) -> np.ndarray:
        """Return the grade the ground cover follows (unit: deg).

        Measured over a stride wide enough to step over the bench ladder,
        so a one voxel riser does not read as a cliff and paint a contour
        line of bare rock across a meadow.

        Args:
            x: X of the points, in meters.
            y: Y of the points, in meters.
        """
        return self.get_slope_deg(x, y, COVER_SLOPE_STRIDE)

    def get_slope_deg(self, x, y, step: float = 2.0) -> np.ndarray:
        """Return the ground grade at the given points (unit: deg).

        Args:
            x: X of the points, in meters.
            y: Y of the points, in meters.
            step: The spacing the grade is measured over, in meters.
        """
        x = np.asarray(x, dtype=np.float64)
        y = np.asarray(y, dtype=np.float64)
        fall_x = (self.get_height(x + step, y) - self.get_height(x - step, y)) / (
            2.0 * step
        )
        fall_y = (self.get_height(x, y + step) - self.get_height(x, y - step)) / (
            2.0 * step
        )
        return np.degrees(np.arctan(np.hypot(fall_x, fall_y)))

    def get_surface_material_id(self, x, y, height, slope_deg) -> np.ndarray:
        """Return the material id of the top voxel at the given points.

        Args:
            x: X of the points, in meters.
            y: Y of the points, in meters.
            height: The ground height at the points, in meters.
            slope_deg: The ground grade at the points, in degrees.
        """
        height = np.asarray(height, dtype=np.float64)
        wave = LINE_WAVE_REACH * self._line_noise.get_fbm(x, y, LINE_CELL_SIZE, 2)
        rock = self.get_strata_material_id(x, y, height)
        cover = np.where(
            height < self.water_height + 1.0,
            np.uint32(TerrainMaterialTable.SOIL_ID),
            np.uint32(TerrainMaterialTable.GRASS_ID),
        )
        cover = np.where(height > self.rock_height + wave, rock, cover)
        cover = np.where(
            height > self.snow_height + wave,
            np.uint32(TerrainMaterialTable.SNOW_ID),
            cover,
        )
        return np.where(np.asarray(slope_deg) > ROCK_SLOPE_DEG, rock, cover).astype(
            np.uint32
        )

    def get_strata_material_id(self, x, y, z) -> np.ndarray:
        """Return the rock material id of the strata at the given points.

        Args:
            x: X of the points, in meters.
            y: Y of the points, in meters.
            z: Z of the points, in meters.
        """
        level = np.asarray(z, dtype=np.float64) + self.get_strata_offset(x, y)
        return self.get_strata_material_id_at(level)

    def get_strata_offset(self, x, y) -> np.ndarray:
        """Return how far the strata pile shifts under a column (unit: m).

        The shift depends on the column alone, so a voxel stack reads its
        bands by adding this once instead of sampling noise per voxel.

        Args:
            x: X of the columns, in meters.
            y: Y of the columns, in meters.
        """
        x = np.asarray(x, dtype=np.float64)
        return (
            BAND_WARP_REACH
            * self._band_noise.get_fbm(x, y, BAND_CELL_SIZE, BAND_OCTAVE_NUM)
            + BAND_DIP * x
        )

    def get_strata_material_id_at(self, level) -> np.ndarray:
        """Return the rock material id standing at an already shifted level.

        Args:
            level: The band level of the points, in meters.
        """
        band = np.searchsorted(np.asarray(BAND_TOPS), np.asarray(level))
        return np.asarray(BAND_MATERIAL_IDS, dtype=np.uint32)[band]

    def get_shade_mid(self, material_id, x, y, z) -> np.ndarray:
        """Return the optical look a voxel takes inside its material's run.

        The look drifts over a patch band and dithers one step per voxel,
        so a slope shades over itself instead of reading as one flat tone.

        Args:
            material_id: The material id of the voxels.
            x: X of the voxels, in meters.
            y: Y of the voxels, in meters.
            z: Z of the voxels, in meters.
        """
        material_id = np.asarray(material_id, dtype=np.int64)
        patch = self._shade_noise.get_fbm(
            np.asarray(x, dtype=np.float64) + 0.7 * np.asarray(z, dtype=np.float64),
            np.asarray(y, dtype=np.float64) - 0.5 * np.asarray(z, dtype=np.float64),
            SHADE_CELL_SIZE,
            SHADE_OCTAVE_NUM,
        )
        jitter = self._shade_noise.get_cell_jitter(
            np.round(np.asarray(x, dtype=np.float64)),
            np.round(np.asarray(y, dtype=np.float64)),
            np.round(np.asarray(z, dtype=np.float64)),
        )
        length = self._shade_lengths[material_id]
        reach = (0.5 + 0.5 * np.clip(patch, -1.0, 1.0)) * length + (jitter - 0.5)
        index = np.clip(np.floor(reach), 0.0, length - 1.0)
        return (self._shade_starts[material_id] + index).astype(np.uint32)

    def _make_terraced(self, rise: np.ndarray) -> np.ndarray:
        """Return the rise pulled partway onto the bench step ladder.

        Only the rise above the valley floor benches. The floor's own
        grain stays smooth, so the meadow does not read as a stack of
        shelves while every hillside still steps.
        """
        stepped = np.round(rise / self.terrace_step) * self.terrace_step
        return rise + (stepped - rise) * self.terrace_strength

    @staticmethod
    def _make_ramp(value, low: float, high: float) -> np.ndarray:
        """Return a smooth 0 to 1 ramp of a value between two edges."""
        part = np.clip(
            (np.asarray(value, dtype=np.float64) - low) / (high - low), 0.0, 1.0
        )
        return part * part * (3.0 - 2.0 * part)

    @staticmethod
    def _make_shade_runs() -> Tuple[np.ndarray, np.ndarray]:
        """Return the first look and the look count of every material id."""
        starts, lengths = [], []
        for mids in TerrainMaterialTable.SHADE_MIDS:
            if tuple(mids) != tuple(range(min(mids), min(mids) + len(mids))):
                raise ValueError(f"shade run {mids} is not one unbroken run")
            starts.append(min(mids))
            lengths.append(len(mids))
        return (
            np.asarray(starts, dtype=np.int64),
            np.asarray(lengths, dtype=np.float64),
        )
