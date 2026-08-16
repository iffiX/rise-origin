# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Remote controller: routes records and signals to the one remote sink."""

from rise_origin import RSC_ControllerRemote

__all__ = ["ControllerRemote"]


class ControllerRemote(RSC_ControllerRemote):
    """Delivers its routed records to, and reads its signals from, the one remote sink.

    Records naming this controller in their ``target_controller_reference`` are
    bundled and sent to the connected client each step; signals naming this
    controller in their ``source_controller_reference`` are driven by what the
    client sends back.

    Args:
        name: Unique controller name referenced by records and signals.
    """

    def __init__(self, name: str) -> None:
        super().__init__()
        self.name = name
