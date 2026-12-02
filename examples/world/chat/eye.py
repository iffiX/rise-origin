# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Where the person stands and what ground they are looking at.

The world itself publishes this. A faculty that carries a person, the
desktop camera or the headset, puts a user view on a shared channel, and
the MCP door hands it over as one view per faculty with aims named
``vision``, ``left_hand``, and ``right_hand``. An aim carries where the
ray starts, which way it goes, and the point it ends at, so both questions
this class answers are already measured by the engine.

Two roads stand behind it, in case a run has no door open: the camera
entity's pose read off the running world, and a march along the view ray
against the same terrain field the ground was cut from.
"""

import math
from typing import Optional, Tuple

import numpy as np

from rise_origin import RS_WorldCameraPerspectiveSignal

# How the march walks the view ray: the first stride, how far it may reach,
# and how many halving steps sharpen the hit (unit: m).
MARCH_STEP = 0.75
MARCH_REACH = 260.0
MARCH_REFINE_NUM = 12


class WorldEye:
    """The live camera pose, and the ground it points at."""

    def __init__(self, field, controller_name: str) -> None:
        """Hold the landscape and the controller the camera publishes on.

        Args:
            field: The terrain field the view ray is marched against.
            controller_name: The camera controller's name in the world.
        """
        self.field = field
        self.controller_name = controller_name
        self.position: Tuple[float, float, float] = (0.0, 0.0, 0.0)
        self.forward: Tuple[float, float, float] = (1.0, 0.0, 0.0)
        self.is_known = False
        self.hit_point: Optional[Tuple[float, float, float]] = None
        self.seen_names: Tuple[str, ...] = ()

    def read_view(self, client, aim_name: str = "vision") -> bool:
        """Take the viewpoint off the world's own user view channel.

        Args:
            client: The MCP client of the running world.
            aim_name: Which aim to follow; the desktop camera publishes
                ``"vision"`` and a headset adds the two hands.
        """
        try:
            answer = client.call_tool("get_user_view", {}, timeout_s=2.0)
        except Exception:  # noqa: BLE001 - a closed door is not an error here
            return False
        if not isinstance(answer, dict):
            return False
        for view in answer.get("views", []):
            for aim in view.get("aims", []):
                if aim.get("name") != aim_name:
                    continue
                if not (aim.get("is_valid", aim.get("valid", False))):
                    continue
                origin = WorldEye._make_triple(aim.get("origin", view.get("position")))
                way = WorldEye._make_triple(aim.get("direction"))
                if origin is None or way is None:
                    continue
                self.position = origin
                self.forward = way
                self.hit_point = WorldEye._make_triple(aim.get("position"))
                self.is_known = True
                return True
        return False

    def read_handle(self, handle, camera_name: str) -> bool:
        """Take the camera pose off the running world, if it carries one.

        Args:
            handle: The live world handle.
            camera_name: The camera entity's name in the world.
        """
        try:
            found = handle.find_entity(camera_name).get()
        except Exception:  # noqa: BLE001 - a missing camera is not an error here
            return False
        entity = getattr(found, "value", found)
        spot = getattr(entity, "origin_position", None)
        turn = getattr(entity, "orientation", None)
        if spot is None or turn is None:
            return False
        self.position = (float(spot.x), float(spot.y), float(spot.z))
        self.forward = WorldEye._make_forward(turn)
        self.is_known = True
        return True

    def read_controllers(self, controllers) -> None:
        """Take the camera pose off the controller signal, if it is there.

        Args:
            controllers: The controller list a world callback receives.
        """
        self.seen_names = tuple(controller.name() for controller in controllers)
        for controller in controllers:
            if controller.name() != self.controller_name:
                continue
            for signal in controller.signals():
                if not isinstance(signal, RS_WorldCameraPerspectiveSignal):
                    continue
                positions = signal.position_signals().position().numpy()
                orientations = signal.orientation_signals().orientation().numpy()
                if len(positions) < 1 or len(orientations) < 1:
                    continue
                spot = positions[0]
                turn = orientations[0]
                self.position = (float(spot.x), float(spot.y), float(spot.z))
                self.forward = WorldEye._make_forward(turn)
                self.is_known = True
                return

    def get_stand_point(self) -> Tuple[float, float, float]:
        """Return where the person's eye is, in meters."""
        return self.position

    def get_aim_point(self, reach: float = MARCH_REACH) -> Tuple[float, float, float]:
        """Return the ground point the person is looking at, in meters.

        Marches the view ray until it passes under the ground, then halves
        in on the crossing. A ray that never meets the ground answers with
        the ground under the far end of its reach, so a look at the sky
        still lands somewhere sensible.

        Args:
            reach: How far along the ray to look, in meters.
        """
        if self.hit_point is not None:
            return self.hit_point
        origin = np.asarray(self.position, dtype=np.float64)
        way = np.asarray(self.forward, dtype=np.float64)
        length = float(np.linalg.norm(way))
        way = way / length if length > 1e-9 else np.array([1.0, 0.0, 0.0])
        near, far = 0.0, 0.0
        walked = MARCH_STEP
        is_hit = False
        while walked <= reach:
            point = origin + way * walked
            if point[2] <= self._get_height(point[0], point[1]):
                far = walked
                is_hit = True
                break
            near = walked
            walked += MARCH_STEP * (1.0 + walked * 0.05)
        if not is_hit:
            point = origin + way * reach
            return (
                float(point[0]),
                float(point[1]),
                self._get_height(point[0], point[1]),
            )
        for _ in range(MARCH_REFINE_NUM):
            middle = 0.5 * (near + far)
            point = origin + way * middle
            if point[2] <= self._get_height(point[0], point[1]):
                far = middle
            else:
                near = middle
        point = origin + way * far
        return (float(point[0]), float(point[1]), self._get_height(point[0], point[1]))

    def get_ground_height(self, x: float, y: float) -> float:
        """Return the ground height under a point, in meters.

        Args:
            x: X of the point, in meters.
            y: Y of the point, in meters.
        """
        return self._get_height(x, y)

    def _get_height(self, x: float, y: float) -> float:
        """Return the field's height at one point."""
        return float(self.field.get_height(np.array([x]), np.array([y]))[0])

    @staticmethod
    def _make_triple(value) -> Optional[Tuple[float, float, float]]:
        """Return a three vector from a json list or an x, y, z object."""
        if value is None:
            return None
        if isinstance(value, dict):
            if not all(key in value for key in ("x", "y", "z")):
                return None
            return (float(value["x"]), float(value["y"]), float(value["z"]))
        if isinstance(value, (list, tuple)) and len(value) >= 3:
            return (float(value[0]), float(value[1]), float(value[2]))
        return None

    @staticmethod
    def _make_forward(turn) -> Tuple[float, float, float]:
        """Return the way a camera orientation looks, as a unit vector.

        The engine's camera looks along its own +X, so the forward way is
        that direction turned by the pose.
        """
        x, y, z, w = float(turn.x), float(turn.y), float(turn.z), float(turn.w)
        length = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
        x, y, z, w = x / length, y / length, z / length, w / length
        return (
            1.0 - 2.0 * (y * y + z * z),
            2.0 * (x * y + z * w),
            2.0 * (x * z - y * w),
        )

    @staticmethod
    def make_aim_note(
        position: Tuple[float, float, float],
        aim: Tuple[float, float, float],
        slope_deg: Optional[float] = None,
    ) -> str:
        """Return a short line naming where a person stands and looks.

        Args:
            position: Where the eye is, in meters.
            aim: The ground point the eye looks at, in meters.
            slope_deg: The grade at the aim point; None leaves it out.
        """
        gap = math.dist(position, aim)
        note = (
            f"you stand at ({position[0]:.1f}, {position[1]:.1f}, {position[2]:.1f}) "
            f"looking at ({aim[0]:.1f}, {aim[1]:.1f}, {aim[2]:.1f}), {gap:.0f} m out"
        )
        if slope_deg is not None:
            note += f", ground grade {slope_deg:.0f} deg"
        return note
