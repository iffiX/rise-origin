# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The chat demo: a console window between a person and a live world.

The world runs in its own window while a second window carries the talk.
A line typed in the console lands in a mailbox file; whoever is listening
on the other side answers with a reply line and, when the ask is a change
to the world, with one prepared stage command. The run applies the
command to the live handle, so the world changes while it keeps running.

The stages are prepared rather than invented on the spot: each one is a
named beat with its own dials, built and cached before the recording so
that every placement on camera lands in a second or two.
"""
