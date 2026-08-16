# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Serve a falling-boxes world over the network.

What you'll learn:

* Open a world to remote clients with :class:`rsc.simulation.Remote`.
* Write the accounts it admits with :class:`rsc.simulation.User`.
* Choose whether a step travels raw or zstd compressed with AV1 camera color.

Run it::

    python examples/remote/server.py
    python examples/remote/server.py --encoding
"""

import argparse
import os
import sys
import time

import numpy as np

import rise_origin as rs
from rise_origin import rsc
from rise_origin import RSE_SIMULATION_USER_TYPE_ADMINISTRATOR

# Put the examples root on the path so the sibling _common module is importable.
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _common  # noqa: E402

VOXEL = 0.01
N = 8  # number of boxes


def build(address, port, is_encoding_enabled):
    """Build the falling-boxes world with its remote endpoint open.

    Args:
        address: Network address the server listens on.
        port: Network port the server listens on.
        is_encoding_enabled: Whether a step is zstd compressed with AV1 camera
            color, rather than sent raw.

    Returns:
        The :class:`rsc.World` ready to hand to the engine.
    """
    rng = np.random.default_rng(0)
    structures = []
    for i in range(N):
        size = rng.integers(3, 8, size=3)  # random box, 3-7 voxels per side
        x, y = rng.uniform(-0.12, 0.12, size=2)  # random spot above the floor
        z = 0.15 + 0.06 * i  # staggered heights so they drop in turn

        structures.append(
            rsc.entity.StructureVoxel(
                f"box{i}",
                origin_position=(float(x), float(y), float(z)),
                material_references=["rigid"],
                bodies=[
                    rsc.entity.StructureVoxelBody.box(
                        int(size[0]),
                        int(size[1]),
                        int(size[2]),
                        voxel_size=VOXEL,
                    )
                ],
            )
        )

    materials = [
        _common.MaterialSpec("rigid", color=_common.PALETTE["blue_green"], kind="rigid")
    ]
    world = _common.make_world(
        "remote_boxes",
        materials=materials,
        structures=structures,
        time=rsc.simulation.Time(is_aligned_to_wallclock=True),
    )
    world.simulation.user = rsc.simulation.User(
        authentication=rsc.simulation.UserAuthenticationConstant(
            accounts=[
                rsc.simulation.UserAuthenticationConstantAccount("watcher", "secret"),
                rsc.simulation.UserAuthenticationConstantAccount("walker", "secret"),
                rsc.simulation.UserAuthenticationConstantAccount(
                    "keeper", "root", RSE_SIMULATION_USER_TYPE_ADMINISTRATOR
                ),
            ]
        )
    )
    world.simulation.remote = rsc.simulation.Remote(
        is_enabled=True,
        bind_address=address,
        port=port,
        codec=rsc.simulation.RemoteCodec(is_encoding_enabled=is_encoding_enabled),
    )
    return world


def main():
    """Parse the endpoint settings, start the world, and serve until it ends."""
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--address", default="127.0.0.1", help="address to listen on")
    parser.add_argument("--port", type=int, default=5820, help="port to listen on")
    parser.add_argument(
        "--encoding",
        action="store_true",
        help="compress each step with zstd and encode camera color as AV1",
    )
    parser.add_argument("--device", default="cuda:0", help="device to run the world on")
    parser.add_argument(
        "--duration", type=float, default=None, help="seconds to serve, endless by default"
    )
    args = parser.parse_args()

    world = build(args.address, args.port, args.encoding)
    if args.duration is not None:
        world.simulation.runtime.max_time = args.duration

    engine = rs.RiseOrigin(args.device)
    handle, _ = engine.hello(world)

    # Waiting inside the engine holds the interpreter, so the world is polled from here and
    # Ctrl+C arrives while it runs.
    try:
        while not handle.is_end():
            time.sleep(0.1)
    except KeyboardInterrupt:
        print("Stopping.")
        handle.terminate()
        handle.wait_for_end()


if __name__ == "__main__":
    main()
