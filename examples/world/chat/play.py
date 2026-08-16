# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The operator side of the chat demo: read the chat, speak, move the world.

Nothing here reads English and nothing here answers on its own. The words
are mine, typed when I say them; this only carries them, and carries the
beats I choose to play::

    python examples/world/chat/play.py inbox
    python examples/world/chat/play.py say "I'm here, look to your left"
    python examples/world/chat/play.py do rock --set lift=6 --set size=1.6
    python examples/world/chat/play.py do '{"op": "unfreeze", "target": "last"}'
    python examples/world/chat/play.py look "what I see from your side"
    python examples/world/chat/play.py where

The named beats are starting dials for the ops the world already knows,
so a common ask is one word instead of a json line; any dial can be
overridden and any op can be written out in full.
"""

import argparse
import json
import math
import os
import sys
import time
from typing import Dict, List

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(__file__))))

from world.chat.mailbox import (  # noqa: E402
    COMMANDS,
    EVENTS,
    INBOX,
    REPLIES,
    WorldMailbox,
)
from world.chat.mcp_client import DEFAULT_ADDRESS, WorldMcpClient  # noqa: E402

DEFAULT_FOLDER = os.path.expanduser("~/.cache/rise_origin/world_chat_run")

# How long a beat waits for the world to report what it did (unit: s).
BEAT_WAIT_S = 60.0

# The cube body I show up in: its edge in voxels, its voxel edge, how far
# its proximity sense reaches, and how far under the person's eye level it
# floats (unit: m except the edge).
CUBE_SIZE = 8
CUBE_VOXEL_SIZE = 0.04
CUBE_SENSING_RADIUS = 6.0
CUBE_SINK = 0.15

# Starting dials for the ops the running world knows. Every value here is
# a dial, never a word: what gets said is typed at the time.
BEATS = {
    "marker": {"op": "marker", "lift": 1.4, "size": 0.5},
    "rock": {
        "op": "rock",
        "where": "aim",
        "lift": 6.0,
        "size": 1.4,
        "voxel_size": "5cm",
        "is_frozen": False,
    },
    "tree": {"op": "tree", "where": "aim", "kind": "oak", "height": 12.0},
    "bridge": {"op": "bridge", "under": "last", "drop": 3.0, "span": 12.0},
    # A body that was frozen and let go again stays dead, so nothing is
    # ever held: the world's own clock stops instead, matter is placed
    # while it is stopped, and letting the clock run is the drop.
    "drop": {"op": "resume"},
    "creature": {
        "op": "creature",
        "where": "aim",
        "reach": 20.0,
        "voxel_size": 0.02,
        "is_soft": True,
        "is_frozen": False,
    },
    "walk": {"op": "walk", "on": True},
    "stop": {"op": "walk", "on": False},
    "pause": {"op": "pause"},
    "resume": {"op": "resume"},
    "remove": {"op": "remove", "target": "last"},
}


class ChatPlay:
    """One running chat demo, reachable from outside its process."""

    def __init__(self, folder: str, address: str) -> None:
        """Hold the mailbox and the world's own interface.

        Args:
            folder: The run folder holding the four message boxes.
            address: The world's MCP endpoint, which pictures come through.
        """
        self.mailbox = WorldMailbox(folder)
        self.client = WorldMcpClient(address)

    def read_inbox(self, last: int = 0) -> List[Dict]:
        """Return what the person typed, oldest first.

        Args:
            last: Return only this many of the newest lines; 0 returns all.
        """
        messages = []
        with open(self.mailbox.get_box_path(INBOX), "r", encoding="utf-8") as box:
            for line in box:
                try:
                    messages.append(json.loads(line))
                except ValueError:
                    continue
        return messages[-last:] if last > 0 else messages

    def say(self, text: str) -> None:
        """Speak one line into the chat.

        Args:
            text: The line the person reads.
        """
        self.mailbox.send_message(REPLIES, {"kind": "said", "text": text})

    def play(self, command: Dict) -> str:
        """Send one beat to the world and return what it reported.

        Args:
            command: The beat, an ``op`` and its dials.
        """
        marked = time.time()
        self.mailbox.send_message(COMMANDS, command)
        return self.wait_note(marked)

    def look(self, note: str = "") -> str:
        """Put the newest frame in the chat and return where it was written.

        Args:
            note: The line printed under the picture; empty prints none.
        """
        answer = self.client.call_tool("look", {"note": note})
        return json.dumps(answer)

    def enter(self, reach: float = 3.0, side: float = 0.9) -> str:
        """Stand the cube body in front of the person and face them.

        Args:
            reach: How far along their aim the cube stands, in meters.
            side: How far to their left it stands, in meters.
        """
        view = self.client.call_tool("get_user_view")["views"][0]
        eye = view["position"]
        aim = [float(value) for value in view["aims"][0]["direction"]]
        length = math.sqrt(sum(value * value for value in aim)) or 1.0
        aim = [value / length for value in aim]
        left = [-aim[1], aim[0], 0.0]
        width = math.hypot(left[0], left[1]) or 1.0
        point = [
            eye[index] + reach * aim[index] + side * left[index] / width
            for index in range(3)
        ]
        point[2] = eye[2] - CUBE_SINK
        self.client.call_tool(
            "enable_cube_embodiment",
            {
                "position": point,
                "size": CUBE_SIZE,
                "voxel_size": CUBE_VOXEL_SIZE,
                "sensing_radius": CUBE_SENSING_RADIUS,
            },
        )
        self.client.call_tool("look_cube_at", {"point": eye, "duration": 0.0})
        return f"the cube stands at ({point[0]:.1f}, {point[1]:.1f}, {point[2]:.1f})"

    def come(self, reach: float = 1.5, side: float = 0.5, glide: float = 1.5) -> str:
        """Glide the cube in front of the person and face them.

        Args:
            reach: How far along their aim the cube ends up, in meters.
            side: How far to their left it ends up, in meters.
            glide: How long the move takes, in seconds.
        """
        view = self.client.call_tool("get_user_view")["views"][0]
        eye = [float(value) for value in view["position"]]
        aim = [float(value) for value in view["aims"][0]["direction"]]
        length = math.sqrt(sum(value * value for value in aim)) or 1.0
        aim = [value / length for value in aim]
        left = [-aim[1], aim[0], 0.0]
        width = math.hypot(left[0], left[1]) or 1.0
        point = [
            eye[index] + reach * aim[index] + side * left[index] / width
            for index in range(3)
        ]
        point[2] = eye[2] - CUBE_SINK
        self.client.call_tool(
            "teleport_cube_to", {"point": point, "duration": glide}
        )
        self.client.call_tool("look_cube_at", {"point": eye, "duration": 0.6})
        return f"the cube is at ({point[0]:.1f}, {point[1]:.1f}, {point[2]:.1f})"

    def eye(self, note: str = "") -> str:
        """Put what the cube's own eye sees in the chat.

        Args:
            note: The line printed under the picture; empty prints none.
        """
        answer = self.client.call_tool("take_cube_eye_image", {}, timeout_s=BEAT_WAIT_S)
        path = os.path.join(self.mailbox.folder, f"cube_eye_{int(time.time())}.png")
        self.client.save_image(answer, path)
        self.mailbox.send_message(
            REPLIES, {"kind": "picture", "path": path, "text": note}
        )
        return path

    def watch(
        self,
        target: str,
        radius: float = 3.5,
        period: float = 12.0,
        height: float = 1.2,
    ) -> str:
        """Send the cube around something and keep its eye on it.

        Args:
            target: The entity the cube circles and watches.
            radius: How far out it circles, in meters.
            period: How long one time around takes, in seconds.
            height: How far above the thing it circles, in meters.
        """
        found = self.client.call_tool("find_entity", {"name": target})
        spot = ChatPlay._make_entity_point(found)
        self.client.call_tool(
            "auto_cube_orbit_around",
            {"point": spot, "radius": radius, "period": period, "height": height},
        )
        return f"circling {target} at ({spot[0]:.1f}, {spot[1]:.1f}, {spot[2]:.1f})"

    def shake(self, target: str, sweep: float = 1.6, times: int = 3) -> str:
        """Swing the cube's eye either side of something, like a head shake.

        Args:
            target: The entity the swing is centered on.
            sweep: How far to either side the eye swings, in meters.
            times: How many swings.
        """
        found = self.client.call_tool("find_entity", {"name": target})
        spot = ChatPlay._make_entity_point(found)
        for step in range(times * 2):
            side = sweep if step % 2 == 0 else -sweep
            self.client.call_tool(
                "look_cube_at",
                {"point": [spot[0] + side, spot[1] - side, spot[2]], "duration": 0.25},
            )
            time.sleep(0.45)
        self.client.call_tool("look_cube_at", {"point": spot, "duration": 0.3})
        return f"shook my head at {target}"

    def where(self) -> str:
        """Return where the person stands, what they face, and how big it is."""
        return self.play({"op": "look"})

    @staticmethod
    def _make_entity_point(found: Dict) -> List[float]:
        """Return where a found entity stands, in meters.

        Args:
            found: What find_entity answered.
        """
        for part in found.get("shared", []):
            spot = part.get("data", {}).get("origin_position")
            if spot is not None:
                return [float(spot["x"]), float(spot["y"]), float(spot["z"])]
        raise RuntimeError(f"that answer carries no position: {found}")

    def wait_note(self, since: float) -> str:
        """Return the first thing the world reported after a moment.

        Args:
            since: Only reports written after this wall clock time.
        """
        path = self.mailbox.get_box_path(EVENTS)
        started = time.monotonic()
        while time.monotonic() - started < BEAT_WAIT_S:
            with open(path, "r", encoding="utf-8") as box:
                for line in box:
                    try:
                        message = json.loads(line)
                    except ValueError:
                        continue
                    if message.get("kind") == "status":
                        continue
                    if float(message.get("at", 0.0)) >= since:
                        return str(message.get("text", ""))
            time.sleep(0.2)
        return "the world said nothing back"


def main() -> None:
    """Run one command of the operator side."""
    parser = argparse.ArgumentParser(description="drive the running chat demo")
    parser.add_argument(
        "verb",
        help="'inbox', 'say', 'do', 'enter', 'eye', 'look', 'where', or 'beats'",
    )
    parser.add_argument("text", nargs="?", default="", help="the line, beat, or json")
    parser.add_argument("--folder", default=DEFAULT_FOLDER)
    parser.add_argument("--address", default=DEFAULT_ADDRESS)
    parser.add_argument("--last", type=int, default=0, help="inbox: newest lines only")
    parser.add_argument(
        "--set",
        action="append",
        default=[],
        metavar="KEY=JSON",
        help="do: override one dial of the beat",
    )
    args = parser.parse_args()

    if args.verb == "beats":
        print(json.dumps(BEATS, indent=2))
        return
    play = ChatPlay(args.folder, args.address)
    if args.verb == "inbox":
        for message in play.read_inbox(args.last):
            print(f"{message.get('who', 'you')}: {message.get('text', '')}")
        return
    if args.verb == "say":
        play.say(args.text)
        return
    if args.verb == "look":
        print(play.look(args.text))
        return
    if args.verb == "where":
        print(play.where())
        return
    if args.verb == "watch":
        print(play.watch(args.text or "chat_creature_01"))
        return
    if args.verb == "shake":
        print(play.shake(args.text or "chat_creature_01"))
        return
    if args.verb == "come":
        print(play.come(float(args.text) if args.text else 1.5))
        return
    if args.verb == "enter":
        print(play.enter())
        return
    if args.verb == "eye":
        print(play.eye(args.text))
        return
    if args.verb != "do":
        raise SystemExit(f"no verb named {args.verb!r}")

    text = args.text.strip()
    if text == "hang":
        print(play.play(BEATS["pause"]))
        print(play.play(BEATS["rock"]))
        return
    if text.startswith("{"):
        command = json.loads(text)
    elif text in BEATS:
        command = dict(BEATS[text])
    else:
        raise SystemExit(f"no beat named {text!r}; have {sorted(BEATS)}")
    for pair in args.set:
        key, _, value = pair.partition("=")
        try:
            command[key] = json.loads(value)
        except ValueError:
            command[key] = value
    print(play.play(command))


if __name__ == "__main__":
    main()
