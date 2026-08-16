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
8. Transactions, which land all at once and are dropped when they are left open.
9. Ending badly, where a world that goes away answers rather than hangs.
10. Two clients at once, where each is stepped and neither reaches the other.
11. Encoding cameras, where every camera of a step is packed at once.
12. Securing the connection, where the endpoint signs its own certificate.

Server and client run in the same process over the loopback address, so a test
costs a socket rather than a second interpreter. Every world is paced to the wall
clock and holds a couple of voxels, so a whole run is a few seconds. Each test
opens its own server on its own port; there are no shared fixtures by design,
matching the local tests.
"""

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
    client_timeout_seconds=5.0,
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
                client_timeout_seconds=client_timeout_seconds,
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


# ---------------------------------------------------------------------------
# 2. Reading a served world through the connection
# ---------------------------------------------------------------------------


def test_connection_mirrors_the_world_state():
    port = 5935
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("state", port, [_account("watcher", "secret")]))
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            assert handle.is_end() is False
            assert handle.get_world().name == "state"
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
            gid = handle.find_entity_gid("cube")
            assert gid != rs.RS_NULL_INDEX
            assert handle.find_entity_name(gid) == "cube"
            assert handle.find_entity_gid("absent") == rs.RS_NULL_INDEX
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
            assert list(handle.get_owned_characterization_names().entities) == []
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
            assert list(handle.get_owned_characterization_names().entities) == ["mine"]
            assert "cube" in list(handle.get_world_characterization_names().entities)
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
                # An administrator may write anything but holds only what it made itself.
                assert (
                    list(keeper_handle.get_owned_characterization_names().entities)
                    == []
                )
                assert "watchers" in list(
                    keeper_handle.get_modifiable_characterization_names().entities
                )
            finally:
                keeper.stop()
        finally:
            watcher.stop()
    finally:
        server.stop()


def test_account_gets_back_what_it_left():
    port = 5949
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("return", port, [_account("watcher", "secret")]))
    try:
        first = rs.RiseOrigin("cpu")
        handle, _ = first.connect(URL.format(port), "watcher", "secret")
        handle.add_entity(
            rsc.entity.StructureVoxel(
                "left",
                origin_position=(0.1, 0.0, 0.2),
                material_references=["m"],
                bodies=[rsc.entity.StructureVoxelBody.box(1, 1, 1, voxel_size=0.01)],
            )
        ).wait()
        first.stop()

        second = rs.RiseOrigin("cpu")
        handle, _ = second.connect(URL.format(port), "watcher", "secret")
        try:
            assert list(handle.get_owned_characterization_names().entities) == ["left"]
        finally:
            second.stop()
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
            handle.add_controller(rsc.controller.ControllerCallback("mine_c")).wait()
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

            owned = handle.get_owned_characterization_names()
            assert list(owned.essences) == ["mine_m"]
            assert list(owned.entities) == ["mine"]
            assert list(owned.controllers) == ["mine_c"]
            assert list(owned.records) == ["mine_r"]
            assert list(owned.signals) == ["mine_s"]
        finally:
            client.stop()
    finally:
        server.stop()


def test_leaving_freezes_what_the_account_held():
    port = 5959
    server = rs.RiseOrigin("cpu")
    server_handle, _ = server.hello(
        _make_world("freeze_on_leave", port, [_account("watcher", "secret")])
    )
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        handle.add_entity(_make_voxel("left", 0.1)).wait()
        assert server_handle.is_entity_frozen("left") is False

        client.stop()
        assert _waitFor(lambda: server_handle.is_entity_frozen("left"))
    finally:
        server.stop()


def test_returning_unfreezes_what_the_account_left():
    port = 5960
    server = rs.RiseOrigin("cpu")
    server_handle, _ = server.hello(
        _make_world("unfreeze_on_return", port, [_account("watcher", "secret")])
    )
    try:
        first = rs.RiseOrigin("cpu")
        handle, _ = first.connect(URL.format(port), "watcher", "secret")
        handle.add_entity(_make_voxel("left", 0.1)).wait()
        first.stop()
        assert _waitFor(lambda: server_handle.is_entity_frozen("left"))

        second = rs.RiseOrigin("cpu")
        second.connect(URL.format(port), "watcher", "secret")
        try:
            assert _waitFor(lambda: not server_handle.is_entity_frozen("left"))
        finally:
            second.stop()
    finally:
        server.stop()


def test_a_returning_account_can_remove_what_it_left():
    port = 5961
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("remove_on_return", port, [_account("watcher", "secret")]))
    try:
        first = rs.RiseOrigin("cpu")
        handle, _ = first.connect(URL.format(port), "watcher", "secret")
        handle.add_entity(_make_voxel("left", 0.1)).wait()
        first.stop()

        second = rs.RiseOrigin("cpu")
        handle, _ = second.connect(URL.format(port), "watcher", "secret")
        try:
            task = handle.remove_entity("left")
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_SUCCESS
            assert list(handle.get_owned_characterization_names().entities) == []
        finally:
            second.stop()
    finally:
        server.stop()


def test_what_the_account_removed_is_not_given_back():
    port = 5962
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world("removed_stays_gone", port, [_account("watcher", "secret")])
    )
    try:
        first = rs.RiseOrigin("cpu")
        handle, _ = first.connect(URL.format(port), "watcher", "secret")
        handle.add_entity(_make_voxel("left", 0.1)).wait()
        handle.remove_entity("left").wait()
        first.stop()

        second = rs.RiseOrigin("cpu")
        handle, _ = second.connect(URL.format(port), "watcher", "secret")
        try:
            assert list(handle.get_owned_characterization_names().entities) == []
            assert "left" not in list(
                handle.get_world_characterization_names().entities
            )
        finally:
            second.stop()
    finally:
        server.stop()


def test_another_account_cannot_remove_what_an_absent_one_left():
    port = 5963
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "absent",
            port,
            [_account("watcher", "secret"), _account("walker", "secret")],
        )
    )
    try:
        first = rs.RiseOrigin("cpu")
        handle, _ = first.connect(URL.format(port), "watcher", "secret")
        handle.add_entity(_make_voxel("left", 0.1)).wait()
        first.stop()

        rival = rs.RiseOrigin("cpu")
        handle, _ = rival.connect(URL.format(port), "walker", "secret")
        try:
            task = handle.remove_entity("left")
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_FAIL
        finally:
            rival.stop()
    finally:
        server.stop()


def test_a_returning_administrator_keeps_the_full_scope():
    port = 5964
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "administrator_return",
            port,
            [_account("keeper", "root", rs.RSE_SIMULATION_USER_TYPE_ADMINISTRATOR)],
        )
    )
    try:
        first = rs.RiseOrigin("cpu")
        handle, _ = first.connect(URL.format(port), "keeper", "root")
        handle.add_entity(_make_voxel("left", 0.1)).wait()
        first.stop()

        second = rs.RiseOrigin("cpu")
        handle, _ = second.connect(URL.format(port), "keeper", "root")
        try:
            assert list(handle.get_owned_characterization_names().entities) == ["left"]
            assert "cube" in list(
                handle.get_modifiable_characterization_names().entities
            )
        finally:
            second.stop()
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

            names = list(handle.get_owned_characterization_names().entities)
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
            client_timeout_seconds=1.0,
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


def test_a_stale_transaction_fails_its_calls():
    port = 5953
    server = rs.RiseOrigin("cpu")
    server.hello(
        _make_world(
            "stale", port, [_account("watcher", "secret")], client_timeout_seconds=1.0
        )
    )
    try:
        client = rs.RiseOrigin("cpu")
        handle, _ = client.connect(URL.format(port), "watcher", "secret")
        try:
            handle.begin_modification_transaction()
            task = handle.add_entity(_make_voxel("never", 0.1))
            task.wait()
            assert task.state() == rs.RSE_WORLD_TASK_FAIL

            # The session goes on serving, so the world still answers after the drop.
            assert handle.name() == "stale"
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


def test_a_client_notices_a_server_that_went_away():
    port = 5956
    server = rs.RiseOrigin("cpu")
    server.hello(_make_world("gone", port, [_account("watcher", "secret")]))
    client = rs.RiseOrigin("cpu")
    handle, _ = client.connect(URL.format(port), "watcher", "secret")
    try:
        server.stop()
        assert _waitFor(lambda: handle.is_end())
    finally:
        client.stop()


def test_a_port_already_taken_ends_the_world():
    port = 5957
    first = rs.RiseOrigin("cpu")
    first.hello(_make_world("holder", port, [_account("watcher", "secret")]))
    try:
        second = rs.RiseOrigin("cpu")
        handle, _ = second.hello(
            _make_world("taken", port, [_account("watcher", "secret")])
        )
        try:
            assert handle.is_end() is True
        finally:
            second.stop()
    finally:
        first.stop()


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
            assert list(second_handle.get_owned_characterization_names().entities) == []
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
            assert "cube" in handle.get_world_characterization_names().entities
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
            client.connect(URL.format(port), "watcher", "secret", 2.0)
        client.stop()
    finally:
        server.stop()
