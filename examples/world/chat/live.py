# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The live chat demo: a world you can talk to while it runs.

Two windows open together: the world, and a console beside it. A line
typed in the console goes into the mailbox; whoever listens there answers
with words and, when the ask is a change, with one prepared beat. The beat
is applied to the live handle, so matter appears in a world that never
stopped running.

The world holds still by holding its matter, not its clock: the ground and
the trees are static, every scattered stone is frozen where the scatter
left it, and only what the demo places on purpose is simulated. That keeps
this runnable on a small card; ``--dynamics live`` lets the whole scatter
go for a bigger one.

The session also hosts an MCP server, so a client outside the process can
list the world's tools, stand a light cube in front of the viewer, and ask
for a picture of what the camera sees.

Run it::

    python examples/world/chat/live.py
    python examples/world/chat/live.py --quality low --dynamics live
"""

import argparse
import logging
import math
import os
import shutil
import sys
import tempfile
import time
from typing import Dict, List, Optional

import numpy as np

import rise_origin as rs
from rise_origin import (
    RS_WorldCameraPerspectiveRecord,
    RS_WorldStructureVoxelRecord,
    RS_WorldStructureVoxelSignal,
)
from rise_origin import create as cr
from rise_origin.create.modules.material.nature import cloud, mineral, plant
from rise_origin.rsc import World
from rise_origin.rsc import entity as rsc_entity
from rise_origin.rsc import essence as rsc_essence
from rise_origin.rsc import resource as rsc_resource
from rise_origin.rsc import controller as rsc_controller
from rise_origin.rsc import simulation as rsc_simulation
from rise_origin.runtime.mcp import mcp

sys.path.insert(
    0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
)

from world import ground  # noqa: E402
from world.chat.console import WorldConsolePanel  # noqa: E402
from world.chat.creature_build import CreatureBuild  # noqa: E402
from world.chat.eye import WorldEye  # noqa: E402
from world.chat.mailbox import COMMANDS, EVENTS, REPLIES, WorldMailbox  # noqa: E402
from world.chat.mcp_client import WorldMcpClient  # noqa: E402
from world.chat.sensor_panel import CreatureSensorPanel  # noqa: E402
from world.chat.stage import StageDirector  # noqa: E402
from world.main import WorldDemoBuild, WorldDemoPlan  # noqa: E402

# The material packages whose essences and looks the world carries.
MATERIAL_MODULES = (ground.MODULE, mineral.MODULE, plant.MODULE, cloud.MODULE)

# The step the world runs at, and the voxel edge a creature is written
# at. Every sub-update runs at the base step too, since a coarser contact
# step leaves rigid bodies bouncing on the ground (unit: s and m).
WORLD_DT = 0.001
CREATURE_VOXEL_SIZE = 0.02

# The pull the world falls under. It runs under half of earth's, so a soft
# deck carries less of its own weight and a drop reads at a pace a
# recording can follow (unit: m/s2, along -z).
WORLD_GRAVITY = -4.0

# How far ahead the camera holds what it looks at. The viewer turns around
# that point, so it sits where the beats land rather than out on the far
# mountain, which is where the opening view aims (unit: m).
VIEW_HOLD = 22.0

# The sun, the sky, and the plain that carries the ground past the
# terrain's own edge.
SUN_DIRECTION = (0.38, -0.46, 0.80)
SUN_COLOR = (255, 247, 236)
SKY_GROUND_COLOR = (140, 148, 132)
SKY_TURBIDITY = 2.4
SKY_RADIANCE_SCALE = 1.3
PLAIN_HEIGHT = -25.0
PLAIN_ALBEDO = (0.115, 0.150, 0.098)
PLAIN_MATERIAL = "world_demo.plain"

# The gait the creature trots at when it is let go (unit: Hz and radians).
GAIT_HZ = 1.4
HIP_AMPLITUDE = 0.5
KNEE_AMPLITUDE = 0.4

# How often the run looks for beats, and how often it names its own state
# in the console (unit: ms and s).
POLL_MS = 150
STATUS_EVERY_S = 2.0

# The live run every mcp tool reaches, set once the run is built.
_RUN = None


@mcp.tool(
    "place_marker",
    "Stand a glowing cube on the ground the viewer is looking at.",
    schema={
        "type": "object",
        "properties": {
            "lift": {"type": "number"},
            "size": {"type": "number"},
        },
    },
)
def place_marker(handle, lift: float = 1.4, size: float = 0.5) -> Dict:
    """Stand a light cube in front of the viewer, through the stage director."""
    del handle
    if _RUN is None:
        return {"ok": False, "error": "the run is not up yet"}
    note = _RUN.director.play({"op": "marker", "lift": lift, "size": size})
    return {"ok": True, "note": note}


@mcp.tool(
    "look",
    "Grab what the viewer camera sees right now and put it in the console.",
    schema={
        "type": "object",
        "properties": {"note": {"type": "string"}},
    },
)
def look(handle, note: str = "") -> Dict:
    """Write the newest frame to the run folder and post it in the console."""
    del handle
    if _RUN is None:
        return {"ok": False, "error": "the run is not up yet"}
    return _RUN.take_picture(note)


class WorldChatViewer:
    """A viewer of one world that also hosts the world's MCP server."""

    @staticmethod
    def make(port: int, **viewer_kwargs):
        """Return a viewer class instance that attaches an MCP component.

        Args:
            port: The port the MCP server listens on; 0 hosts nothing.
            **viewer_kwargs: Passed straight to the viewer constructor.
        """
        from rise_origin.runtime.viewer import Viewer

        class _McpViewer(Viewer):
            """The desktop viewer, with the world hosting an MCP server."""

            def _start_session(self, duration=None) -> None:
                super()._start_session(duration)
                if port <= 0:
                    return
                component = rs.RS_WorldSessionComponentMCP("ai", port=port)
                self._session.add_component(
                    component,
                    scope=rs.RSE_WorldSessionScope.RSE_WORLD_SESSION_SCOPE_FULL,
                )
                mcp.register_all(component)
                logging.getLogger("world").info(
                    "mcp server on http://127.0.0.1:%d/mcp", port
                )

        return _McpViewer(**viewer_kwargs)


