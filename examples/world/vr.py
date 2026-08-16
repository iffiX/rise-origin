# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The world demo in a headset: the same valley, stood in rather than looked at.

What the demo shows:

* The world of ``examples/world/main.py``, built exactly the same way:
  the layered landscape out to the world's edge, the trees and stones
  scattered against it, and the clouds over the valley.
* That world presented to an OpenXR headset through an
  :class:`~rise_origin.RS_WorldSession` and a
  :class:`~rise_origin.RS_WorldSessionComponentVR`, with no desktop
  window at all. The sticks walk, fly, and turn; the triggers grab and
  push what the aim ray lands on.

The wearer is stood where the demo looks the valley from, on top of the
terrain voxel that lands under that spot, facing the mountain the demo
picked. From there the sticks take them wherever they like.

The world runs from the first frame, since there is no space bar in a
headset to start it with, and the loose stones settle where the scatter
left them.

Two eyes are rendered every control step, so this opens at
``--quality low``; ``--quality medium`` stands the full ten million voxel
valley for a card that holds it.

Requires a core built with ``RISE_ORIGIN_BUILD_CORE_WITH_VR=ON`` and a
running OpenXR runtime with a headset attached.

Run it::

    python examples/world/vr.py
    python examples/world/vr.py --quality medium
"""

import argparse
import logging
import math
import os
import shutil
import sys
import tempfile
import time
from typing import List

import numpy as np

import rise_origin as rs
from rise_origin import create as cr
from rise_origin.create.constants import VOXEL_SIZE_SCALE
from rise_origin.create.modules.material.nature import cloud, mineral, plant
from rise_origin.rsc import World
from rise_origin.rsc import entity as rsc_entity
from rise_origin.rsc import essence as rsc_essence
from rise_origin.rsc import resource as rsc_resource
from rise_origin.rsc import simulation as rsc_simulation

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from world import ground  # noqa: E402
from world.main import WorldDemoBuild, WorldDemoPlan  # noqa: E402
from world.scatter import SurfaceScatter  # noqa: E402

# The material packages whose essences and looks the world carries.
MATERIAL_MODULES = (ground.MODULE, mineral.MODULE, plant.MODULE, cloud.MODULE)

# The name the stereo camera stands in the world under.
VR_CAMERA_NAME = "vr"

# The rate the world takes a head pose and hands a frame to the runtime,
# which is the headset display rate. The records run at the same rate, so
# every handed frame is a fresh render rather than the last one again;
# what the card cannot keep up with the runtime reprojects (unit: Hz).
DISPLAY_HZ = 72.0

# How the wearer moves: the walk and fly speeds of the sticks, and what
# the grip multiplies the walk by. A valley is wider than a room, so
# these run above the component's own defaults (unit: m/s).
MOVE_SPEED = 4.0
FLY_SPEED = 3.0
BOOST = 5.0

# The depth range the submitted frames are labeled with, which is what
# the runtime reprojects from. The far end reaches the mountains rather
# than the room the defaults are sized for (unit: m).
NEAR_DEPTH = 0.1
FAR_DEPTH = 2000.0

# The terrain rings, as the settings naming each ring's half size and
# voxel edge, from the middle outward.
TERRAIN_RINGS = (
    ("detail_half_size", "detail_voxel_size"),
    ("near_half_size", "near_voxel_size"),
    ("far_half_size", "far_voxel_size"),
    ("size", "edge_voxel_size"),
)

# How far over the voxel it lands on the wearer's floor is set, so their
# feet clear the ground rather than share a face with it (unit: m).
STAND_LIFT = 0.05

# How long the run waits for the world to come up before it gives up on
# reporting what it holds (unit: s).
BOOT_WAIT_S = 120.0

# The sun, the sky, and the plain that carries the ground past the
# terrain's own edge.
SUN_DIRECTION = (0.38, -0.46, 0.80)
SUN_COLOR = (255, 247, 236)
SKY_GROUND_COLOR = (140, 148, 132)
SKY_TURBIDITY = 2.4
SKY_RADIANCE_SCALE = 1.3
PLAIN_HEIGHT = -25.0
PLAIN_ALBEDO = (0.115, 0.150, 0.098)
PLAIN_MATERIAL = "world_vr.plain"


class WorldVRRun:
    """One demo world, built for a headset to stand in and walk around."""

    def __init__(self, args) -> None:
        """Open the session the world is built through.

        Args:
            args: The parsed command line of this script.
        """
        self.args = args
        self.plan = WorldDemoPlan.make(args.quality, args.seed)
        self.session_dir = tempfile.mkdtemp(prefix="world_vr_")
        self.editor = cr.Editor(
            "world_vr",
            session_dir=f"{self.session_dir}/session",
            cache=cr.RealizationCache(args.cache_dir),
            log_level="info",
        )
        self.field = WorldDemoBuild.make_field(self.plan)
        self.world = None
        self.stand = (0.0, 0.0, 0.0)
        self.focus = (1.0, 0.0, 0.0)

    def build_world(self) -> World:
        """Fill the session with the demo world and assemble it for the engine."""
        started = time.time()
        position, focus = WorldDemoBuild.make_view(self.field)
        stand = (position[0], position[1])
        facing_deg = math.degrees(
            math.atan2(focus[1] - position[1], focus[0] - position[0])
        )
        rng = cr.Rng(self.args.seed).split("demo")
        scatter = SurfaceScatter(self.field, rng.split("scatter"))
        WorldDemoBuild.insert_terrain(self.editor, self.plan)
        tree_num = WorldDemoBuild.insert_trees(
            self.editor, self.plan, scatter, stand, facing_deg, rng.split("tree")
        )
        rock_num = WorldDemoBuild.insert_rocks(
            self.editor, self.plan, scatter, stand, facing_deg, rng.split("rock")
        )
        WorldDemoBuild.insert_clouds(self.editor, self.plan, self.args.seed)
        self.stand = self.make_stand(stand)
        self.focus = focus
        self.editor.realize()

        essences, resources = self._make_material_rscs()
        entities = self.editor.root.bake_entities()
        entities.extend(WorldVRRun._make_environment_entities())
        essences.extend(WorldVRRun._make_plain_essences())
        resources.append(
            rsc_resource.TextureConstant(f"{PLAIN_MATERIAL}#albedo", value=PLAIN_ALBEDO)
        )
        self.world = World(
            "world_vr",
            simulation=self._make_simulation(),
            essences=essences,
            resources=resources,
            entities=entities,
        )
        logging.getLogger("world").info(
            "built '%s' in %.1fs: %d trees, %d stones, standing at %s",
            self.plan.name,
            time.time() - started,
            tree_num,
            rock_num,
            tuple(round(value, 1) for value in self.stand),
        )
        return self.world

    def make_stand(self, point):
        """Return where the wearer's feet go over a point on the ground.

        The terrain is cut in whole voxels, so the surface a wearer meets
        is the top face of the voxel the ground height falls in, which is
        the same face every scattered stone is set on.

        Args:
            point: The ``(x, y)`` the demo picked to look the valley from.
        """
        height = float(
            self.field.get_height(np.array([point[0]]), np.array([point[1]]))[0]
        )
        voxel_size = self._make_ring_voxel_size(point)
        top = (math.floor(height / voxel_size) + 1.0) * voxel_size
        return (point[0], point[1], top + STAND_LIFT)

    def run(self) -> None:
        """Start the world, hand its stereo camera to the headset, and hold.

        The session runs blocking, so the OpenXR instance and the present
        thread are torn down here while every library is still loaded,
        rather than left to interpreter finalization.
        """
        engine = (
            rs.RiseOrigin(self.args.device) if self.args.device else rs.RiseOrigin()
        )
        handle, callback = engine.hello(self.world)
        session = rs.RS_WorldSession(handle, callback)
        session.add_component(
            rs.RS_WorldSessionComponentVR(
                VR_CAMERA_NAME,
                position=self.stand,
                focus=self.focus,
                samples_per_pixel=self.args.samples,
                max_depth=self.args.max_depth,
                near_depth=NEAR_DEPTH,
                far_depth=FAR_DEPTH,
                move_speed=MOVE_SPEED,
                fly_speed=FLY_SPEED,
                boost=BOOST,
            ),
            scope=rs.RSE_WorldSessionScope.RSE_WORLD_SESSION_SCOPE_FULL,
        )
        WorldVRRun._report_voxels(handle)
        try:
            session.run(is_blocking=True)
        except KeyboardInterrupt:
            handle.terminate()
            session.run(is_blocking=True)

    def close(self) -> None:
        """Close the session and drop its scratch folder."""
        self.editor.close()
        shutil.rmtree(self.session_dir, ignore_errors=True)

    def _make_simulation(self):
        """Return the simulation the world runs under."""
        base = rsc_simulation.Simulation(
            control=rsc_simulation.Control(frequency=DISPLAY_HZ),
            record=rsc_simulation.Record(frequency=DISPLAY_HZ),
            vision=rsc_simulation.Vision(
                denoise=rsc_simulation.VisionDenoiseSVGF(atrous_iterations=2)
            ),
            runtime=rsc_simulation.Runtime(log_level="info"),
        )
        simulation = self.editor.get_simulation_rsc(base)
        simulation.runtime.is_paused_on_start = False
        return simulation

    def _make_ring_voxel_size(self, point) -> float:
        """Return the terrain voxel edge under a point, by the ring it falls in."""
        settings = self.plan.terrain_settings
        reach = max(abs(float(point[0])), abs(float(point[1])))
        for half_size_name, voxel_size_name in TERRAIN_RINGS:
            if reach <= settings[half_size_name]:
                return VOXEL_SIZE_SCALE[settings[voxel_size_name]]
        return VOXEL_SIZE_SCALE[settings[TERRAIN_RINGS[-1][1]]]

    def _make_material_rscs(self):
        """Return the essences and looks of every material package used."""
        essences, resources = [], []
        for module in MATERIAL_MODULES:
            draft = self.editor.create(module)
            draft.realize()
            for rsc in draft.rscs:
                if isinstance(rsc, rsc_essence.EssenceBase):
                    essences.append(rsc)
                elif isinstance(rsc, rsc_resource.ResourceBase):
                    resources.append(rsc)
        return essences, resources

    @staticmethod
    def _make_environment_entities() -> List[object]:
        """Return the sky and the plain under everything."""
        return [
            rsc_entity.CosmicBackgroundHosekWilkie(
                "sky",
                sun_direction=SUN_DIRECTION,
                sun_color=SUN_COLOR,
                ground_color=SKY_GROUND_COLOR,
                turbidity=SKY_TURBIDITY,
                radiance_scale=SKY_RADIANCE_SCALE,
            ),
            rsc_entity.FloorFlat(
                "plain", material_reference=PLAIN_MATERIAL, height=PLAIN_HEIGHT
            ),
        ]

    @staticmethod
    def _make_plain_essences() -> List[object]:
        """Return the plain's material."""
        return [
            rsc_essence.Material(PLAIN_MATERIAL),
            rsc_essence.MaterialPhysicalPropertyFixed(
                f"{PLAIN_MATERIAL}#fixed", material_reference=PLAIN_MATERIAL
            ),
            rsc_essence.MaterialOpticalPropertySimpleMicrofacet(
                f"{PLAIN_MATERIAL}#optic",
                material_reference=PLAIN_MATERIAL,
                albedo_texture_reference=f"{PLAIN_MATERIAL}#albedo",
            ),
        ]

    @staticmethod
    def _report_voxels(handle) -> None:
        """Wait for the world to come up and name what it holds, once.

        Args:
            handle: The world handle the numbers are read from.
        """
        deadline = time.time() + BOOT_WAIT_S
        while time.time() < deadline:
            if handle.is_running() or handle.is_paused():
                static_num = handle.get_info("world_static_voxel_num")
                dynamic_num = handle.get_info("world_dynamic_voxel_num")
                if static_num or dynamic_num:
                    logging.getLogger("world").info(
                        "the world is up: %s static voxels, %s live",
                        static_num or 0,
                        dynamic_num or 0,
                    )
                    return
            time.sleep(0.2)
        logging.getLogger("world").info("the world did not report its voxels")


def main() -> None:
    """Build the demo world and present it to the headset."""
    parser = argparse.ArgumentParser(description="the rise-origin world demo in VR")
    parser.add_argument("--quality", default="low", choices=("low", "medium", "high"))
    parser.add_argument("--seed", type=int, default=7)
    parser.add_argument("--device", default="cuda:0")
    parser.add_argument(
        "--samples", type=int, default=1, help="ray samples per pixel, per eye"
    )
    parser.add_argument("--max-depth", type=int, default=3, help="ray bounces")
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

    run = WorldVRRun(args)
    try:
        run.build_world()
        WorldDemoBuild.free_build_memory()
        run.run()
    finally:
        run.close()


if __name__ == "__main__":
    main()
