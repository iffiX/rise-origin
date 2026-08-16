# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The world demo: a voxel valley to stand in, with forest, stone, and sky.

What the demo shows:

* A landscape built out of layered noise and cut as voxels out to the
  world's ten kilometer edge, in four rings of falling resolution, with
  rock strata banding every cliff it cuts.
* A stand of trees and a scatter of stones placed against that same
  landscape, thickest right in front of the viewpoint and thinning with
  distance, so the world reads as dense wherever the camera looks.
* Clouds over the whole valley at cruising height.

The world opens paused, so everything holds exactly where it was planted;
the space bar starts it and the loose stones settle where they lie.

``--quality medium`` stands about ten million voxels: a four ring terrain
out to ten kilometers, 197 trees, 174 stones, and 140 clouds, which is
what a twelve gigabyte card holds. ``low`` halves it, and ``high`` is
sized for a bigger card than that.

The first run grows every tree and weathers every stone the scene asks
for, which at ``medium`` takes on the order of twenty minutes, most of it
in the few 2cm trees standing right in front of the camera. Everything
lands in the cache directory keyed by its settings, so later runs open in
seconds and ``--quality low`` is the quick way in.

Run it::

    python examples/world/main.py
    python examples/world/main.py --quality low
    python examples/world/main.py --headless --duration 5
