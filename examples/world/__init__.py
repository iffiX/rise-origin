# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The world demo: a voxel valley with mountains, forest, stones, and clouds.

Importing this package registers the two demo modules the world needs and
the create catalog does not carry yet: the ground material package and the
mountain valley terrain. Everything else comes from
``rise_origin.nature.*``.
"""

from . import ground, terrain

__all__ = ["ground", "terrain"]
