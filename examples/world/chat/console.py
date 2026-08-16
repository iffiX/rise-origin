# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The console window: the talk beside the world.

One window with three parts: the transcript of what was said, a line to
type in, and a strip along the bottom naming what the world is doing right
now. A line typed here goes to the mailbox and nowhere else; whatever comes
back on the reply box lands in the transcript, text or picture, and
whatever the world reports lands there too, in a quieter voice.
"""

import html
import os
from typing import Optional

from PySide6 import QtCore, QtGui, QtWidgets

from .mailbox import EVENTS, INBOX, REPLIES, WorldMailbox

# How often the console looks for new lines (unit: ms).
POLL_MS = 120

# The colors the three voices take.
YOU_COLOR = "#ffd479"
RISE_COLOR = "#8bdcff"
EVENT_COLOR = "#7f9bb0"
PANEL_COLOR = "#0a1420"
TEXT_COLOR = "#dbe7f0"


class WorldConsolePanel(QtWidgets.QWidget):
    """The chat window over one mailbox."""

    def __init__(self, mailbox: WorldMailbox, title: str = "origin") -> None:
        """Build the window and start listening to the reply and event boxes.

        Args:
            mailbox: The mailbox this console reads and writes.
            title: The window title.
        """
        super().__init__()
        self.mailbox = mailbox
        self.is_waiting = False

        self.setWindowTitle(title)
        self.resize(560, 760)
        self.setStyleSheet(
            f"background-color: {PANEL_COLOR}; color: {TEXT_COLOR};"
            "font-family: 'Rajdhani', 'DejaVu Sans', sans-serif; font-size: 15px;"
        )

        self._transcript = QtWidgets.QTextBrowser(self)
        self._transcript.setOpenExternalLinks(False)
        self._transcript.setStyleSheet(
            "QTextBrowser { background-color: #06101a; border: 1px solid #16293c;"
            "padding: 10px; }"
        )
        self._input = QtWidgets.QLineEdit(self)
        self._input.setPlaceholderText("say something to the world")
        self._input.setStyleSheet(
            "QLineEdit { background-color: #06101a; border: 1px solid #16293c;"
            "padding: 8px; color: #ffffff; }"
        )
        self._input.returnPressed.connect(self.send_line)
        self._status = QtWidgets.QLabel("waiting for the world", self)
        self._status.setStyleSheet(f"color: {EVENT_COLOR}; padding: 4px 2px;")

        layout = QtWidgets.QVBoxLayout(self)
        layout.setContentsMargins(10, 10, 10, 8)
        layout.setSpacing(8)
        layout.addWidget(self._transcript, 1)
        layout.addWidget(self._input)
        layout.addWidget(self._status)

        self._timer = QtCore.QTimer(self)
        self._timer.timeout.connect(self.poll_mailbox)
        self._timer.start(POLL_MS)

    def send_line(self) -> None:
        """Send whatever is typed to the inbox and echo it in the transcript."""
        text = self._input.text().strip()
        if not text:
            return
        self._input.clear()
        self.mailbox.send_message(INBOX, {"kind": "said", "who": "you", "text": text})
        self.append_said("you", text)
        self.is_waiting = True

    def poll_mailbox(self) -> None:
        """Drain the reply and event boxes into the transcript."""
        for message in self.mailbox.read_new_messages(REPLIES):
            kind = message.get("kind", "said")
            if kind == "picture":
                self.append_picture(message.get("path", ""), message.get("text", ""))
            else:
                self.append_said("origin", message.get("text", ""))
            self.is_waiting = False
        for message in self.mailbox.read_new_messages(EVENTS):
            if message.get("kind") == "status":
                self.set_status(message.get("text", ""))
                continue
            self.append_event(message.get("text", ""))

    def append_said(self, who: str, text: str) -> None:
        """Add one spoken line to the transcript.

        Args:
            who: The speaker, ``"you"`` or anything else for the world side.
            text: What was said.
        """
        color = YOU_COLOR if who == "you" else RISE_COLOR
        self._append_html(
            f'<p style="margin:6px 0"><span style="color:{color}">'
            f"<b>{html.escape(who)}</b></span>&nbsp; "
            f"{html.escape(text)}</p>"
        )

    def append_picture(self, path: str, caption: str = "") -> None:
        """Add a picture to the transcript, with an optional line under it.

        Args:
            path: The image file to show.
            caption: The line printed under the picture; empty prints none.
        """
        if not path or not os.path.exists(path):
            self.append_said("origin", caption or "(the picture did not arrive)")
            return
        width = max(240, self._transcript.width() - 60)
        parts = [
            f'<p style="margin:6px 0"><span style="color:{RISE_COLOR}">'
            f"<b>origin</b></span></p>",
            f'<p style="margin:2px 0"><img src="file://{path}" width="{width}"></p>',
        ]
        if caption:
            parts.append(
                f'<p style="margin:2px 0 8px 0; color:{EVENT_COLOR}">'
                f"{html.escape(caption)}</p>"
            )
        self._append_html("".join(parts))

    def append_event(self, text: str) -> None:
        """Add one world event line to the transcript.

        Args:
            text: What the world reported.
        """
        if not text:
            return
        self._append_html(
            f'<p style="margin:2px 0; color:{EVENT_COLOR}">· {html.escape(text)}</p>'
        )

    def set_status(self, text: str) -> None:
        """Replace the strip along the bottom.

        Args:
            text: The new status line.
        """
        waiting = "   ·   rise is working" if self.is_waiting else ""
        self._status.setText(f"{text}{waiting}")

    def _append_html(self, body: str) -> None:
        """Append html to the transcript and keep the view at the bottom.

        Html goes in on a block of its own, since an insert at the end of
        the last block would run the new line into the one before it.
        """
        cursor = self._transcript.textCursor()
        cursor.movePosition(QtGui.QTextCursor.MoveOperation.End)
        if not self._transcript.document().isEmpty():
            cursor.insertBlock()
        self._transcript.setTextCursor(cursor)
        self._transcript.insertHtml(body)
        bar: Optional[QtWidgets.QScrollBar] = self._transcript.verticalScrollBar()
        if bar is not None:
            bar.setValue(bar.maximum())