"""

import argparse
import logging
import math
import os
import shutil
import sys
import tempfile
import time
from typing import Dict, Tuple

import numpy as np

from rise_origin import create as cr
from rise_origin.create.constants import VOXEL_SIZE_SCALE

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from world import terrain  # noqa: E402
from world.scatter import SurfaceScatter  # noqa: E402
from world.terrain_field import TerrainField  # noqa: E402

# The tree kinds standing in each band. The near band keeps few kinds so
# its finer builds stay a short first run; the far band takes the whole
# row, since a coarse tree costs little.
NEAR_TREE_KINDS = ("oak", "maple", "birch", "spruce")
FAR_TREE_KINDS = ("pine", "spruce", "birch", "aspen", "cypress")
HERO_TREE_KINDS = ("birch", "cherry", "ginkgo")

# The heights each kind takes, short to tall, inside the range its own
# module allows (unit: m). Rows are short on purpose: a build is cached
# per settings, so every extra value is another tree to grow before the
# world opens.
TREE_HEIGHTS = {
    "oak": (8.0, 12.0, 15.0),
    "maple": (7.0, 11.0, 14.0),
    "birch": (8.0, 12.0, 15.0),
    "spruce": (11.0, 16.0, 21.0),
    "pine": (10.0, 15.0, 19.0),
    "aspen": (10.0, 14.0, 18.0),
    "cypress": (6.0, 9.0, 11.0),
    "cherry": (4.0, 6.0, 7.5),
    "ginkgo": (8.0, 11.0, 14.0),
}

# Which entries of a kind's height row each band draws from.
HERO_TREE_STEPS = (1, 2)
NEAR_TREE_STEPS = (0, 1)
FAR_TREE_STEPS = (0, 1, 2)

TREE_SEEDS = (1, 2, 3)

# The kinds wearing autumn leaves; the rest stand in summer green.
AUTUMN_TREE_KINDS = ("maple",)

# The stone kinds a band scatters, and the sizes each takes, small to
# large, inside the range its own module allows (unit: m).
ROCK_SIZES = {
    "granite_boulder": (0.8, 1.4, 2.2),
    "limestone_boulder": (0.7, 1.3, 2.4),
    "sandstone_boulder": (0.9, 1.5, 2.6),
    "slate_boulder": (0.6, 1.1, 1.8),
}

# Which entries of a kind's size row each band draws from.
HERO_ROCK_STEPS = (0, 1)
NEAR_ROCK_STEPS = (0, 1, 2)
FAR_ROCK_STEPS = (1, 2)

ROCK_SEEDS = (4, 5, 6)

# How far from the world middle simulated matter may sit. The engine
# holds a dynamic structure to a tighter world range than static
# scenery, so the stones and the viewpoint both stay well inside it
# (unit: m).
DYNAMIC_REACH = 900.0
VIEW_WALK = 460.0

# The bands, as the reach from the viewpoint they cover (unit: m).
HERO_BAND = (9.0, 34.0)
NEAR_BAND = (34.0, 140.0)
FAR_BAND = (140.0, 420.0)

# Where the clouds float and how wide their field runs (unit: m).
CUMULUS_HEIGHT = 1250.0
CUMULUS_SIZE = 420.0
STRATUS_HEIGHT = 2800.0
STRATUS_SIZE = 1800.0
CLOUD_SPAN = ((-8000.0, -8000.0, -300.0), (8000.0, 8000.0, 300.0))

# The landscape every preset shares. The demo reads the same dials to
# rebuild the field it scatters against, so they are spelled out here
# rather than left to the terrain module's own defaults.
TERRAIN_SHAPE = {
    "height": 800.0,
    "terrace_step": 6.0,
    "terrace_strength": 0.55,
    "snow_height": 520.0,
    "rock_height": 330.0,
    "water_height": 5.0,
    "valley_width": 260.0,
    "soil_depth": 2,
    "detail_voxel_size": "1m",
    "near_voxel_size": "2m",
    "far_voxel_size": "5m",
}

# How the camera stands: how far off the stream it steps onto the bank,
# how far over the ground its eye sits, how far ahead it looks, and how
# far up the massif its focus climbs (unit: m).
BANK_STEP = 65.0
EYE_HEIGHT = 9.0
VIEW_REACH = 1300.0
VIEW_RISE = 35.0


class WorldDemoPlan:
    """One size preset of the demo: how far it reaches and how much stands."""

    def __init__(
        self,
        name: str,
        *,
        terrain_settings: Dict,
        hero_tree_num: int,
        near_tree_num: int,
        far_tree_num: int,
        hero_rock_num: int,
        near_rock_num: int,
        far_rock_num: int,
        cumulus_num: int,
        stratus_num: int,
    ) -> None:
        """Hold one preset's terrain dials and populations.

        Args:
            name: The preset's name.
            terrain_settings: The terrain module settings of this preset.
            hero_tree_num: How many trees stand in the closest band.
            near_tree_num: How many trees stand in the near band.
            far_tree_num: How many trees stand in the far band.
            hero_rock_num: How many stones lie in the closest band.
            near_rock_num: How many stones lie in the near band.
            far_rock_num: How many stones lie in the far band.
            cumulus_num: How many cumulus float over the valley.
            stratus_num: How many stratus slabs float above them.
        """
        self.name = name
        self.terrain_settings = dict(terrain_settings)
        self.hero_tree_num = int(hero_tree_num)
        self.near_tree_num = int(near_tree_num)
        self.far_tree_num = int(far_tree_num)
        self.hero_rock_num = int(hero_rock_num)
        self.near_rock_num = int(near_rock_num)
        self.far_rock_num = int(far_rock_num)
        self.cumulus_num = int(cumulus_num)
        self.stratus_num = int(stratus_num)

    @staticmethod
    def make(quality: str, seed: int) -> "WorldDemoPlan":
        """Return the preset of a quality name, seeded.

        Args:
            quality: One of ``"low"``, ``"medium"``, or ``"high"``.
            seed: The seed the whole world is drawn from.
        """
        if quality not in WorldDemoPlan._PRESETS:
            raise ValueError(
                f"quality must be one of {', '.join(WorldDemoPlan._PRESETS)}, "
                f"got {quality!r}"
            )
        preset = dict(WorldDemoPlan._PRESETS[quality])
        settings = dict(TERRAIN_SHAPE)
        settings.update(preset.pop("terrain_settings"))
        settings["seed"] = int(seed)
        return WorldDemoPlan(quality, terrain_settings=settings, **preset)

    _PRESETS = {
        "low": {
            "terrain_settings": {
                "size": 6000.0,
                "detail_half_size": 260.0,
                "near_half_size": 800.0,
                "far_half_size": 2400.0,
                "edge_voxel_size": "20m",
                "shell_depth": 1,
            },
            "hero_tree_num": 2,
            "near_tree_num": 8,
            "far_tree_num": 110,
            "hero_rock_num": 8,
            "near_rock_num": 35,
            "far_rock_num": 60,
            "cumulus_num": 70,
            "stratus_num": 8,
        },
        "medium": {
            "terrain_settings": {
                "size": 10000.0,
                "detail_half_size": 400.0,
                "near_half_size": 1000.0,
                "far_half_size": 3000.0,
                "edge_voxel_size": "20m",
                "shell_depth": 1,
            },
            "hero_tree_num": 3,
            "near_tree_num": 14,
            "far_tree_num": 180,
            "hero_rock_num": 14,
            "near_rock_num": 60,
            "far_rock_num": 100,
            "cumulus_num": 140,
            "stratus_num": 14,
        },
        "high": {
            "terrain_settings": {
                "size": 10000.0,
                "detail_half_size": 600.0,
                "near_half_size": 1600.0,
                "far_half_size": 5000.0,
                "edge_voxel_size": "10m",
                "shell_depth": 2,
            },
            "hero_tree_num": 6,
            "near_tree_num": 60,
            "far_tree_num": 700,
            "hero_rock_num": 26,
            "near_rock_num": 140,
            "far_rock_num": 220,
            "cumulus_num": 200,
            "stratus_num": 20,
        },
    }


class WorldDemoBuild:
    """Fills one editor session with the demo world and hands back its view."""

    @staticmethod
    def make_field(plan: WorldDemoPlan) -> TerrainField:
        """Return the terrain field the demo places everything against.

        Args:
            plan: The preset whose terrain settings the field reads.
        """
        settings = plan.terrain_settings
        return TerrainField(
            seed=settings["seed"],
            peak_height=settings["height"],
            terrace_step=settings["terrace_step"],
            terrace_strength=settings["terrace_strength"],
            snow_height=settings["snow_height"],
            rock_height=settings["rock_height"],
            water_height=settings["water_height"],
            valley_width=settings["valley_width"],
        )

    @staticmethod
    def make_view(
        field: TerrainField,
    ) -> Tuple[Tuple[float, float, float], Tuple[float, float, float]]:
        """Return where the camera stands and what it looks at.

        The valley is walked end to end, and every spot is scored around
        the whole circle for how much massif rises in each way, so the
        demo opens on the best mountain it has with the valley floor and
        its stream running through the near ground.

        Args:
            field: The terrain field the valley is read from.
        """
        stations = np.arange(-VIEW_WALK, VIEW_WALK, 40.0)
        turns = np.arange(0.0, 360.0, 20.0)
        best = None
        for station in stations:
            stand_x = (
                float(field.get_valley_center_x(np.array([station]))[0]) + BANK_STEP
            )
            for turn_deg in turns:
                score = WorldDemoBuild._make_view_score(
                    field, stand_x, float(station), float(turn_deg)
                )
                if best is None or score > best[0]:
                    best = (score, stand_x, float(station), float(turn_deg))
        _score, stand_x, stand_y, turn_deg = best
        stand_z = float(field.get_height(np.array([stand_x]), np.array([stand_y]))[0])
        turn = math.radians(turn_deg)
        aim_x = stand_x + VIEW_REACH * math.cos(turn)
        aim_y = stand_y + VIEW_REACH * math.sin(turn)
        aim_z = float(field.get_height(np.array([aim_x]), np.array([aim_y]))[0])
        return (
            (stand_x, stand_y, stand_z + EYE_HEIGHT),
            (aim_x, aim_y, aim_z + VIEW_RISE),
        )

    @staticmethod
    def insert_terrain(editor: cr.Editor, plan: WorldDemoPlan) -> None:
        """Create and place the terrain rings.

        Args:
            editor: The session the terrain enters.
            plan: The preset whose terrain settings are used.
        """
        draft = editor.create(terrain.MODULE, plan.terrain_settings)
        editor.insert(draft, cr.Pose())

    @staticmethod
    def insert_trees(
        editor: cr.Editor,
        plan: WorldDemoPlan,
        scatter: SurfaceScatter,
        stand: Tuple[float, float],
        facing_deg: float,
        rng: "cr.Rng",
    ) -> int:
        """Plant every band's trees and return how many took root.

        Args:
            editor: The session the trees enter.
            plan: The preset whose populations are planted.
            scatter: The scatter drawing the poses.
            stand: The viewpoint the bands are measured from.
            facing_deg: The way the camera looks, in degrees.
            rng: The random stream the kinds are drawn from.
        """
        bands = (
            (
                HERO_BAND,
                plan.hero_tree_num,
                HERO_TREE_KINDS,
                HERO_TREE_STEPS,
                "2cm",
                1,
                8.0,
                75.0,
            ),
            (
                NEAR_BAND,
                plan.near_tree_num,
                NEAR_TREE_KINDS,
                NEAR_TREE_STEPS,
                "5cm",
                4,
                22.0,
                110.0,
            ),
            (
                FAR_BAND,
                plan.far_tree_num,
                FAR_TREE_KINDS,
                FAR_TREE_STEPS,
                "10cm",
                9,
                60.0,
                180.0,
            ),
        )
        planted = 0
        for band, count, kinds, steps, voxel_size, grove_num, spread, arc in bands:
            poses = scatter.make_grove_poses(
                stand,
                inner_reach=band[0],
                outer_reach=band[1],
                count=count,
                grove_num=grove_num,
                grove_spread=spread,
                voxel_size=WorldDemoBuild._make_ring_voxel_size(plan, band[1]),
                max_slope_deg=26.0,
                max_height=scatter.field.rock_height - 30.0,
                facing_deg=facing_deg,
                arc_deg=arc,
            )
            for pose in poses:
                kind = str(rng.choice(kinds))
                settings = {
                    "height": TREE_HEIGHTS[kind][int(rng.choice(steps))],
                    "seed": int(rng.choice(TREE_SEEDS)),
                    "trunk_voxel_size": voxel_size,
                    "canopy_voxel_size": voxel_size,
                }
                if kind in AUTUMN_TREE_KINDS:
                    settings["season"] = "autumn"
                editor.insert(
                    editor.create(f"rise_origin.nature.tree.{kind}", settings), pose
                )
                planted += 1
        return planted

    @staticmethod
    def insert_rocks(
        editor: cr.Editor,
        plan: WorldDemoPlan,
        scatter: SurfaceScatter,
        stand: Tuple[float, float],
        facing_deg: float,
        rng: "cr.Rng",
    ) -> int:
        """Drop every band's stones and return how many landed.

        Args:
            editor: The session the stones enter.
            plan: The preset whose populations are dropped.
            scatter: The scatter drawing the poses.
            stand: The viewpoint the bands are measured from.
            facing_deg: The way the camera looks, in degrees.
            rng: The random stream the kinds are drawn from.
        """
        bands = (
            (HERO_BAND, plan.hero_rock_num, HERO_ROCK_STEPS, "2cm", 70.0),
            (NEAR_BAND, plan.near_rock_num, NEAR_ROCK_STEPS, "5cm", 130.0),
            (FAR_BAND, plan.far_rock_num, FAR_ROCK_STEPS, "5cm", 180.0),
        )
        dropped = 0
        for band, count, steps, voxel_size, arc in bands:
            poses = scatter.make_loose_poses(
                stand,
                inner_reach=band[0],
                outer_reach=band[1],
                count=count,
                voxel_size=WorldDemoBuild._make_ring_voxel_size(plan, band[1]),
                max_slope_deg=34.0,
                facing_deg=facing_deg,
                arc_deg=arc,
                max_origin_reach=DYNAMIC_REACH,
            )
            for pose in poses:
                kind = str(rng.choice(tuple(ROCK_SIZES)))
                settings = {
                    "size": ROCK_SIZES[kind][int(rng.choice(steps))],
                    "seed": int(rng.choice(ROCK_SEEDS)),
                    "voxel_size": voxel_size,
                }
                editor.insert(
                    editor.create(f"rise_origin.nature.rock.{kind}", settings), pose
                )
                dropped += 1
        return dropped

    @staticmethod
    def insert_clouds(editor: cr.Editor, plan: WorldDemoPlan, seed: int) -> None:
        """Float the cumulus field and the stratus deck over the valley.

        Args:
            editor: The session the clouds enter.
            plan: The preset whose cloud counts are used.
            seed: The seed both fields scatter from.
        """
        cumulus = editor.create(
            "rise_origin.nature.cloud.cumulus_field",
            {
                "seed": seed,
                "span": CLOUD_SPAN,
                "cloud_num": plan.cumulus_num,
                "size": CUMULUS_SIZE,
                "voxel_size": "20m",
            },
        )
        editor.insert(cumulus, cr.Pose((0.0, 0.0, CUMULUS_HEIGHT)))
        stratus = editor.create(
            "rise_origin.nature.cloud.stratus_field",
            {
                "seed": seed + 1,
                "span": CLOUD_SPAN,
                "cloud_num": plan.stratus_num,
                "size": STRATUS_SIZE,
                "voxel_size": "20m",
            },
        )
        editor.insert(stratus, cr.Pose((0.0, 0.0, STRATUS_HEIGHT)))

    @staticmethod
    def free_build_memory() -> None:
        """Hand the device memory the build held back before the world starts.

        Trees and stones are shaped on the device, and the tensor library
        keeps every block it ever took in its own cache. On one card that
        cache and the engine's voxel pool do not both fit, so the cache
        goes back before the engine asks for its pool.
        """
        import gc

        import torch

        gc.collect()
        if torch.cuda.is_available():
            torch.cuda.empty_cache()

    @staticmethod
    def _make_ring_voxel_size(plan: WorldDemoPlan, reach: float) -> float:
        """Return the terrain voxel edge under a reach from the middle."""
        settings = plan.terrain_settings
        rings = (
            (settings["detail_half_size"], settings["detail_voxel_size"]),
            (settings["near_half_size"], settings["near_voxel_size"]),
            (settings["far_half_size"], settings["far_voxel_size"]),
            (settings["size"], settings["edge_voxel_size"]),
        )
        for half_size, voxel_text in rings:
            if reach <= half_size:
                return VOXEL_SIZE_SCALE[voxel_text]
        return VOXEL_SIZE_SCALE[rings[-1][1]]

    @staticmethod
    def _make_view_score(
        field: TerrainField, stand_x: float, stand_y: float, turn_deg: float
    ) -> float:
        """Return how much massif rises ahead of one spot, one way around.

        The cone reads three rings out and three ways across, so a score
        rewards a whole wall of mountain rather than one lucky peak, and
        the near ground stays low enough to keep the valley in frame.
        """
        reaches = np.array([900.0, 1800.0, 2700.0])
        spreads = np.radians(np.array([-18.0, 0.0, 18.0]))
        turn = math.radians(turn_deg)
        points_x, points_y = [], []
        for spread in spreads:
            points_x.append(stand_x + reaches * math.cos(turn + spread))
            points_y.append(stand_y + reaches * math.sin(turn + spread))
        ahead = float(
            np.mean(
                field.get_height(np.concatenate(points_x), np.concatenate(points_y))
            )
        )
        near_x = stand_x + 200.0 * math.cos(turn)
        near_y = stand_y + 200.0 * math.sin(turn)
        near = float(field.get_height(np.array([near_x]), np.array([near_y]))[0])
        here = float(field.get_height(np.array([stand_x]), np.array([stand_y]))[0])
        return ahead - here - 2.0 * max(0.0, near - here)


def main() -> None:
    """Build the demo world and open it, live or headless."""
    parser = argparse.ArgumentParser(description="the rise-origin world demo")
    parser.add_argument(
        "--quality", default="medium", choices=("low", "medium", "high")
    )
    parser.add_argument("--seed", type=int, default=7)
    parser.add_argument("--device", default="cuda:0")
    parser.add_argument(
        "--headless",
        action="store_true",
        help="run without a window instead of opening one",
    )
    parser.add_argument(
        "--width", type=int, default=1600, help="window and frame width in pixels"
    )
    parser.add_argument(
        "--height", type=int, default=900, help="window and frame height in pixels"
    )
    parser.add_argument("--samples", type=int, default=4, help="ray samples per pixel")
    parser.add_argument(
        "--duration",
        type=float,
        default=2.5,
        help="seconds of world time a headless run plays",
    )
    parser.add_argument(
        "--cache-dir",
        default=os.path.expanduser("~/.cache/rise_origin/world_demo"),
        help="where built trees, stones, and terrain are kept between runs",
    )
    args = parser.parse_args()

    handler = logging.StreamHandler()
    handler.setFormatter(logging.Formatter("%(name)s: %(message)s"))
    for name in ("example", "world"):
        logger = logging.getLogger(name)
        logger.setLevel(logging.INFO)
        logger.addHandler(handler)

    is_interactive = not args.headless
    plan = WorldDemoPlan.make(args.quality, args.seed)
    session_dir = tempfile.mkdtemp(prefix="world_demo_")
    editor = cr.Editor(
        "world_demo",
        session_dir=f"{session_dir}/session",
        cache=cr.RealizationCache(args.cache_dir),
        log_level="info",
    )
    try:
        start = time.time()
        field = WorldDemoBuild.make_field(plan)
        position, focus = WorldDemoBuild.make_view(field)
        stand = (position[0], position[1])
        rng = cr.Rng(args.seed).split("demo")
        scatter = SurfaceScatter(field, rng.split("scatter"))
        WorldDemoBuild.insert_terrain(editor, plan)
        facing_deg = math.degrees(
            math.atan2(focus[1] - position[1], focus[0] - position[0])
        )
        tree_num = WorldDemoBuild.insert_trees(
            editor, plan, scatter, stand, facing_deg, rng.split("tree")
        )
        rock_num = WorldDemoBuild.insert_rocks(
            editor, plan, scatter, stand, facing_deg, rng.split("rock")
        )
        WorldDemoBuild.insert_clouds(editor, plan, args.seed)
        logging.getLogger("world").info(
            "built '%s' in %.1fs: %d trees, %d stones, camera at %s",
            plan.name,
            time.time() - start,
            tree_num,
            rock_num,
            tuple(round(value, 1) for value in position),
        )
        WorldDemoBuild.free_build_memory()
        editor.preview(
            device=args.device or None,
            is_interactive=is_interactive,
            duration=args.duration,
            viewer_constructor_kwargs={
                "camera_position": position,
                "camera_focus": focus,
                "width": args.width,
                "height": args.height,
                "samples_per_pixel": args.samples,
                "max_depth": 3,
            },
        )
    finally:
        editor.close()
        shutil.rmtree(session_dir, ignore_errors=True)


if __name__ == "__main__":
    main()
