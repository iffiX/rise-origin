# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The mailbox: four line files three sides talk through.

Nothing here knows who is on the other end. A side appends one json line
to a box and reads whatever lines have appeared in the boxes it listens
to since it last looked. That is enough for a person typing in a console
window, a world applying prepared beats, and a helper watching both.

The boxes:

* ``inbox`` carries what the person typed.
* ``commands`` carries the beats the helper asks the world to play.
* ``replies`` carries what the helper says back, text or a picture.
* ``events`` carries what the world actually did, for both to read.
"""

import json
import os
import time
from typing import Dict, List

INBOX = "inbox"
COMMANDS = "commands"
REPLIES = "replies"
EVENTS = "events"

BOXES = (INBOX, COMMANDS, REPLIES, EVENTS)


class WorldMailbox:
    """Append-only json lines in one folder, one file per box."""

    def __init__(self, folder: str) -> None:
        """Open the folder the boxes live in, making it and them if new.

        Args:
            folder: The run folder holding the four box files.
        """
        self.folder = os.path.abspath(folder)
        os.makedirs(self.folder, exist_ok=True)
        self._read_offsets: Dict[str, int] = {}
        for box in BOXES:
            path = self.get_box_path(box)
            if not os.path.exists(path):
                with open(path, "w", encoding="utf-8"):
                    pass
            self._read_offsets[box] = os.path.getsize(path)

    def get_box_path(self, box: str) -> str:
        """Return the file path of one box.

        Args:
            box: The box name, one of the module's four.
        """
        if box not in BOXES:
            raise ValueError(f"box must be one of {', '.join(BOXES)}, got {box!r}")
        return os.path.join(self.folder, f"{box}.jsonl")

    def send_message(self, box: str, message: Dict) -> Dict:
        """Append one message to a box and return it as it was written.

        Args:
            box: The box to append to.
            message: The message body; a wall clock stamp is added.
        """
        stamped = dict(message)
        stamped.setdefault("at", time.time())
        line = json.dumps(stamped, ensure_ascii=False)
        with open(self.get_box_path(box), "a", encoding="utf-8") as box_file:
            box_file.write(line + "\n")
            box_file.flush()
            os.fsync(box_file.fileno())
        return stamped

    def read_new_messages(self, box: str) -> List[Dict]:
        """Return the messages appended to a box since this side last read.

        A half written line is left for the next read, so a reader never
        sees a torn message.

        Args:
            box: The box to read.
        """
        path = self.get_box_path(box)
        offset = self._read_offsets.get(box, 0)
        size = os.path.getsize(path)
        if size <= offset:
            return []
        with open(path, "r", encoding="utf-8") as box_file:
            box_file.seek(offset)
            data = box_file.read()
        keep = data.rfind("\n")
        if keep < 0:
            return []
        self._read_offsets[box] = offset + keep + 1
        messages = []
        for line in data[:keep].splitlines():
            line = line.strip()
            if not line:
                continue
            try:
                messages.append(json.loads(line))
            except json.JSONDecodeError:
                continue
        return messages

    def catch_up(self, box: str) -> None:
        """Skip whatever a box already holds, so only new lines are read.

        Args:
            box: The box to skip to the end of.
        """
        self._read_offsets[box] = os.path.getsize(self.get_box_path(box))
