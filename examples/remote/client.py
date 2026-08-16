# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Watch a world served by examples/remote/server.py.

What you'll learn:

* Point a :class:`~rise_origin.runtime.viewer.Viewer` at a remote instance with
  ``(url, username, password)`` instead of a local world.
* Read the world through the same handle a local run gives you.

Run it::

    python examples/remote/client.py
    python examples/remote/client.py --username keeper --password root
    python examples/remote/client.py --mode record --out remote.mp4
"""

import argparse

from rise_origin.runtime.viewer import Viewer


def main():
    """Parse the connection settings, connect, and show the world."""
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--url", default="rise_origin://127.0.0.1:5820", help="url of the world to watch"
    )
    parser.add_argument("--username", default="watcher", help="account to connect under")
    parser.add_argument("--password", default="secret", help="token the server asks for")
    parser.add_argument(
        "--mode",
        default="interactive",
        choices=("interactive", "record", "headless"),
        help="open a window, render an mp4, or run with neither",
    )
    parser.add_argument("--out", default="remote.mp4", help="mp4 path for record mode")
    parser.add_argument(
        "--duration", type=float, default=8.0, help="seconds to watch outside interactive mode"
    )
    args = parser.parse_args()

    viewer = Viewer(
        "remote_viewer",
        instance=(args.url, args.username, args.password),
        camera_position=(-0.6, 0.0, 0.4),
        camera_focus=(0.0, 0.0, 0.05),
    )
    if args.mode == "record":
        viewer.run_record(args.out, duration=args.duration)
    elif args.mode == "headless":
        viewer.run_headless(duration=args.duration)
    else:
        viewer.run_interactive()
    viewer.wait()


if __name__ == "__main__":
    main()
