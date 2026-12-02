# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""Tests for a world served over the network, and for the accounts that reach it.

The tests walk what a connection is, in order:

1. Serving a world, where a client is admitted or refused by its account.
2. Reading a served world through the connection, which mirrors its status and log.
3. Holding objects, where an account holds what it made and gets it back on return.
4. Colliding on a name, where the account that does not hold it is refused.
5. Ending a connection, which leaves the world it served running.
6. A connection that cannot be made, which leaves the engine free to try again.
7. Staying in step, where every client is stepped whether or not it holds a controller.
8. Transactions, which land all at once, let a read through, and hide what they change.
9. Ending badly, where a world that ends is heard and a connection that is cut is told apart.
10. Two clients at once, where each is stepped with what it holds and neither reaches the other.
11. Encoding cameras, where every camera of a step is packed at once.
12. Securing the connection, where the endpoint signs its own certificate.
13. Failing by kind, where a refusal keeps its reason and an ended world raises as closed.
14. Refusing bad bytes, where a frame the server cannot trust costs it one client.
15. Handing an account over, where the next client under it waits for the last one to go.
16. Sharing the process, where clients cost no world and a second world is refused.

Server and client run in the same process over the loopback address, so a test
costs a socket rather than a second interpreter. Every world is paced to the wall
clock and holds a couple of voxels, so a whole run is a few seconds. Each test
opens its own server on its own port; there are no shared fixtures by design,
matching the local tests.
"""

import socket
import struct
import threading
import time

import pytest

import rise_origin as rs
from rise_origin import rsc

URL = "rise_origin://127.0.0.1:{}"
TLS_URL = "rise_origin_tls://127.0.0.1:{}"


def _make_world(
    name,
    port,
    accounts,
    control_timeout_seconds=5.0,
    heartbeat_timeout_seconds=30.0,
    is_encoding_enabled=False,
    is_tls_enabled=False,
):
    """Build a two-voxel world served on a port, admitting the given accounts."""
    return rsc.World(
        name,
        essences=[
            rsc.essence.Material("m"),
            rsc.essence.MaterialPhysicalPropertyRigid(
                "mp", material_reference="m", density=1000.0
            ),
        ],
        entities=[
            rsc.entity.StructureVoxel(
                "cube",
                origin_position=(0.0, 0.0, 0.2),
                material_references=["m"],
                bodies=[rsc.entity.StructureVoxelBody.box(2, 2, 2, voxel_size=0.01)],
            )
        ],
        simulation=rsc.simulation.Simulation(
            time=rsc.simulation.Time(is_aligned_to_wallclock=True),
            user=rsc.simulation.User(
                authentication=rsc.simulation.UserAuthenticationConstant(
                    accounts=accounts
                )
            ),
            remote=rsc.simulation.Remote(
                is_enabled=True,
                bind_address="127.0.0.1",
                port=port,
                control_timeout_seconds=control_timeout_seconds,
                heartbeat_timeout_seconds=heartbeat_timeout_seconds,
                codec=rsc.simulation.RemoteCodec(
                    is_encoding_enabled=is_encoding_enabled
                ),
                security=rsc.simulation.RemoteSecurity(is_tls_enabled=is_tls_enabled),
            ),
            runtime=rsc.simulation.Runtime(max_time=300.0, log_level="warn"),
        ),
    )


def _waitFor(is_ready, timeout_seconds=5.0):
    """Wait until the check passes, and return whether it did."""
    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        if is_ready():
            return True
        time.sleep(0.01)
    return is_ready()


def _make_voxel(name, x):
    """Build a one-voxel entity at a place along x."""
    return rsc.entity.StructureVoxel(
        name,
        origin_position=(x, 0.0, 0.2),
        material_references=["m"],
        bodies=[rsc.entity.StructureVoxelBody.box(1, 1, 1, voxel_size=0.01)],
    )


def _is_found(task):
    """Wait for a find and answer whether the world found what was asked for."""
    task.wait()
    return task.state() == rs.RSE_WORLD_TASK_SUCCESS


class _Relay:
    """One connection passed on to a served world, which can be cut from outside."""

    def __init__(self, port, target_port):
        self._listener = socket.create_server(("127.0.0.1", port))
        self._sockets = []
        self._target_port = target_port
        self._thread = threading.Thread(target=self._serve, daemon=True)
        self._thread.start()

    def _serve(self):
        near, _ = self._listener.accept()
        far = socket.create_connection(("127.0.0.1", self._target_port))
        self._sockets = [near, far]
        threading.Thread(target=self._pump, args=(near, far), daemon=True).start()
        threading.Thread(target=self._pump, args=(far, near), daemon=True).start()

    @staticmethod
    def _pump(source, target):
        try:
            while True:
                data = source.recv(65536)
                if not data:
                    break
                target.sendall(data)
        except OSError:
            pass

    def cut(self):
        """Close both ends at once."""
        for one in self._sockets:
            try:
                one.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
            one.close()
        self._listener.close()


def _account(name, password, type=None):
    """Build one account the served world admits."""
    if type is None:
        return rsc.simulation.UserAuthenticationConstantAccount(name, password)
    return rsc.simulation.UserAuthenticationConstantAccount(name, password, type)


# ---------------------------------------------------------------------------
# 1. Serving a world, and who is admitted
# ---------------------------------------------------------------------------


def test_account_in_the_table_is_admitted():
    port = 5931
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("admit", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, callback = client.connect(URL.format(port), "watcher", "secret")
        try:
            assert handle.name() == "admit"
            assert callback is not None
        finally:
            client.stop()
    finally:
        server.stop()


def test_wrong_password_is_refused():
    port = 5932
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("password", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        with pytest.raises(Exception):
            client.connect(URL.format(port), "watcher", "wrong")
    finally:
        server.stop()


def test_unknown_account_is_refused():
    port = 5933
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("unknown", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        with pytest.raises(Exception):
            client.connect(URL.format(port), "nobody", "secret")
    finally:
        server.stop()


def test_a_refusal_says_why():
    port = 5980
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("reason", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        with pytest.raises(Exception) as refusal:
            client.connect(URL.format(port), "watcher", "wrong")

        # The server answers the hello with its reason before it closes, so the client repeats it
        # rather than saying only that the handshake failed.
        assert "watcher" in str(refusal.value)
    finally:
        server.stop()


def test_administrator_is_admitted():
    port = 5934
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "administrator",
            port,
            [
                _account("watcher", "secret"),
                _account(
                    "keeper",
                    "root",
                    rs.RSE_SIMULATION_USER_TYPE_ADMINISTRATOR,
                ),
            ],
        )
    )
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "keeper", "root")
        try:
            assert handle.name() == "administrator"
        finally:
            client.stop()
    finally:
        server.stop()


def test_moving_the_whole_world_is_administrator_only():
    port = 5981
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "moving",
            port,
            [
                _account("watcher", "secret"),
                _account("keeper", "root", rs.RSE_SIMULATION_USER_TYPE_ADMINISTRATOR),
            ],
        )
    )
    try:
        watcher = rs.RiseOrigin("cpu")
        watcher_handle, _ = watcher.connect(URL.format(port), "watcher", "secret")
        try:
            refused = watcher_handle.pause()
            refused.wait()
            assert (
                refused.get_data().value.reason == rs.RSE_WORLD_TASK_FAIL_NOT_PERMITTED
            )
            with pytest.raises(rs.RS_InvalidAccessException):
                refused.get()

            keeper = rs.RiseOrigin("cpu")
            keeper_handle, _ = keeper.connect(URL.format(port), "keeper", "root")
            try:
                keeper_handle.pause()
                assert _waitFor(
                    lambda: keeper_handle.get_status() == rs.RSE_WORLD_PAUSED
                )
                keeper_handle.resume()
            finally:
                keeper.stop()
        finally:
            watcher.stop()
    finally:
        server.stop()


# ---------------------------------------------------------------------------
# 2. Reading a served world through the connection
# ---------------------------------------------------------------------------


def test_connection_mirrors_the_world_state():
    port = 5935
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "state",
            port,
            [_account("keeper", "root", rs.RSE_SIMULATION_USER_TYPE_ADMINISTRATOR)],
        )
    )
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "keeper", "root")
        try:
            assert handle.is_end() is False
            assert handle.is_local() is False
            assert handle.is_valid() is True
            # The name comes with the hello, the info with a frame of its own after it.
            assert handle.name() == "state"
            assert _waitFor(lambda: handle.get_info("device_name") != "")
            assert handle.get_info("nothing") == ""
            # The whole world is read by an administrator only.
            assert handle.get_world().get().name == "state"
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_client_joining_late_reads_a_long_log():
    port = 6001
    server = rs.RiseOrigin("cpu")
    server_handle, _ = server.hello(
        _make_world("long_log", port, [_account("watcher", "secret")])
    )
    try:
        # Every refused add posts one message. Together the messages are larger than a hello may
        # be, so they reach the client outside it.
        message_num = 100
        long_name = "far_" + "x" * 800
        for _ in range(message_num):
            server_handle.add_entity(_make_voxel(long_name, 1500.0)).wait()
        assert len(server_handle.get_messages_matching()) == message_num

        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            # The messages follow the hello, so they arrive after connect has returned.
            assert _waitFor(lambda: len(handle.get_messages_matching()) == message_num)
            messages = handle.get_messages_matching()
            assert all(long_name in message.text for message in messages)
        finally:
            client.stop()
    finally:
        server.stop()


def test_connection_finds_an_entity_by_name_and_gid():
    port = 5936
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("names", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            gid = handle.find_entity_gid("cube").get()
            assert handle.find_entity_name(gid).get() == "cube"
            assert not _is_found(handle.find_entity_gid("absent"))
        finally:
            client.stop()
    finally:
        server.stop()


# ---------------------------------------------------------------------------
# 3. Holding objects across a connection
# ---------------------------------------------------------------------------


def test_account_holds_only_what_it_made():
    port = 5937
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("holding", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            assert list(handle.get_owned_characterization_names().get().entities) == []
            handle.add_entity(
                rsc.entity.StructureVoxel(
                    "mine",
                    origin_position=(0.1, 0.0, 0.2),
                    material_references=["m"],
                    bodies=[
                        rsc.entity.StructureVoxelBody.box(1, 1, 1, voxel_size=0.01)
                    ],
                )
            ).wait()
            assert list(handle.get_owned_characterization_names().get().entities) == [
                "mine"
            ]
            assert "cube" in list(
                handle.get_world_characterization_names().get().entities
            )
        finally:
            client.stop()
    finally:
        server.stop()


def test_administrator_holds_only_what_it_made():
    port = 5938
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "administrator_holding",
            port,
            [
                _account("watcher", "secret"),
                _account("keeper", "root", rs.RSE_SIMULATION_USER_TYPE_ADMINISTRATOR),
            ],
        )
    )
    try:
        watcher = rs.RiseOrigin("cpu")
        watcher_handle, _ = watcher.connect(URL.format(port), "watcher", "secret")
        watcher_handle.add_entity(
            rsc.entity.StructureVoxel(
                "watchers",
                origin_position=(0.1, 0.0, 0.2),
                material_references=["m"],
                bodies=[rsc.entity.StructureVoxelBody.box(1, 1, 1, voxel_size=0.01)],
            )
        ).wait()
        try:
            keeper = rs.RiseOrigin("cpu")
            keeper_handle, _ = keeper.connect(URL.format(port), "keeper", "root")
            try:
                # An administrator may change anything but holds only what it made itself.
                assert (
                    list(
                        keeper_handle.get_owned_characterization_names().get().entities
                    )
                    == []
                )
                assert "watchers" in list(
                    keeper_handle.get_modifiable_characterization_names().get().entities
                )
            finally:
                keeper.stop()
        finally:
            watcher.stop()
    finally:
        server.stop()


def test_account_holds_every_kind_it_made():
    port = 5958
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("kinds", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            handle.add_essence(rsc.essence.Material("mine_m")).wait()
            handle.add_entity(_make_voxel("mine", 0.1)).wait()
            handle.add_controller(rsc.controller.ControllerLocal("mine_c")).wait()
            handle.add_record(
                rsc.record.IntersectRegionSphere(
                    "mine_r", radius=0.1, target_controller_reference="mine_c"
                )
            ).wait()
            handle.add_signal(
                rsc.signal.Force(
                    "mine_s",
                    structure_name="mine",
                    source_controller_reference="mine_c",
                    body_sid=0,
                    segment_bid=0,
                )
            ).wait()

            owned = handle.get_owned_characterization_names().get()
            assert list(owned.essences) == ["mine_m"]
            assert list(owned.entities) == ["mine"]
            assert list(owned.controllers) == ["mine_c"]
            assert list(owned.records) == ["mine_r"]
            assert list(owned.signals) == ["mine_s"]
        finally:
            client.stop()
    finally:
        server.stop()


def test_leaving_removes_what_the_account_held():
    port = 5959
    server = rs.RiseOrigin("cpu")
    server_handle, _ = server.hello(
        _make_world("remove_on_leave", port, [_account("watcher", "secret")])
    )
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        handle.add_entity(_make_voxel("left", 0.1)).wait()
        assert _is_found(server_handle.find_entity_gid("left"))

        client.stop()
        assert _waitFor(lambda: not _is_found(server_handle.find_entity_gid("left")))
        assert "cube" in list(
            server_handle.get_world_characterization_names().get().entities
        )
    finally:
        server.stop()


def test_leaving_removes_every_kind_the_account_held():
    port = 5960
    server = rs.RiseOrigin("cpu")
    server_handle, _ = server.hello(
        _make_world("remove_kinds_on_leave", port, [_account("watcher", "secret")])
    )
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        handle.add_essence(rsc.essence.Material("mine_m")).wait()
        handle.add_entity(_make_voxel("mine", 0.1)).wait()
        handle.add_controller(rsc.controller.ControllerLocal("mine_c")).wait()
        handle.add_record(
            rsc.record.IntersectRegionSphere(
                "mine_r", radius=0.1, target_controller_reference="mine_c"
            )
        ).wait()
        handle.add_signal(
            rsc.signal.Force(
                "mine_s",
                structure_name="mine",
                source_controller_reference="mine_c",
                body_sid=0,
                segment_bid=0,
            )
        ).wait()
        client.stop()

        def is_gone():
            names = server_handle.get_world_characterization_names().get()
            return (
                "mine_m" not in list(names.essences)
                and "mine" not in list(names.entities)
                and "mine_c" not in list(names.controllers)
                and "mine_r" not in list(names.records)
                and "mine_s" not in list(names.signals)
            )

        assert _waitFor(is_gone)
    finally:
        server.stop()


def test_a_returning_account_starts_empty():
    port = 5949
    server = rs.RiseOrigin("cpu")
    server_handle, _ = server.hello(
        _make_world("return_empty", port, [_account("watcher", "secret")])
    )
    try:
        first = rs.RiseOrigin("cpu")
        handle, _ = first.connect(URL.format(port), "watcher", "secret")
        handle.add_entity(_make_voxel("left", 0.1)).wait()
        first.stop()
        assert _waitFor(lambda: not _is_found(server_handle.find_entity_gid("left")))

        second = rs.RiseOrigin("cpu")
        handle, _ = second.connect(URL.format(port), "watcher", "secret")
        try:
            assert list(handle.get_owned_characterization_names().get().entities) == []
            task = handle.add_entity(_make_voxel("left", 0.1))
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        finally:
            second.stop()
    finally:
        server.stop()


def test_another_account_can_take_a_left_name():
    port = 5961
    server = rs.RiseOrigin("cpu")
    server_handle, _ = server.hello(
        _make_world(
            "take_left_name",
            port,
            [_account("watcher", "secret"), _account("walker", "secret")],
        )
    )
    try:
        first = rs.RiseOrigin("cpu")
        handle, _ = first.connect(URL.format(port), "watcher", "secret")
        handle.add_entity(_make_voxel("left", 0.1)).wait()
        first.stop()
        assert _waitFor(lambda: not _is_found(server_handle.find_entity_gid("left")))

        rival = rs.RiseOrigin("cpu")
        handle, _ = rival.connect(URL.format(port), "walker", "secret")
        try:
            task = handle.add_entity(_make_voxel("left", 0.1))
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
            assert list(handle.get_owned_characterization_names().get().entities) == [
                "left"
            ]
        finally:
            rival.stop()
    finally:
        server.stop()


def test_a_leaving_administrator_is_removed_too():
    port = 5964
    server = rs.RiseOrigin("cpu")
    server_handle, _ = server.hello(
        _make_world(
            "administrator_leaves",
            port,
            [_account("keeper", "secret", rs.RSE_SIMULATION_USER_TYPE_ADMINISTRATOR)],
        )
    )
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "keeper", "secret")
        handle.add_entity(_make_voxel("left", 0.1)).wait()
        client.stop()
        assert _waitFor(lambda: not _is_found(server_handle.find_entity_gid("left")))
        assert "cube" in list(
            server_handle.get_world_characterization_names().get().entities
        )
    finally:
        server.stop()


def test_building_on_another_account_is_refused():
    port = 5962
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "build_on_other",
            port,
            [_account("watcher", "secret"), _account("walker", "secret")],
        )
    )
    try:
        holder = rs.RiseOrigin("cpu")
        holder_handle, _ = holder.connect(URL.format(port), "watcher", "secret")
        try:
            holder_handle.add_controller(rsc.controller.ControllerLocal("mine_c")).wait()

            builder = rs.RiseOrigin("cpu")
            builder_handle, _ = builder.connect(URL.format(port), "walker", "secret")
            try:
                refused = builder_handle.add_record(
                    rsc.record.IntersectRegionSphere(
                        "on_other", radius=0.1, target_controller_reference="mine_c"
                    )
                )
                refused.wait()
                assert refused.state() == rs.RSE_WORLD_TASK_FAIL
                refusal = refused.get_data().value
                assert "held by user 'watcher'" in refusal.error
                assert refusal.reason == rs.RSE_WORLD_TASK_FAIL_NOT_HELD
            finally:
                builder.stop()
        finally:
            holder.stop()
    finally:
        server.stop()


def test_root_cannot_be_connected_as():
    port = 5963
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("root_name", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        with pytest.raises(Exception) as refusal:
            client.connect(URL.format(port), "root", "")
        assert "root" in str(refusal.value)
    finally:
        server.stop()


# ---------------------------------------------------------------------------
# 4. Colliding on a name
# ---------------------------------------------------------------------------


def test_name_held_by_another_account_is_refused():
    port = 5940
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "collide",
            port,
            [_account("watcher", "secret"), _account("walker", "secret")],
        )
    )
    try:
        holder = rs.RiseOrigin("cpu")
        holder_handle, _ = holder.connect(URL.format(port), "watcher", "secret")
        holder_handle.add_entity(
            rsc.entity.StructureVoxel(
                "taken",
                origin_position=(0.1, 0.0, 0.2),
                material_references=["m"],
                bodies=[rsc.entity.StructureVoxelBody.box(1, 1, 1, voxel_size=0.01)],
            )
        ).wait()
        try:
            rival = rs.RiseOrigin("cpu")
            rival_handle, _ = rival.connect(URL.format(port), "walker", "secret")
            try:
                task = rival_handle.add_entity(
                    rsc.entity.StructureVoxel(
                        "taken",
                        origin_position=(0.2, 0.0, 0.2),
                        material_references=["m"],
                        bodies=[
                            rsc.entity.StructureVoxelBody.box(1, 1, 1, voxel_size=0.01)
                        ],
                    )
                )
                task.wait()
                assert task.state() == rs.RSE_WORLD_TASK_FAIL
            finally:
                rival.stop()
        finally:
            holder.stop()
    finally:
        server.stop()


def test_reading_the_whole_world_is_administrator_only():
    port = 5996
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("whole", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            # The names are open to every user, the world itself carries every password.
            assert "cube" in list(
                handle.get_world_characterization_names().get().entities
            )
            refused = handle.get_world()
            refused.wait()
            assert (
                refused.get_data().value.reason == rs.RSE_WORLD_TASK_FAIL_NOT_PERMITTED
            )
            with pytest.raises(rs.RS_InvalidAccessException):
                refused.get()
        finally:
            client.stop()
    finally:
        server.stop()


def test_removing_what_something_is_built_on_is_refused():
    port = 5997
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("mounted", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            handle.add_entity(_make_voxel("base", 0.1)).wait()
            handle.add_entity(
                rsc.entity.CameraPerspectiveRigidBodyLinked(
                    "cam",
                    structure_name="base",
                    image_width=8,
                    image_height=8,
                    samples_per_pixel=1,
                )
            ).wait()

            # The camera is built on the structure, so the structure cannot go first, and the
            # refusal names what is built on it.
            refused = handle.remove_entity("base")
            refused.wait()
            assert refused.state() == rs.RSE_WORLD_TASK_FAIL
            assert "cam" in refused.get_data().value.error

            handle.remove_entity("cam").wait()
            handle.remove_entity("base").wait()
            assert list(handle.get_owned_characterization_names().get().entities) == []
        finally:
            client.stop()
    finally:
        server.stop()


def test_removing_with_dependents_takes_what_is_built_on_it():
    port = 5998
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("dependents", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            handle.add_entity(_make_voxel("base", 0.1)).wait()
            handle.add_entity(
                rsc.entity.CameraPerspectiveRigidBodyLinked(
                    "cam",
                    structure_name="base",
                    image_width=8,
                    image_height=8,
                    samples_per_pixel=1,
                )
            ).wait()
            base = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ENTITY, "base")
            cam = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ENTITY, "cam")
            assert handle.find_direct_dependents(base).get() == [cam]
            assert handle.find_direct_dependencies(cam).get() == [base]

            task = handle.remove_with_dependents(base)
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
            assert list(handle.get_owned_characterization_names().get().entities) == []
            with pytest.raises(rs.RS_NotFoundException):
                handle.find_direct_dependents(base).get()
        finally:
            client.stop()
    finally:
        server.stop()


# ---------------------------------------------------------------------------
# 5. Ending a connection
# ---------------------------------------------------------------------------


def test_stopping_a_connection_leaves_the_world_running():
    port = 5941
    server = rs.RiseOrigin("cpu")
    server_handle, _ = server.hello(
        _make_world("outlive", port, [_account("watcher", "secret")])
    )
    try:
        client = rs.RiseOrigin("cpu")
        client.connect(URL.format(port), "watcher", "secret")
        client.stop()
        assert server_handle.is_end() is False
    finally:
        server.stop()


def test_stopping_a_connection_twice_is_allowed():
    port = 5942
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("twice", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        client.connect(URL.format(port), "watcher", "secret")
        client.stop()
        client.stop()
    finally:
        server.stop()


# ---------------------------------------------------------------------------
# 6. A connection that cannot be made
# ---------------------------------------------------------------------------


def test_connecting_to_nothing_fails():
    client = rs.RiseOrigin("cpu")
    with pytest.raises(Exception):
        client.connect(URL.format(5943), "watcher", "secret")


def test_connecting_with_a_bad_url_fails():
    client = rs.RiseOrigin("cpu")
    with pytest.raises(Exception):
        client.connect("127.0.0.1:5944", "watcher", "secret")


def test_engine_serves_after_a_failed_connection():
    port = 5945
    engine = rs.RiseOrigin("cpu")
    with pytest.raises(Exception):
        engine.connect(URL.format(port), "watcher", "secret")
    try:
        handle, _ = engine.hello(
            _make_world("after", port, [_account("watcher", "secret")])
        )
        assert handle.name() == "after"
    finally:
        engine.stop()


def test_stopping_after_a_failed_connection_is_allowed():
    client = rs.RiseOrigin("cpu")
    with pytest.raises(Exception):
        client.connect(URL.format(5946), "watcher", "secret")
    client.stop()


# ---------------------------------------------------------------------------
# 7. Staying in step
# ---------------------------------------------------------------------------


def test_a_client_owning_nothing_is_still_stepped():
    port = 5947
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("stepped", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        _, callback = client.connect(URL.format(port), "watcher", "secret")
        try:
            stepped = []
            callback.set_callback(lambda time, controllers: stepped.append(time))
            _waitFor(lambda: len(stepped) >= 2)
            assert len(stepped) >= 2
            assert stepped[-1] > stepped[0]
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_client_stays_in_step_when_a_record_changes_size():
    port = 6002
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("resized", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, callback = client.connect(URL.format(port), "watcher", "secret")
        try:
            # The cube falls into the sphere around the origin and out of it again, so the
            # region's record grows by one structure and then shrinks back.
            _make_controller(handle, "brain")
            stepped = []
            callback.set_callback(lambda time, controllers: stepped.append(time))
            assert _waitFor(lambda: len(stepped) > 0 and stepped[-1] > 0.4)
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_paused_world_still_steps_its_clients():
    port = 5948
    server = rs.RiseOrigin("cpu")
    server_handle, _ = server.hello(
        _make_world("paused", port, [_account("watcher", "secret")])
    )
    try:
        client = rs.RiseOrigin("cpu")
        _, callback = client.connect(URL.format(port), "watcher", "secret")
        try:
            server_handle.pause()
            stepped = []
            callback.set_callback(lambda time, controllers: stepped.append(time))
            _waitFor(lambda: len(stepped) >= 3)
            assert stepped[-1] == stepped[-2]
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_second_session_of_one_account_is_refused():
    port = 5950
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("once", port, [_account("watcher", "secret")]))
    try:
        first = rs.RiseOrigin("cpu")
        first.connect(URL.format(port), "watcher", "secret")
        try:
            second = rs.RiseOrigin("cpu")
            with pytest.raises(Exception):
                second.connect(URL.format(port), "watcher", "secret")
        finally:
            first.stop()
    finally:
        server.stop()


# ---------------------------------------------------------------------------
# 8. Transactions
# ---------------------------------------------------------------------------


def test_a_transaction_lands_all_at_once():
    port = 5951
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("transaction", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            handle.begin_modification_transaction()
            tasks = [
                handle.add_entity(_make_voxel(f"held_{i}", 0.1 * (i + 1)))
                for i in range(3)
            ]
            handle.end_modification_transaction()
            for task in tasks:
                task.wait()
                assert task.state() == rs.RSE_WORLD_TASK_SUCCESS

            names = list(handle.get_owned_characterization_names().get().entities)
            assert sorted(names) == ["held_0", "held_1", "held_2"]
        finally:
            client.stop()
    finally:
        server.stop()


def test_leaving_inside_a_transaction_leaves_the_world_usable():
    port = 5952
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "wedge",
            port,
            [_account("watcher", "secret"), _account("walker", "secret")],
        )
    )
    try:
        leaver = rs.RiseOrigin("cpu")
        leaver_handle, _ = leaver.connect(URL.format(port), "watcher", "secret")
        leaver_handle.begin_modification_transaction()
        leaver_handle.add_entity(_make_voxel("left_open", 0.1))
        leaver.stop()

        # The world is still there to be changed, so the transaction took no lock with it.
        walker = rs.RiseOrigin("cpu")
        walker_handle, _ = walker.connect(URL.format(port), "walker", "secret")
        try:
            task = walker_handle.add_entity(_make_voxel("after", 0.2))
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
        finally:
            walker.stop()
    finally:
        server.stop()


def test_a_transaction_past_its_size_refuses_the_next_call():
    port = 5953
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("full", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            # A remove of a name nobody made costs the world nothing, so the cap is reached
            # without building anything.
            handle.begin_modification_transaction()
            for i in range(rs.RS_WORLD_TRANSACTION_MAX_SIZE):
                handle.remove_entity(f"missing_{i}")
            refused = handle.remove_entity("over")
            refused.wait()
            assert refused.state() == rs.RSE_WORLD_TASK_FAIL

            # The transaction stays open and keeps refusing until it is closed, so the world is
            # changed again only after the end.
            still_refused = handle.add_entity(_make_voxel("after_full", 0.3))
            still_refused.wait()
            assert still_refused.state() == rs.RSE_WORLD_TASK_FAIL

            handle.end_modification_transaction()
            handle.add_entity(_make_voxel("after_end", 0.3)).wait()
            assert _is_found(handle.find_entity_gid("after_end"))
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_begin_inside_a_transaction_keeps_what_it_holds():
    port = 6003
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("begin_twice", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            handle.begin_modification_transaction()
            added = handle.add_entity(_make_voxel("held", 0.1))
            handle.begin_modification_transaction()
            handle.end_modification_transaction()

            assert added.wait_for(5.0) == rs.RSE_WORLD_TASK_SUCCESS
            assert _is_found(handle.find_entity_gid("held"))
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_transaction_lets_a_read_through_and_hides_what_it_changes():
    port = 5978
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("hiding", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            handle.add_entity(_make_voxel("kept", 0.1)).wait()
            handle.add_entity(_make_voxel("going", 0.2)).wait()

            handle.begin_modification_transaction()
            removed = handle.remove_entity("going")

            # A read of what the transaction is not touching is answered at once, and a read of
            # what it is changing answers as if the name were not there.
            assert _is_found(handle.find_entity_gid("kept"))
            assert not _is_found(handle.find_entity_gid("going"))
            handle.end_modification_transaction()
            removed.wait()

            assert _is_found(handle.find_entity_gid("kept"))
            assert not _is_found(handle.find_entity_gid("going"))
        finally:
            client.stop()
    finally:
        server.stop()


# ---------------------------------------------------------------------------
# 9. Ending badly
# ---------------------------------------------------------------------------


def test_stopping_the_server_with_clients_connected():
    port = 5954
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("ending", port, [_account("watcher", "secret")]))
    client = rs.RiseOrigin("cpu")
    client.connect(URL.format(port), "watcher", "secret")
    try:
        server.stop()
    finally:
        client.stop()


def test_a_command_in_flight_when_the_world_ends_fails():
    port = 5955
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("in_flight", port, [_account("watcher", "secret")]))
    client = rs.RiseOrigin("cpu")
    handle, _ = client.connect(URL.format(port), "watcher", "secret")
    try:
        task = handle.add_entity(_make_voxel("racing", 0.1))
        server.stop()
        task.wait()
        assert task.state() in (rs.RSE_WORLD_TASK_SUCCESS, rs.RSE_WORLD_TASK_FAIL)
    finally:
        client.stop()


def test_a_client_hears_the_end_of_a_world_that_was_stopped():
    port = 5956
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("gone", port, [_account("watcher", "secret")]))
    client = rs.RiseOrigin("cpu")
    handle, _ = client.connect(URL.format(port), "watcher", "secret")
    try:
        assert handle.is_valid() is True
        server.stop()
        assert handle.wait_for_end() is True
        assert handle.is_end() is True
        assert handle.is_valid() is False
        assert handle.name() == "gone"
    finally:
        client.stop()


def test_a_client_whose_connection_is_cut_does_not_hear_an_end():
    port = 6006
    relay_port = 6007
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("cut", port, [_account("watcher", "secret")]))
    try:
        relay = _Relay(relay_port, port)
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(relay_port), "watcher", "secret")
        try:
            assert handle.is_valid() is True
            relay.cut()

            # The world still runs, so the connection is what failed.
            assert handle.wait_for_end() is False
            assert handle.is_end() is False
            assert handle.is_valid() is False
            assert handle.wait_for_running() is False
            assert handle.wait_for_message().index == rs.RS_NULL_BIG_INDEX
            with pytest.raises(rs.RS_CommunicationException):
                handle.find_entity("cube")
            with pytest.raises(rs.RS_CommunicationException):
                handle.begin_modification_transaction()
            with pytest.raises(rs.RS_CommunicationException):
                handle.terminate()
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_port_already_taken_fails_hello():
    port = 5957
    # A plain socket holds the port, since a process runs one world and cannot spare a second
    # engine to hold it.
    holder = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    holder.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    holder.bind(("127.0.0.1", port))
    holder.listen(1)
    try:
        server = rs.RiseOrigin("cpu")
        with pytest.raises(rs.RS_InvalidArgumentException) as refusal:
            server.hello(_make_world("taken", port, [_account("watcher", "secret")]))
        assert "Cannot serve" in str(refusal.value)
        # The failed hello holds no session, so the engine serves the next world.
        handle, _ = server.hello(
            _make_world("after_taken", port + 1, [_account("watcher", "secret")])
        )
        try:
            assert handle.wait_for_running() is True
        finally:
            server.stop()
    finally:
        holder.close()


# ---------------------------------------------------------------------------
# 10. Two clients at once
# ---------------------------------------------------------------------------


def _make_controller(handle, name):
    """Give a client a controller of its own, with a record feeding it."""
    handle.add_controller(rsc.controller.ControllerRemote(name)).wait()
    handle.add_record(
        rsc.record.IntersectRegionSphere(
            f"{name}_r", radius=0.1, target_controller_reference=name
        )
    ).wait()


def test_both_clients_are_stepped():
    port = 5965
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "both",
            port,
            [_account("watcher", "secret"), _account("walker", "secret")],
        )
    )
    try:
        first = rs.RiseOrigin("cpu")
        _, first_callback = first.connect(URL.format(port), "watcher", "secret")
        try:
            second = rs.RiseOrigin("cpu")
            _, second_callback = second.connect(URL.format(port), "walker", "secret")
            try:
                first_stepped = []
                second_stepped = []
                first_callback.set_callback(
                    lambda time, controllers: first_stepped.append(time)
                )
                second_callback.set_callback(
                    lambda time, controllers: second_stepped.append(time)
                )
                assert _waitFor(
                    lambda: len(first_stepped) >= 2 and len(second_stepped) >= 2
                )
            finally:
                second.stop()
        finally:
            first.stop()
    finally:
        server.stop()


def test_a_client_is_stepped_with_only_its_own_controller():
    port = 5966
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "isolation",
            port,
            [_account("watcher", "secret"), _account("walker", "secret")],
        )
    )
    try:
        first = rs.RiseOrigin("cpu")
        first_handle, first_callback = first.connect(
            URL.format(port), "watcher", "secret"
        )
        try:
            second = rs.RiseOrigin("cpu")
            second_handle, second_callback = second.connect(
                URL.format(port), "walker", "secret"
            )
            try:
                _make_controller(first_handle, "watchers")
                _make_controller(second_handle, "walkers")

                first_names = []
                second_names = []
                first_callback.set_callback(
                    lambda time, controllers: first_names.append(
                        [controller.name() for controller in controllers]
                    )
                )
                second_callback.set_callback(
                    lambda time, controllers: second_names.append(
                        [controller.name() for controller in controllers]
                    )
                )
                assert _waitFor(
                    lambda: ["watchers"] in first_names and ["walkers"] in second_names
                )
                assert all("walkers" not in names for names in first_names)
                assert all("watchers" not in names for names in second_names)
            finally:
                second.stop()
        finally:
            first.stop()
    finally:
        server.stop()


def test_an_administrator_is_stepped_with_only_its_own_controller():
    port = 5979
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "administrator_isolation",
            port,
            [
                _account("watcher", "secret"),
                _account("keeper", "root", rs.RSE_SIMULATION_USER_TYPE_ADMINISTRATOR),
            ],
        )
    )
    try:
        watcher = rs.RiseOrigin("cpu")
        watcher_handle, watcher_callback = watcher.connect(
            URL.format(port), "watcher", "secret"
        )
        try:
            keeper = rs.RiseOrigin("cpu")
            keeper_handle, keeper_callback = keeper.connect(
                URL.format(port), "keeper", "root"
            )
            try:
                _make_controller(watcher_handle, "watchers")
                _make_controller(keeper_handle, "keepers")

                watcher_names = []
                keeper_names = []
                watcher_callback.set_callback(
                    lambda time, controllers: watcher_names.append(
                        [controller.name() for controller in controllers]
                    )
                )
                keeper_callback.set_callback(
                    lambda time, controllers: keeper_names.append(
                        [controller.name() for controller in controllers]
                    )
                )
                assert _waitFor(
                    lambda: ["watchers"] in watcher_names
                    and ["keepers"] in keeper_names
                )

                # Being an administrator says what an account may change, never what it is sent.
                assert all("watchers" not in names for names in keeper_names)
                assert all("keepers" not in names for names in watcher_names)
            finally:
                keeper.stop()
        finally:
            watcher.stop()
    finally:
        server.stop()


def test_one_client_leaving_leaves_the_other_stepping():
    port = 5967
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "survivor",
            port,
            [_account("watcher", "secret"), _account("walker", "secret")],
        )
    )
    try:
        first = rs.RiseOrigin("cpu")
        first_handle, _ = first.connect(URL.format(port), "watcher", "secret")
        first_handle.add_entity(_make_voxel("theirs", 0.1)).wait()

        second = rs.RiseOrigin("cpu")
        second_handle, second_callback = second.connect(
            URL.format(port), "walker", "secret"
        )
        try:
            first.stop()

            stepped = []
            second_callback.set_callback(lambda time, controllers: stepped.append(time))
            assert _waitFor(lambda: len(stepped) >= 2)
            assert second_handle.is_end() is False
            assert (
                list(second_handle.get_owned_characterization_names().get().entities)
                == []
            )
        finally:
            second.stop()
    finally:
        server.stop()


# ---------------------------------------------------------------------------
# 11. Encoding cameras
# ---------------------------------------------------------------------------


def test_two_cameras_of_one_client_are_encoded_in_one_step():
    port = 5968
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "cameras", port, [_account("watcher", "secret")], is_encoding_enabled=True
        )
    )
    try:
        client = rs.RiseOrigin("cpu")
        handle, callback = client.connect(URL.format(port), "watcher", "secret")
        try:
            handle.add_controller(rsc.controller.ControllerRemote("eyes")).wait()
            # Both cameras ride one controller, so one step encodes two streams at once.
            for name in ("left_eye", "right_eye"):
                handle.add_entity(
                    rsc.entity.CameraPerspectiveFree(
                        name,
                        image_width=160,
                        image_height=120,
                        samples_per_pixel=1,
                        record=rsc.entity.CameraPerspectiveRecord(
                            target_controller_reference="eyes", has_rgb=True
                        ),
                    )
                ).wait()

            seen = []
            callback.set_callback(
                lambda time, controllers: seen.append(
                    sum(len(controller.records()) for controller in controllers)
                )
            )
            assert _waitFor(lambda: any(count >= 2 for count in seen), 20.0)
        finally:
            client.stop()
    finally:
        server.stop()


# ---------------------------------------------------------------------------
# 12. Securing the connection
# ---------------------------------------------------------------------------


def test_a_secured_endpoint_admits_a_secured_client():
    port = 5969
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "secured", port, [_account("watcher", "secret")], is_tls_enabled=True
        )
    )
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(TLS_URL.format(port), "watcher", "secret")
        try:
            assert handle.name() == "secured"
            assert "cube" in handle.get_world_characterization_names().get().entities
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_secured_endpoint_refuses_a_plain_client():
    port = 5970
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "secured_only", port, [_account("watcher", "secret")], is_tls_enabled=True
        )
    )
    try:
        client = rs.RiseOrigin("cpu")
        # The client speaks plain bytes at a server expecting a secured handshake, so neither
        # side gets past it.
        with pytest.raises(rs.RS_CommunicationException):
            client.connect(URL.format(port), "watcher", "secret")
        client.stop()
    finally:
        server.stop()


# ---------------------------------------------------------------------------
# 13. Failing by kind
# ---------------------------------------------------------------------------


def test_a_find_by_name_raises_what_the_handle_raised():
    port = 5971
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("kinds", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            # A name nobody carries is a fact about the world, not about the connection, so the
            # kind travels back rather than being flattened into a communication failure.
            with pytest.raises(rs.RS_NotFoundException):
                handle.find_entity("ghost").get()
            with pytest.raises(rs.RS_NotFoundException):
                handle.find_essence("ghost").get()
            with pytest.raises(rs.RS_NotFoundException):
                handle.find_recorder("ghost").get()

            # The world is still there, so a name it does carry answers as it does locally.
            assert handle.find_entity("cube").get() is not None
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_refusal_inside_a_transaction_names_what_was_asked():
    port = 6004
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("named", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            handle.add_entity(_make_voxel("going", 0.1)).wait()
            going = rs.RS_WorldCharacterizationName(rs.RSE_WORLD_RSC_ENTITY, "going")

            # A name the open transaction is changing reads as not there, and the refusal names it.
            handle.begin_modification_transaction()
            removed = handle.remove_entity("going")
            with pytest.raises(rs.RS_NotFoundException, match="going"):
                handle.find_direct_dependencies(going).get()
            with pytest.raises(rs.RS_NotFoundException, match="going"):
                handle.find_direct_dependents(going).get()
            handle.end_modification_transaction()
            removed.wait()
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_message_buffer_size_is_the_client_own():
    port = 5982
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "logs",
            port,
            [_account("watcher", "secret"), _account("walker", "secret")],
        )
    )
    try:
        first = rs.RiseOrigin("cpu")
        first_handle, _ = first.connect(URL.format(port), "watcher", "secret")
        try:
            second = rs.RiseOrigin("cpu")
            second_handle, _ = second.connect(URL.format(port), "walker", "secret")
            try:
                other_size = second_handle.get_message_buffer_size()
                first_handle.set_message_buffer_size(4)

                # The log a client keeps is its own, so its size reaches neither the world nor the
                # other client.
                assert first_handle.get_message_buffer_size() == 4
                assert second_handle.get_message_buffer_size() == other_size
            finally:
                second.stop()
        finally:
            first.stop()
    finally:
        server.stop()


def test_a_call_made_after_the_world_ended_raises_as_closed():
    port = 5972
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("kinds_gone", port, [_account("watcher", "secret")]))
    client = rs.RiseOrigin("cpu")
    handle, _ = client.connect(URL.format(port), "watcher", "secret")
    try:
        server.stop()
        assert handle.wait_for_end() is True

        # The world ended, so no task is made for it.
        with pytest.raises(rs.RS_ClosedException):
            handle.find_entity("cube")
        with pytest.raises(rs.RS_ClosedException):
            handle.add_entity(_make_voxel("late", 0.1))
        with pytest.raises(rs.RS_ClosedException):
            handle.begin_modification_transaction()

        # A world that ended needs no terminate.
        assert handle.terminate().get() is None
    finally:
        client.stop()


# ---------------------------------------------------------------------------
# 14. Refusing bad bytes
# ---------------------------------------------------------------------------

# Every frame opens with this head: a type, three reserved bytes, a request id and a payload size.
FRAME_HEAD = "<B3xQQ"
HANDSHAKE_TYPE = 0


def _sendFrameHead(port, payload_size, payload=b"", timeout_seconds=2.0):
    """Send one frame head and its payload raw, and answer what came back before the timeout."""
    with socket.create_connection(("127.0.0.1", port), timeout=5.0) as one:
        one.sendall(struct.pack(FRAME_HEAD, HANDSHAKE_TYPE, 0, payload_size) + payload)
        one.settimeout(timeout_seconds)
        try:
            return one.recv(64)
        except socket.timeout:
            return None


def test_a_hello_within_the_cap_is_waited_for_and_one_over_it_is_refused():
    port = 5973
    server = rs.RiseOrigin("cpu")
    handle, _ = server.hello(
        _make_world("frame_cap", port, [_account("watcher", "secret")])
    )
    try:
        assert _waitFor(lambda: handle.is_running())

        # A hello the server accepts is one it waits for, since the bytes are still coming. This is
        # what every size did before the cap, whatever the peer asked for.
        assert _sendFrameHead(port, 32 << 10) is None
        assert _sendFrameHead(port, 64 << 10) is None

        # A hello past the cap is cut at once, without waiting and without allocating.
        assert _sendFrameHead(port, (64 << 10) + 1) == b""
        assert _sendFrameHead(port, 8 << 30) == b""
        assert handle.is_running() is True

        # The endpoint is still serving, so a client that behaves is still admitted.
        client = rs.RiseOrigin("cpu")
        good_handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            assert (
                "cube" in good_handle.get_world_characterization_names().get().entities
            )
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_hello_that_promises_more_than_it_sends_costs_only_its_own_connection():
    port = 5975
    server = rs.RiseOrigin("cpu")
    handle, _ = server.hello(
        _make_world("short_frame", port, [_account("watcher", "secret")])
    )
    try:
        assert _waitFor(lambda: handle.is_running())

        # The head asks for four kilobytes and the sender gives eight bytes and leaves, so the read
        # ends inside the payload.
        with socket.create_connection(("127.0.0.1", port), timeout=5.0) as one:
            one.sendall(struct.pack(FRAME_HEAD, HANDSHAKE_TYPE, 0, 4096) + b"\x01" * 8)
        assert handle.is_running() is True

        client = rs.RiseOrigin("cpu")
        good_handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            assert (
                "cube" in good_handle.get_world_characterization_names().get().entities
            )
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_handshake_that_will_not_decode_costs_only_its_own_connection():
    port = 5974
    server = rs.RiseOrigin("cpu")
    handle, _ = server.hello(
        _make_world("bad_bytes", port, [_account("watcher", "secret")])
    )
    try:
        assert _waitFor(lambda: handle.is_running())

        # The size is honest and the bytes are not, so the read throws where nothing used to catch.
        assert _sendFrameHead(port, 32, b"\xff" * 32) == b""
        assert handle.is_running() is True

        client = rs.RiseOrigin("cpu")
        good_handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            assert (
                "cube" in good_handle.get_world_characterization_names().get().entities
            )
        finally:
            client.stop()
    finally:
        server.stop()


# ---------------------------------------------------------------------------
# 15. Handing an account over
# ---------------------------------------------------------------------------


def test_an_account_is_taken_again_once_its_client_has_gone():
    port = 5976
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("handover", port, [_account("watcher", "secret")]))
    try:
        for _ in range(5):
            client = rs.RiseOrigin("cpu")
            handle, _ = client.connect(URL.format(port), "watcher", "secret")
            assert handle.name() == "handover"
            # Leaving hands the account back, and the next connect waits for that to finish rather
            # than racing it.
            client.stop()
    finally:
        server.stop()


def test_stopping_while_an_account_is_being_handed_over_still_returns():
    port = 5977
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("handover_stop", port, [_account("watcher", "secret")]))

    first = rs.RiseOrigin("cpu")
    first.connect(URL.format(port), "watcher", "secret")

    # The account is given up and taken again with the endpoint stopping in the same breath, which
    # is where the wait for a free account used to have nothing to wake it.
    first.stop()
    second = rs.RiseOrigin("cpu")
    try:
        second.connect(URL.format(port), "watcher", "secret")
    except Exception:
        pass
    server.stop()
    second.stop()


# ---------------------------------------------------------------------------
# 16. Sharing the process
# ---------------------------------------------------------------------------


def test_a_client_engine_costs_the_process_no_world():
    port = 5975
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "shared",
            port,
            [_account("watcher", "secret"), _account("walker", "secret")],
        )
    )
    try:
        # A guest holds no world, so a server and its clients live in one process.
        first = rs.RiseOrigin("cpu")
        first.connect(URL.format(port), "watcher", "secret")
        try:
            second = rs.RiseOrigin("cpu")
            second.connect(URL.format(port), "walker", "secret")
            second.stop()
        finally:
            first.stop()
    finally:
        server.stop()


def test_a_client_engine_is_refused_a_second_connection():
    port = 5976
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("twice", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        client.connect(URL.format(port), "watcher", "secret")
        try:
            with pytest.raises(rs.RS_ExecutionException):
                client.connect(URL.format(port), "watcher", "secret")
        finally:
            client.stop()
    finally:
        server.stop()


def test_a_server_engine_is_refused_a_connection_while_it_runs_a_world():
    port = 5977
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("busy", port, [_account("watcher", "secret")]))
    try:
        with pytest.raises(rs.RS_ExecutionException):
            server.connect(URL.format(port), "watcher", "secret")
    finally:
        server.stop()
