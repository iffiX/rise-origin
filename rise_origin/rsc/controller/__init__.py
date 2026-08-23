# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Controller characterizations.

A controller is the I/O endpoint that reads records and drives signals.
The local controller exchanges them with the in-process world callback.

Example::

    from rise_origin import rsc

    pilot = rsc.controller.ControllerLocal("pilot")
"""

from rise_origin import RSC_ControllerBase

from rise_origin.rsc.controller.local import ControllerLocal
from rise_origin.rsc.controller.remote import ControllerRemote

#: Abstract base of every controller characterization (carries name).
ControllerBase = RSC_ControllerBase

__all__ = ["ControllerBase", "ControllerLocal", "ControllerRemote"]
