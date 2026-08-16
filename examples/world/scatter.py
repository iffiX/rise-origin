# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The scatter: where a thing stands on the terrain.

Everything the demo plants is placed against the same field the terrain
was cut from, so a tree meets the ground it grows out of even though the
two were built apart. A stand is a ring band around the viewpoint: near
bands take few big things at fine voxels, far bands take many coarse ones,
and the apparent thickness of the world stays even as it recedes.

Two ways to fill a band: groves, which draw a handful of middles and cluster
around them the way trees really stand, and loose scatter, which spreads
evenly the way fallen stone does. Both refuse ground that is too steep, too
high, or under water, and both sit a thing on the top face of the voxel it
lands on rather than on the smooth height, so nothing floats over a bench.
"""

import math
from typing import List, Tuple

import numpy as np

from rise_origin import RQuat3rf, RVec3rf
from rise_origin import create as cr

from .terrain_field import TerrainField

# How many placements are tried per one asked for before a band gives up.
TRY_RATIO = 40


class SurfaceScatter:
    """Draws the poses a demo plants its trees and stones at."""

    def __init__(self, field: TerrainField, rng: "cr.Rng") -> None:
        """Hold the landscape the poses are drawn against.

        Args:
            field: The terrain field every placement is measured on.
            rng: The random stream the placements draw from.
        """
        self.field = field
        self.rng = rng
        self._generator = rng.get_numpy_generator()

    def make_grove_poses(
        self,
        center: Tuple[float, float],
        *,
        inner_reach: float,
        outer_reach: float,
        count: int,
        grove_num: int,
        grove_spread: float,
        voxel_size: float,
        max_slope_deg: float = 24.0,
        max_height: float = 1.0e9,
        sink: float = 0.35,
        facing_deg: float = 0.0,
        arc_deg: float = 180.0,
    ) -> List[cr.Pose]:
        """Return poses clustered into groves inside one ring band.

        Args:
            center: The middle the band is measured from, in meters.
            inner_reach: The band's inner radius, in meters.
            outer_reach: The band's outer radius, in meters.
            count: How many poses are asked for.
            grove_num: How many middles the poses cluster around.
            grove_spread: How far a member sits from its middle, in meters.
            voxel_size: The terrain voxel edge under the band, in meters.
            max_slope_deg: The steepest ground a pose may stand on.
            max_height: The highest ground a pose may stand on, in meters.
            sink: How far the thing settles into the ground, in meters.
            facing_deg: The way the band leans toward, in degrees.
            arc_deg: Half the arc the band spreads over; 180 is the whole
                ring around the middle.
        """
        middles = self._make_band_points(
            center, inner_reach, outer_reach, grove_num, facing_deg, arc_deg
        )
        poses = []
        for _ in range(count * TRY_RATIO):
            if len(poses) >= count:
                break
            middle = middles[self._generator.integers(0, len(middles))]
            point = middle + self._generator.normal(0.0, grove_spread, 2)
            pose = self._make_pose(point, voxel_size, -sink, max_slope_deg, max_height)
            if pose is not None:
                poses.append(pose)
        return poses

    def make_loose_poses(
        self,
        center: Tuple[float, float],
        *,
        inner_reach: float,
        outer_reach: float,
        count: int,
        voxel_size: float,
        max_slope_deg: float = 33.0,
        max_height: float = 1.0e9,
        lift: float = 0.02,
        facing_deg: float = 0.0,
        arc_deg: float = 180.0,
        max_origin_reach: float = 1.0e9,
    ) -> List[cr.Pose]:
        """Return poses spread evenly over one ring band.

        Args:
            center: The middle the band is measured from, in meters.
            inner_reach: The band's inner radius, in meters.
            outer_reach: The band's outer radius, in meters.
            count: How many poses are asked for.
            voxel_size: The terrain voxel edge under the band, in meters.
            max_slope_deg: The steepest ground a pose may stand on.
            max_height: The highest ground a pose may stand on, in meters.
            lift: How far the thing rests above the ground, in meters.
            facing_deg: The way the band leans toward, in degrees.
            arc_deg: Half the arc the band spreads over; 180 is the whole
                ring around the middle.
            max_origin_reach: How far from the world origin a pose may
                sit along either ground direction, in meters. Simulated
                matter lives inside a tighter world range than static
                scenery, so a stone refuses to land outside it.
        """
        poses = []
        points = self._make_band_points(
            center, inner_reach, outer_reach, count * TRY_RATIO, facing_deg, arc_deg
        )
        for point in points:
            if len(poses) >= count:
                break
            if max(abs(float(point[0])), abs(float(point[1]))) > max_origin_reach:
                continue
            pose = self._make_pose(point, voxel_size, lift, max_slope_deg, max_height)
            if pose is not None:
                poses.append(pose)
        return poses

    def _make_band_points(
        self,
        center: Tuple[float, float],
        inner_reach: float,
        outer_reach: float,
        count: int,
        facing_deg: float = 0.0,
        arc_deg: float = 180.0,
    ) -> np.ndarray:
        """Return points drawn evenly over one ring band around a middle."""
        arc = math.radians(min(180.0, max(1.0, arc_deg)))
        angle = math.radians(facing_deg) + self._generator.uniform(-arc, arc, count)
        reach = np.sqrt(self._generator.uniform(inner_reach**2, outer_reach**2, count))
        return np.stack(
            [center[0] + reach * np.cos(angle), center[1] + reach * np.sin(angle)],
            axis=1,
        )

    def _make_pose(
        self,
        point,
        voxel_size: float,
        lift: float,
        max_slope_deg: float,
        max_height: float,
    ):
        """Return the pose at a point, or None when the ground refuses it."""
        x, y = float(point[0]), float(point[1])
        sample_x = np.array([x])
        sample_y = np.array([y])
        height = float(self.field.get_height(sample_x, sample_y)[0])
        if height > max_height or height < self.field.water_height + 0.8:
            return None
        slope = float(self.field.get_slope_deg(sample_x, sample_y, voxel_size)[0])
        if slope > max_slope_deg:
            return None
        stand = (math.floor(height / voxel_size) + 1.0) * voxel_size + lift
        turn = self._generator.uniform(0.0, 2.0 * math.pi)
        return cr.Pose(
            RVec3rf((x, y, stand)),
            RQuat3rf((0.0, 0.0, math.sin(turn * 0.5), math.cos(turn * 0.5))),
        )