class WorldChatRun:
    """One live world, the console beside it, and the beats between them."""

    def __init__(self, args) -> None:
        """Build the session, the mailbox, and the viewpoint from the args.

        Args:
            args: The parsed command line of this script.
        """
        self.args = args
        self.plan = WorldDemoPlan.make(args.quality, args.seed)
        self.mailbox = WorldMailbox(args.run_dir)
        self.session_dir = tempfile.mkdtemp(prefix="world_chat_")
        self.editor = cr.Editor(
            "world_chat",
            session_dir=f"{self.session_dir}/session",
            cache=cr.RealizationCache(args.cache_dir),
            log_level="info",
        )
        self.field = WorldDemoBuild.make_field(self.plan)
        self.brain_name = f"{args.name}#brain"
        self.eye = WorldEye(self.field, f"{args.name}#controller")
        self.director = StageDirector(
            self.editor,
            self.eye,
            self.mailbox,
            self._make_ring_table(),
            brain_name=self.brain_name,
        )
        self.senses = None
        self.mcp_client = (
            WorldMcpClient(f"http://127.0.0.1:{args.mcp_port}/mcp")
            if args.mcp_port > 0
            else None
        )
        self.viewer = None
        self.world = None
        self.camera_position = (0.0, 0.0, 0.0)
        self.camera_focus = (1.0, 0.0, 0.0)
        self._is_world_ready = False
        self._status_at = 0.0
        self._picture_num = 0
        self._is_pose_reported = False

    def build_world(self) -> World:
        """Fill the session with the demo world and assemble it for the engine."""
        started = time.time()
        position, focus = WorldDemoBuild.make_view(self.field)
        # The chat demo opens level with the ground ahead, so what the
        # person looks at is already in reach of everything a beat places.
        # The point it holds is pulled in to that reach as well, since the
        # viewer turns around it and the far mountain would swing the eye
        # across the whole valley.
        reach = math.hypot(focus[0] - position[0], focus[1] - position[1]) or 1.0
        self.camera_position = position
        self.camera_focus = (
            position[0] + (focus[0] - position[0]) * VIEW_HOLD / reach,
            position[1] + (focus[1] - position[1]) * VIEW_HOLD / reach,
            position[2],
        )
        stand = (position[0], position[1])
        facing_deg = math.degrees(
            math.atan2(focus[1] - position[1], focus[0] - position[0])
        )
        rng = cr.Rng(self.args.seed).split("demo")
        from world.scatter import SurfaceScatter

        scatter = SurfaceScatter(self.field, rng.split("scatter"))
        WorldDemoBuild.insert_terrain(self.editor, self.plan)
        tree_num = WorldDemoBuild.insert_trees(
            self.editor, self.plan, scatter, stand, facing_deg, rng.split("tree")
        )
        rock_num = WorldDemoBuild.insert_rocks(
            self.editor, self.plan, scatter, stand, facing_deg, rng.split("rock")
        )
        WorldDemoBuild.insert_clouds(self.editor, self.plan, self.args.seed)
        self.editor.realize()

        essences, resources = self._make_material_rscs()
        entities = self.editor.root.bake_entities()
        # Baked entities come back as the engine's own bound types, not the
        # rsc wrappers, so mobility is read off the field rather than the class.
        self.director.settled_names = [
            entity.name
            for entity in entities
            if hasattr(entity, "is_fixed") and not bool(entity.is_fixed)
        ]
        entities.extend(self._make_environment_entities())
        essences.extend(self._make_plain_essences())
        resources.append(
            rsc_resource.TextureConstant(f"{PLAIN_MATERIAL}#albedo", value=PLAIN_ALBEDO)
        )
        self.world = World(
            "world_chat",
            simulation=self._make_simulation(),
            essences=essences,
            resources=resources,
            entities=entities,
            controllers=[rsc_controller.ControllerCallback(self.brain_name)],
        )
        logging.getLogger("world").info(
            "built '%s' in %.1fs: %d trees, %d stones, %d frozen on start",
            self.plan.name,
            time.time() - started,
            tree_num,
            rock_num,
            len(self.director.settled_names),
        )
        return self.world

    def run(self) -> None:
        """Open both windows and hand the main thread to Qt until they close."""
        from PySide6 import QtCore, QtWidgets

        app = QtWidgets.QApplication.instance() or QtWidgets.QApplication([])
        console = WorldConsolePanel(self.mailbox)
        console.show()
        self.viewer = WorldChatViewer.make(
            self.args.mcp_port,
            name=self.args.name,
            instance=(self.args.device or None, self.world),
            callback=self.read_pose,
            width=self.args.width,
            height=self.args.height,
            samples_per_pixel=self.args.samples,
            max_depth=self.args.max_depth,
            camera_position=self.camera_position,
            camera_focus=self.camera_focus,
        )
        WorldDemoBuild.free_build_memory()
        timer = QtCore.QTimer()
        timer.timeout.connect(self.poll_mailbox)
        timer.start(POLL_MS)
        self.viewer.run_interactive()
        self.viewer.wait()

    def read_pose(self, world_time, controllers) -> None:
        """Read the viewpoint and the creature's senses, every control step.

        Args:
            world_time: The world time of this step.
            controllers: The world's controllers.
        """
        self.eye.read_controllers(controllers)
        for controller in controllers:
            if controller.name() != self.brain_name:
                continue
            self._drive_gait(controller, world_time)
            self._read_senses(controller)
            return

    def _drive_gait(self, controller, world_time: float) -> None:
        """Write a diagonal trot into the creature's hinge signals."""
        if not self.director.is_walking:
            return
        wave = 2.0 * math.pi * GAIT_HZ * world_time
        for signal in controller.signals():
            if not isinstance(signal, RS_WorldStructureVoxelSignal):
                continue
            hinge = signal.hinge_signals().hinge().numpy()
            if len(hinge) < 8:
                continue
            for leg in range(4):
                phase = 0.0 if leg in (0, 3) else math.pi
                hinge[leg] = HIP_AMPLITUDE * math.sin(wave + phase)
                hinge[4 + leg] = KNEE_AMPLITUDE * math.sin(wave + phase + math.pi / 2.0)

    def _read_senses(self, controller) -> None:
        """Take the creature's eye frame and touch reading off its records."""
        if self.senses is None:
            return
        for record in controller.records():
            if isinstance(record, RS_WorldCameraPerspectiveRecord):
                if record.is_valid() and record.width() > 0:
                    self.senses.set_eye_frame(
                        np.array(record.rgb.pixel().numpy(), copy=True)
                    )
            elif isinstance(record, RS_WorldStructureVoxelRecord):
                positions, values = CreatureSensorPanel.make_touch_reading(record)
                self.senses.set_touch(positions, values)

    def poll_mailbox(self) -> None:
        """Play whatever beats have arrived and keep the status strip fresh."""
        handle = self.viewer.handle if self.viewer is not None else None
        if handle is None:
            return
        if not self._is_world_ready:
            if not (handle.is_running() or handle.is_paused()):
                return
            self._settle_world(handle)
        if self.mcp_client is None or not self.eye.read_view(self.mcp_client):
            self.eye.read_handle(handle, self.args.name)
        for command in self.mailbox.read_new_messages(COMMANDS):
            self.director.play(command)
        self._open_senses()
        if not self.eye.is_known and not self._is_pose_reported:
            self._is_pose_reported = True
            logging.getLogger("world").info(
                "no camera pose yet; controllers seen: %s", list(self.eye.seen_names)
            )
        now = time.time()
        if now - self._status_at >= STATUS_EVERY_S:
            self._status_at = now
            self.mailbox.send_message(
                EVENTS, {"kind": "status", "text": self._make_status(handle)}
            )

    def _open_senses(self) -> None:
        """Open the sense window once a creature is standing in the world."""
        if self.senses is not None or not self.director.creature_name:
            return
        self.senses = CreatureSensorPanel()
        self.senses.set_note(
            f"{self.director.creature_name} · eye through tinted glass"
        )
        self.senses.show()

    def take_picture(self, note: str = "") -> Dict:
        """Write the newest camera frame into the run folder and post it.

        Args:
            note: The line printed under the picture; empty prints none.
        """
        if self.viewer is None:
            return {"ok": False, "error": "no viewer yet"}
        self._picture_num += 1
        path = os.path.join(self.mailbox.folder, f"look_{self._picture_num:03d}.png")
        try:
            self.viewer.snapshot(path)
        except RuntimeError as error:
            return {"ok": False, "error": str(error)}
        self.mailbox.send_message(
            REPLIES, {"kind": "picture", "path": path, "text": note}
        )
        return {"ok": True, "path": path}

    def close(self) -> None:
        """Close the session and drop its scratch folder."""
        self.editor.close()
        shutil.rmtree(self.session_dir, ignore_errors=True)

    def _settle_world(self, handle) -> None:
        """Hold every scattered stone still, once the world is up."""
        self._is_world_ready = True
        self.director.attach_handle(handle)
        if self.args.dynamics == "static":
            for name in self.director.settled_names:
                handle.freeze_entity(name)
            held = f"{len(self.director.settled_names)} stones held still"
        else:
            held = "everything loose"
        logging.getLogger("world").info("the world is up, %s", held)

    def _make_status(self, handle) -> str:
        """Return the line the console's bottom strip carries."""
        state = "running" if handle.is_running() else "paused"
        static_num = int(handle.get_info("world_static_voxel_num") or 0)
        dynamic_num = int(handle.get_info("world_dynamic_voxel_num") or 0)
        stand = self.eye.get_stand_point()
        return (
            f"{state} · {static_num:,} static · {dynamic_num:,} live · "
            f"you at ({stand[0]:.0f}, {stand[1]:.0f}, {stand[2]:.0f})"
        )

    def _make_simulation(self):
        """Return the simulation the world runs under."""
        base = rsc_simulation.Simulation(
            time=rsc_simulation.Time(
                dt=WORLD_DT,
                dt_softbody_and_rigidbody_update=WORLD_DT,
                dt_rigidbody_contact_and_constraint_update=WORLD_DT,
                dt_contact_update=WORLD_DT,
                is_aligned_to_wallclock=False,
            ),
            environment=rsc_simulation.Environment(gravity_acceleration=WORLD_GRAVITY),
            vision=rsc_simulation.Vision(denoise=rsc_simulation.VisionDenoiseSVGF()),
            runtime=rsc_simulation.Runtime(log_level="info"),
        )
        simulation = self.editor.get_simulation_rsc(base)
        simulation.runtime.is_paused_on_start = False
        return simulation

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

    def _make_ring_table(self):
        """Return the terrain rings as (half size, voxel size) pairs, outward."""
        from rise_origin.create.constants import VOXEL_SIZE_SCALE

        settings = self.plan.terrain_settings
        return (
            (
                settings["detail_half_size"],
                VOXEL_SIZE_SCALE[settings["detail_voxel_size"]],
            ),
            (settings["near_half_size"], VOXEL_SIZE_SCALE[settings["near_voxel_size"]]),
            (settings["far_half_size"], VOXEL_SIZE_SCALE[settings["far_voxel_size"]]),
            (settings["size"], VOXEL_SIZE_SCALE[settings["edge_voxel_size"]]),
        )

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


