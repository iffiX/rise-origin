# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The stage director: the prepared beats, played into a running world.

A beat is a small json line naming what to do and where. Nothing here
reads English; the words are turned into beats on the other side of the
mailbox, so what the world can be asked for is a short, rehearsed list
that always works and always looks the same.

Every beat that adds matter creates it through the editor, so the session
keeps a record of what stands in the world, and then hands the baked
entity to the live handle, so it appears without the world stopping.
"""

import math
from typing import Dict, List, Optional, Sequence, Tuple

from rise_origin import RQuat3rf, RS_WorldTaskDataFailed, RSE_WorldTaskState, RVec3rf
from rise_origin import create as cr
from rise_origin.rsc import entity as rsc_entity
from rise_origin.rsc import essence as rsc_essence
from rise_origin.rsc import resource as rsc_resource

from .bridge_build import BridgeBuild
from .creature_build import CreatureBuild
from .mailbox import EVENTS

# The marker cube: its own material and how wide it is. The color is a
# bright, smooth blue rather than a light, since emissive voxels leave the
# picture noisy (unit: m for the size).
MARKER_MATERIAL = "chat.marker"
MARKER_VOXEL_SIZE = 0.05
MARKER_ALBEDO = (0.36, 0.68, 0.95)
MARKER_ROUGHNESS = 0.25

# How long a live change may take before it is called failed (unit: s).
TASK_TIMEOUT_S = 20.0

# Simulated matter lives inside a tighter world range than static scenery,
# so a beat that would land outside it refuses instead (unit: m).
DYNAMIC_REACH = 950.0

# How far ahead of the person a beat's matter lands when their view meets
# the ground further out than that, or misses it (unit: m).
PLACE_REACH = 22.0


class StageDirector:
    """Plays prepared beats into one live world and remembers what it put there."""

    def __init__(
        self,
        editor: "cr.Editor",
        eye,
        mailbox,
        ring_table: Sequence[Tuple[float, float]],
        brain_name: str = "chat#brain",
    ) -> None:
        """Hold the session, the viewpoint, and the ring sizes of the ground.

        Args:
            editor: The session every added thing is created through.
            eye: The viewpoint answering where the person stands and looks.
            mailbox: The mailbox events are reported on.
            ring_table: The terrain rings as ``(half size, voxel size)``
                pairs, outward, so a placed thing can sit on the top face
                of the voxel it lands on.
            brain_name: The controller a creature's eye and touch ride.
        """
        self.editor = editor
        self.eye = eye
        self.field = eye.field
        self.mailbox = mailbox
        self.ring_table = tuple(ring_table)
        self.brain_name = brain_name
        self.handle = None
        self.creature_name = ""
        self.creature_camera_name = ""
        self.is_walking = False
        self.placed_names: List[str] = []
        self.placed_points: Dict[str, Tuple[float, float, float]] = {}
        self.settled_names: List[str] = []
        self._is_marker_material_placed = False
        self._is_bridge_material_placed = False
        self._is_creature_material_placed = False
        self._bridge_num = 0
        self._creature_num = 0

    def attach_handle(self, handle) -> None:
        """Take the live world handle every beat is applied through.

        Args:
            handle: The running world's handle.
        """
        self.handle = handle

    def play(self, command: Dict) -> str:
        """Play one beat and return the line describing what happened.

        A beat that fails reports the failure instead of raising, so one
        bad ask never takes the world down mid demo.

        Args:
            command: The beat, a dict with an ``op`` and its dials.
        """
        op = str(command.get("op", "")).strip()
        try:
            if self.handle is None:
                raise RuntimeError("the world is not running yet")
            note = self._play_op(op, command)
        except Exception as error:  # noqa: BLE001 - a demo reports, never dies
            note = f"{op or 'beat'} failed: {type(error).__name__}: {error}"
        self.mailbox.send_message(EVENTS, {"kind": "event", "text": note})
        return note

    def get_place_point(self, command: Dict) -> Tuple[float, float, float]:
        """Return where a beat wants its matter, in meters.

        ``where`` is ``"aim"`` for the ground the person looks at,
        ``"stand"`` for their own spot, or an explicit ``[x, y, z]``.
        ``lift`` raises the point after that, ``rest`` snaps it up onto
        the top face of the ground voxel it lands on, and ``reach`` is how
        far ahead an aim may land before it is brought back in.

        Args:
            command: The beat holding ``where``, ``lift``, ``rest``, and
                ``reach``.
        """
        where = command.get("where", "aim")
        if isinstance(where, (list, tuple)) and len(where) == 3:
            point = (float(where[0]), float(where[1]), float(where[2]))
        elif where == "stand":
            point = self.eye.get_stand_point()
        else:
            point = self._make_near_aim(float(command.get("reach", PLACE_REACH)))
        if command.get("rest", True):
            voxel_size = self.get_ground_voxel_size(point[0], point[1])
            point = (
                point[0],
                point[1],
                (math.floor(point[2] / voxel_size) + 1.0) * voxel_size,
            )
        return (point[0], point[1], point[2] + float(command.get("lift", 0.0)))

    def get_ground_voxel_size(self, x: float, y: float) -> float:
        """Return the terrain voxel edge under a point, in meters.

        Args:
            x: X of the point, in meters.
            y: Y of the point, in meters.
        """
        reach = max(abs(x), abs(y))
        for half_size, voxel_size in self.ring_table:
            if reach <= half_size:
                return voxel_size
        return self.ring_table[-1][1]

    def add_entities(
        self, entities: Sequence[object], rscs: Sequence[object] = ()
    ) -> None:
        """Put matter into the running world, essences and looks first.

        Args:
            entities: The entities to add.
            rscs: Essences and resources the entities need first.
        """
        instructions = [
            cr.WorldUpdateInstruction("add", rsc=rsc)
            for rsc in list(rscs) + list(entities)
        ]
        self.editor.apply_world_update(
            cr.WorldUpdate(tuple(instructions)), self.handle, timeout_s=TASK_TIMEOUT_S
        )

    def make_node_entities(self, node: "cr.Draft") -> List[object]:
        """Return one placed node's entities, posed and named for the world.

        Args:
            node: The node in the session tree to bake.
        """
        node_pose = self.editor.root.get_pose(node)
        placed = []
        for entity in node.bake_entities():
            overrides = {"name": f"{node.name}/{entity.name}"}
            if hasattr(entity, "origin_position"):
                pose = node_pose.compose(
                    cr.Pose(entity.origin_position, entity.orientation)
                )
                overrides["origin_position"] = pose.relative_position
                overrides["orientation"] = pose.orientation
            placed.append(entity.shallow_copy(**overrides))
        return placed

    def _make_near_aim(self, reach: float) -> Tuple[float, float, float]:
        """Return the ground the person looks at, brought back within reach.

        A level view over a flat valley meets the ground a long way off or
        not at all, and simulated matter has to stand near the world
        middle, so an aim landing past the reach answers with the ground
        that far along the same ray instead.

        Args:
            reach: How far ahead of the person the point may land, in
                meters.
        """
        stand = self.eye.get_stand_point()
        point = self.eye.get_aim_point()
        if math.dist(stand, point) <= reach:
            return point
        way = self.eye.forward
        length = math.sqrt(sum(value * value for value in way)) or 1.0
        near = tuple(stand[index] + reach * way[index] / length for index in range(3))
        return (near[0], near[1], self.eye.get_ground_height(near[0], near[1]))

    def _play_op(self, op: str, command: Dict) -> str:
        """Run one beat by name and return its note."""
        if op == "marker":
            return self._play_marker(command)
        if op == "rock":
            return self._play_rock(command)
        if op == "tree":
            return self._play_tree(command)
        if op == "bridge":
            return self._play_bridge(command)
        if op == "creature":
            return self._play_creature(command)
        if op == "walk":
            return self._play_walk(command)
        if op in ("freeze", "unfreeze"):
            return self._play_hold(op, command)
        if op in ("pause", "resume"):
            return self._play_run(op)
        if op == "remove":
            return self._play_remove(command)
        if op == "look":
            return self._play_look()
        raise ValueError(f"no beat named {op!r}")

    def _play_marker(self, command: Dict) -> str:
        """Stand a glowing cube where the person is looking."""
        point = self.get_place_point({**command, "lift": command.get("lift", 1.4)})
        size = float(command.get("size", 0.5))
        edge = max(1, int(round(size / MARKER_VOXEL_SIZE)))
        name = f"chat_marker_{len(self.placed_names):02d}"
        half = edge * MARKER_VOXEL_SIZE / 2.0
        marker = rsc_entity.StructureVoxel(
            name,
            origin_position=RVec3rf(point),
            material_references=[MARKER_MATERIAL],
            is_fixed=True,
            bodies=[
                rsc_entity.StructureVoxelBody.box(
                    edge,
                    edge,
                    edge,
                    voxel_size=MARKER_VOXEL_SIZE,
                    relative_origin_position=RVec3rf((-half, -half, -half)),
                )
            ],
        )
        self.add_entities([marker], self._make_marker_rscs())
        self.placed_names.append(name)
        return (
            f"a light cube stands at ({point[0]:.1f}, {point[1]:.1f}, {point[2]:.1f})"
        )

    def _play_rock(self, command: Dict) -> str:
        """Put one stone where the person is looking."""
        kind = str(command.get("kind", "granite_boulder"))
        settings = {
            "size": float(command.get("size", 1.4)),
            "seed": int(command.get("seed", 4)),
            "voxel_size": str(command.get("voxel_size", "5cm")),
        }
        point = self.get_place_point(command)
        self._check_dynamic_reach(point)
        node = self._insert(f"rise_origin.nature.rock.{kind}", settings, point)
        entities = self.make_node_entities(node)
        self.add_entities(entities)
        names = [entity.name for entity in entities]
        self.placed_names.extend(names)
        for name in names:
            self.placed_points[name] = point
        if command.get("is_frozen", True):
            for name in names:
                self._wait_task("freeze", self.handle.freeze_entity(name))
            held = ", held where it landed"
        else:
            held = ", loose"
        return (
            f"{kind} {settings['size']:.1f} m at "
            f"({point[0]:.1f}, {point[1]:.1f}, {point[2]:.1f}){held}"
        )

    def _play_tree(self, command: Dict) -> str:
        """Plant one tree where the person is looking."""
        kind = str(command.get("kind", "oak"))
        settings = {
            "height": float(command.get("height", 12.0)),
            "seed": int(command.get("seed", 1)),
            "trunk_voxel_size": str(command.get("voxel_size", "5cm")),
            "canopy_voxel_size": str(command.get("voxel_size", "5cm")),
        }
        if command.get("season"):
            settings["season"] = str(command["season"])
        point = self.get_place_point(command)
        sunk = (point[0], point[1], point[2] - float(command.get("sink", 0.4)))
        node = self._insert(f"rise_origin.nature.tree.{kind}", settings, sunk)
        entities = self.make_node_entities(node)
        self.add_entities(entities)
        for entity in entities:
            self.placed_names.append(entity.name)
            self.placed_points[entity.name] = point
        return (
            f"{kind} {settings['height']:.0f} m planted at "
            f"({point[0]:.1f}, {point[1]:.1f})"
        )

    def _play_bridge(self, command: Dict) -> str:
        """Sling a soft span on two piers, under whatever was placed last."""
        middle = self._make_bridge_middle(command)
        self._check_dynamic_reach(middle)
        self._bridge_num += 1
        name = f"chat_bridge_{self._bridge_num:02d}"
        structure, note = BridgeBuild.make_structure(
            self.field,
            name=name,
            middle=middle,
            span=float(command.get("span", 12.0)),
            width=float(command.get("width", 2.0)),
            thickness=float(command.get("thickness", 0.4)),
            turn_deg=float(
                command.get("turn_deg", self._make_facing_deg(middle) + 90.0)
            ),
            voxel_size=float(command.get("voxel_size", 0.10)),
        )
        self.add_entities([structure], self._make_bridge_rscs())
        self.placed_names.append(name)
        self.placed_points[name] = middle
        return (
            f"{note['span']:.0f} m span, {note['width']:.1f} m wide, decked at "
            f"({middle[0]:.1f}, {middle[1]:.1f}, {middle[2]:.1f}) on piers "
            f"{note['drop']:.1f} m tall; {note['voxel_num']:,} voxels"
        )

    def _make_bridge_middle(self, command: Dict) -> Tuple[float, float, float]:
        """Return where a span's deck top goes, in meters."""
        under = command.get("under")
        drop = float(command.get("drop", 3.0))
        if under:
            name = self.placed_names[-1] if under == "last" else str(under)
            point = self.placed_points.get(name)
            if point is None:
                raise ValueError(f"nothing named {name!r} to hang a span under")
            return (point[0], point[1], point[2] - drop)
        point = self.get_place_point({**command, "rest": False})
        return (point[0], point[1], point[2] + float(command.get("lift", 3.0)))

    def _check_dynamic_reach(self, point) -> None:
        """Refuse a simulated placement outside the engine's dynamic range."""
        reach = max(abs(point[0]), abs(point[1]))
        if reach > DYNAMIC_REACH:
            raise ValueError(
                f"simulated matter has to sit inside {DYNAMIC_REACH:g} m of the "
                f"world middle, and that point is {reach:.0f} m out"
            )

    def _make_bridge_rscs(self) -> List[object]:
        """Return the span's materials the first time one is asked for."""
        if self._is_bridge_material_placed:
            return []
        self._is_bridge_material_placed = True
        return BridgeBuild.make_material_rscs()

    def _play_creature(self, command: Dict) -> str:
        """Stand the four legged walker with the glass eye on the ground."""
        point = self.get_place_point(command)
        self._check_dynamic_reach(point)
        self._creature_num += 1
        name = f"chat_creature_{self._creature_num:02d}"
        camera_name = f"{name}_eye"
        is_soft = bool(command.get("is_soft", False))
        creature, camera, note = CreatureBuild.make_structure(
            name=name,
            camera_name=camera_name,
            controller_name=self.brain_name,
            stand=point,
            voxel_size=float(command.get("voxel_size", 0.05)),
            turn_deg=float(command.get("turn_deg", self._make_facing_deg(point))),
            is_soft=is_soft,
        )
        self.add_entities([creature, camera], self._make_creature_rscs(is_soft))
        self.placed_names.append(name)
        self.placed_points[name] = point
        self.creature_name = name
        self.creature_camera_name = camera_name
        if command.get("is_frozen", False):
            self._wait_task("freeze", self.handle.freeze_entity(name))
            held = ", held still"
        else:
            held = ", on its own legs"
        return (
            f"{name}: {note['length']:.1f} m long on {note['joint_num']} joints, "
            f"eye behind tinted glass, standing at "
            f"({point[0]:.1f}, {point[1]:.1f}, {point[2]:.1f}){held}"
        )

    def _play_walk(self, command: Dict) -> str:
        """Start or stop the creature's trot."""
        self.is_walking = bool(command.get("on", True))
        if not self.creature_name:
            return "no creature to walk yet"
        if self.is_walking:
            self._wait_task("unfreeze", self.handle.unfreeze_entity(self.creature_name))
            return f"{self.creature_name} starts trotting"
        return f"{self.creature_name} stops"

    def _make_facing_deg(self, point) -> float:
        """Return the way something at a point should face to meet the eye."""
        stand = self.eye.get_stand_point()
        return math.degrees(math.atan2(stand[1] - point[1], stand[0] - point[0]))

    def _make_creature_rscs(self, is_soft: bool) -> List[object]:
        """Return the creature's materials the first time one is asked for."""
        if self._is_creature_material_placed:
            return []
        self._is_creature_material_placed = True
        return CreatureBuild.make_material_rscs(is_soft)

    def _play_hold(self, op: str, command: Dict) -> str:
        """Freeze or let go of one thing, the last thing, or everything."""
        target = command.get("target", "last")
        names = self._resolve_targets(target)
        if not names:
            return f"{op}: nothing named {target!r} to hold"
        for name in names:
            task = (
                self.handle.freeze_entity(name)
                if op == "freeze"
                else self.handle.unfreeze_entity(name)
            )
            self._wait_task(op, task)
        held = "held" if op == "freeze" else "let go"
        if len(names) == 1:
            return f"{names[0]} {held}"
        return f"{len(names)} things {held}"

    def _play_run(self, op: str) -> str:
        """Stop or start the world's clock."""
        if op == "pause":
            self.handle.pause()
            return "the world holds still"
        self.handle.resume()
        return "the world runs"

    def _play_remove(self, command: Dict) -> str:
        """Take one thing back out of the world."""
        names = self._resolve_targets(command.get("target", "last"))
        if not names:
            return "nothing to take away"
        for name in names:
            self._wait_task("remove", self.handle.remove_entity(name))
            if name in self.placed_names:
                self.placed_names.remove(name)
        return f"{', '.join(names)} taken away"

    def _play_look(self) -> str:
        """Report where the person stands and what they are looking at."""
        stand = self.eye.get_stand_point()
        aim = self.eye.get_aim_point()
        static_num = int(self.handle.get_info("world_static_voxel_num") or 0)
        dynamic_num = int(self.handle.get_info("world_dynamic_voxel_num") or 0)
        gap = math.dist(stand, aim)
        return (
            f"eye at ({stand[0]:.1f}, {stand[1]:.1f}, {stand[2]:.1f}), ground ahead at "
            f"({aim[0]:.1f}, {aim[1]:.1f}, {aim[2]:.1f}) {gap:.0f} m out; "
            f"{static_num:,} static and {dynamic_num:,} live voxels"
        )

    def _insert(self, module: str, settings: Dict, point) -> "cr.Draft":
        """Create one module draft and place it in the session at a point."""
        draft = self.editor.create(module, settings)
        turn = float(settings.get("seed", 0)) * 1.7
        pose = cr.Pose(
            RVec3rf(point),
            RQuat3rf((0.0, 0.0, math.sin(turn * 0.5), math.cos(turn * 0.5))),
        )
        self.editor.insert(draft, pose)
        return draft

    def _resolve_targets(self, target) -> List[str]:
        """Return the world entity names one target word stands for."""
        if isinstance(target, (list, tuple)):
            return [str(name) for name in target]
        target = str(target)
        if target == "last":
            return self.placed_names[-1:]
        if target == "all":
            return list(dict.fromkeys(self.settled_names + self.placed_names))
        if target == "settled":
            return list(self.settled_names)
        if target == "placed":
            return list(self.placed_names)
        return [target]

    def _make_marker_rscs(self) -> List[object]:
        """Return the marker's material the first time one is asked for."""
        if self._is_marker_material_placed:
            return []
        self._is_marker_material_placed = True
        return [
            rsc_resource.TextureConstant(
                f"{MARKER_MATERIAL}#albedo", value=MARKER_ALBEDO
            ),
            rsc_resource.TextureConstant(
                f"{MARKER_MATERIAL}#rm", value=(MARKER_ROUGHNESS, 0.0, 0.0)
            ),
            rsc_essence.Material(MARKER_MATERIAL),
            rsc_essence.MaterialPhysicalPropertyFixed(
                f"{MARKER_MATERIAL}#fixed", material_reference=MARKER_MATERIAL
            ),
            rsc_essence.MaterialOpticalPropertySimpleMicrofacet(
                f"{MARKER_MATERIAL}#optic",
                material_reference=MARKER_MATERIAL,
                albedo_texture_reference=f"{MARKER_MATERIAL}#albedo",
                roughness_metalness_texture_reference=f"{MARKER_MATERIAL}#rm",
            ),
        ]

    @staticmethod
    def _wait_task(name: str, task) -> None:
        """Wait on one world task and raise with the engine's words if it fails."""
        state = task.wait_for(TASK_TIMEOUT_S)
        if state == RSE_WorldTaskState.RSE_WORLD_TASK_PENDING:
            raise RuntimeError(
                f"'{name}' stayed pending past {TASK_TIMEOUT_S:g} s; a paused world "
                "applies changes only once it runs again"
            )
        data = task.get()
        if isinstance(data, RS_WorldTaskDataFailed):
            raise RuntimeError(f"'{name}' failed: {data.error}")