def main() -> None:
    """Open the world and the console and keep them talking."""
    global _RUN

    parser = argparse.ArgumentParser(description="the rise-origin world chat demo")
    parser.add_argument(
        "--quality", default="medium", choices=("low", "medium", "high")
    )
    parser.add_argument("--seed", type=int, default=7)
    parser.add_argument("--device", default="cuda:0")
    parser.add_argument("--name", default="world_chat")
    parser.add_argument(
        "--dynamics",
        default="live",
        choices=("static", "live"),
        help="static holds every scattered stone still; live lets them all go",
    )
    parser.add_argument("--width", type=int, default=1600)
    parser.add_argument("--height", type=int, default=900)
    parser.add_argument("--samples", type=int, default=4)
    parser.add_argument(
        "--max-depth", type=int, default=5, help="ray bounces; 5 shows glass"
    )
    parser.add_argument("--mcp-port", type=int, default=8765)
    parser.add_argument(
        "--run-dir",
        default=os.path.expanduser("~/.cache/rise_origin/world_chat_run"),
        help="the folder the mailbox and its pictures live in",
    )
    parser.add_argument(
        "--cache-dir",
        default=os.path.expanduser("~/.cache/rise_origin/world_demo"),
    )
    args = parser.parse_args()

    handler = logging.StreamHandler()
    handler.setFormatter(logging.Formatter("%(name)s: %(message)s"))
    for name in ("example", "world"):
        logger = logging.getLogger(name)
        logger.setLevel(logging.INFO)
        logger.addHandler(handler)

    run = WorldChatRun(args)
    _RUN = run
    try:
        run.build_world()
        logging.getLogger("world").info("mailbox at %s", run.mailbox.folder)
        run.run()
    finally:
        run.close()


if __name__ == "__main__":
    main()
