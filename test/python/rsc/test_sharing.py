# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""RSC reference sharing: a Python object's identity is one C++ shared node, end to end.

Assigning the same wrapper into two places shares one C++ object, reads hand back that same
wrapper, mutation aliases, and the archive stores it once. Distinct constructions stay distinct,
and deep_copy still isolates. Floats are compared with approx since fields are single precision.
"""

import gc
import os
import pickle
import struct
import sys

import pytest

sys.path.insert(0, os.path.dirname(__file__))

import rise_origin as rs
from _serialization_common import body, pool_type_names, state
from rise_origin import rsc

# A name long enough to be stored on the heap, where a freed copy is overwritten on reuse.
_LONG_NAME = "a_name_long_enough_to_be_stored_on_the_heap_0123456789"


def _voxel_body_count(node):
    return pool_type_names(state(node)).count("RSC_StructureVoxelBody")


def _reuse_freed_memory():
    """Drop what is unreferenced, then build worlds over the memory it gave back."""
    gc.collect()
    other_name = "x" * len(_LONG_NAME)
    account = rsc.simulation.UserAuthenticationConstantAccount(other_name, other_name)
    authentication = rsc.simulation.UserAuthenticationConstant(accounts=[account])
    return [
        rsc.World(
            other_name,
            entities=[rsc.entity.FloorFlat(other_name)],
            simulation=rsc.simulation.Simulation(
                user=rsc.simulation.User(authentication=authentication)
            ),
        )
        for _ in range(2000)
    ]


# ======================================================================================
# Object identity is preserved across assignment and read-back
# ======================================================================================
def test_read_back_returns_the_same_wrapper():
    b = body(3)
    s = rsc.entity.StructureVoxel("s", material_references=["m"], bodies=[b])
    assert s.bodies[0] is b


def test_same_body_in_two_structures_is_one_object():
    b = body(3)
    s1 = rsc.entity.StructureVoxel("a", material_references=["m"], bodies=[b])
    s2 = rsc.entity.StructureVoxel("b", material_references=["m"], bodies=[b])
    assert s1.bodies[0] is b
    assert s2.bodies[0] is b
    assert s1.bodies[0] is s2.bodies[0]
    # Mutation through one is seen through the other and the original.
    s1.bodies[0].voxel_size = 0.7
    assert s2.bodies[0].voxel_size == pytest.approx(0.7)
    assert b.voxel_size == pytest.approx(0.7)


def test_append_shares():
    b = body(2)
    s = rsc.entity.StructureVoxel("s", material_references=["m"])
    s.bodies.append(b)
    assert s.bodies[0] is b
    b.voxel_size = 0.3
    assert s.bodies[0].voxel_size == pytest.approx(0.3)


def test_setitem_replaces_by_reference():
    keep, other = body(2), body(2, voxel_size=0.05)
    s = rsc.entity.StructureVoxel("s", material_references=["m"], bodies=[keep])
    s.bodies[0] = other
    assert s.bodies[0] is other
    other.voxel_size = 0.4
    assert s.bodies[0].voxel_size == pytest.approx(0.4)


def test_insert_shares_and_orders():
    first, inserted = body(2), body(2, voxel_size=0.05)
    s = rsc.entity.StructureVoxel("s", material_references=["m"], bodies=[first])
    s.bodies.insert(0, inserted)
    assert s.bodies[0] is inserted
    assert s.bodies[1] is first


# ======================================================================================
# Distinct constructions stay distinct
# ======================================================================================
def test_distinct_bodies_do_not_alias():
    s1 = rsc.entity.StructureVoxel("a", material_references=["m"], bodies=[body(3)])
    s2 = rsc.entity.StructureVoxel("b", material_references=["m"], bodies=[body(3)])
    assert s1.bodies[0] is not s2.bodies[0]
    s1.bodies[0].voxel_size = 0.7
    assert s2.bodies[0].voxel_size != pytest.approx(0.7)


# ======================================================================================
# Embedded RSCRef members share by identity too
# ======================================================================================
def test_record_read_back_identity():
    s = rsc.entity.StructureVoxel("s", material_references=["m"])
    assert s.record is s.record


def test_assigned_record_is_shared():
    s = rsc.entity.StructureVoxel("s", material_references=["m"])
    record = rsc.entity.StructureVoxelRecord()
    s.record = record
    assert s.record is record


# ======================================================================================
# Copy semantics are unchanged by the holder
# ======================================================================================
def test_shallow_copy_shares_children():
    b = body(3)
    s = rsc.entity.StructureVoxel("s", material_references=["m"], bodies=[b])
    clone = s.shallow_copy(name="s2")
    assert clone.bodies[0] is s.bodies[0]


def test_deep_copy_isolates_children():
    b = body(3)
    s = rsc.entity.StructureVoxel("s", material_references=["m"], bodies=[b])
    clone = s.deep_copy(name="s2")
    assert clone.bodies[0] is not s.bodies[0]
    clone.bodies[0].voxel_size = 0.9
    assert s.bodies[0].voxel_size == pytest.approx(0.01)


# ======================================================================================
# Sharing reaches the archive as one pooled node
# ======================================================================================
def test_shared_body_is_pooled_once():
    shared = body(4)
    entities = [
        rsc.entity.StructureVoxel(f"h{i}", material_references=["m"], bodies=[shared])
        for i in range(5)
    ]
    world = rsc.World("shared", essences=[rsc.essence.Material("m")], entities=entities)
    assert _voxel_body_count(world) == 1


def test_distinct_bodies_are_pooled_each():
    entities = [
        rsc.entity.StructureVoxel(f"u{i}", material_references=["m"], bodies=[body(4)])
        for i in range(5)
    ]
    world = rsc.World("unique", essences=[rsc.essence.Material("m")], entities=entities)
    assert _voxel_body_count(world) == 5


# ======================================================================================
# A world list holds the objects it was given, like a body list
# ======================================================================================
def test_world_list_read_back_returns_the_same_wrapper():
    floor = rsc.entity.FloorFlat("ground")
    material = rsc.essence.Material("m")
    world = rsc.World("w", essences=[material], entities=[floor])
    assert world.entities[0] is floor
    assert world.essences[0] is material


def test_world_list_shares_the_object_it_was_given():
    floor = rsc.entity.FloorFlat("ground", height=0.5)
    world = rsc.World("w", entities=[floor])
    floor.height = 0.9
    assert world.entities[0].height == pytest.approx(0.9)
    world.entities[0].name = "renamed"
    assert floor.name == "renamed"


def test_same_object_in_two_worlds_is_one_object():
    floor = rsc.entity.FloorFlat("ground", height=0.5)
    first = rsc.World("a", entities=[floor])
    second = rsc.World("b", entities=[floor])
    assert first.entities[0] is second.entities[0]
    second.entities[0].height = 0.9
    assert first.entities[0].height == pytest.approx(0.9)


def test_world_list_append_and_insert_share():
    floor, pillar = rsc.entity.FloorFlat("ground"), rsc.entity.FloorFlat("pillar")
    world = rsc.World("w")
    world.entities.append(floor)
    world.entities.insert(0, pillar)
    assert world.entities[0] is pillar
    assert world.entities[1] is floor


def test_world_list_setitem_replaces_by_reference():
    floor, lava = rsc.entity.FloorFlat("ground"), rsc.entity.FloorFlat("lava")
    world = rsc.World("w", entities=[floor])
    world.entities[0] = lava
    assert world.entities[0] is lava
    # The object that was replaced is untouched.
    assert floor.name == "ground"


def test_world_list_setitem_takes_another_kind_of_entity():
    floor = rsc.entity.FloorFlat("ground", height=0.5)
    world = rsc.World("w", entities=[floor])
    world.entities[0] = rsc.entity.StructureVoxel("pillar", material_references=["m"])
    assert isinstance(world.entities[0], rs.RSC_StructureVoxel)
    assert floor.height == pytest.approx(0.5)


def test_world_list_setitem_leaves_a_shallow_copy():
    floor = rsc.entity.FloorFlat("ground")
    world = rsc.World("w", entities=[floor])
    clone = world.shallow_copy()
    assert clone.entities[0] is floor

    clone.entities[0] = rsc.entity.FloorFlat("lava")
    assert world.entities[0] is floor
    assert clone.entities[0].name == "lava"


def test_world_list_refuses_an_object_of_another_section():
    world = rsc.World("w")
    with pytest.raises(RuntimeError):
        world.entities.append(rsc.essence.Material("m"))
    with pytest.raises(RuntimeError):
        world.essences.append(rsc.entity.FloorFlat("ground"))
    assert len(world.entities) == 0
    assert len(world.essences) == 0


def test_world_list_element_outlives_its_world():
    world = rsc.World.load("data/env.rsct")
    name = world.entities[0].name
    entity = world.entities[0]
    del world
    reused = _reuse_freed_memory()
    assert entity.name == name


def test_world_list_element_outlives_being_deleted():
    world = rsc.World("w", entities=[rsc.entity.FloorFlat(_LONG_NAME)])
    floor = world.entities[0]
    del world.entities[0]
    reused = _reuse_freed_memory()
    assert len(world.entities) == 0
    assert floor.name == _LONG_NAME


def test_entity_in_two_slots_is_two_objects_after_pickle_and_after_a_file(tmp_path):
    floor = rsc.entity.FloorFlat("ground")
    shared = body(2)
    world = rsc.World(
        "w",
        essences=[rsc.essence.Material("m")],
        entities=[
            floor,
            floor,
            rsc.entity.StructureVoxel("a", material_references=["m"], bodies=[shared]),
            rsc.entity.StructureVoxel("b", material_references=["m"], bodies=[shared]),
        ],
    )
    assert world.entities[0] is world.entities[1]

    # A world list writes its element in every slot, and a body is stored one time.
    copies = [pickle.loads(pickle.dumps(world))]
    for filename in ("world.rsct", "world.rscb"):
        path = os.path.join(tmp_path, filename)
        world.save(path)
        copies.append(rsc.World.load(path))
    for copied in copies:
        assert copied.entities[0] is not copied.entities[1]
        assert copied.entities[0].name == copied.entities[1].name == "ground"
        assert copied.entities[2].bodies[0] is copied.entities[3].bodies[0]


# ======================================================================================
# A variant alternative read from a field or a variant keeps its owner alive
# ======================================================================================
def test_variant_value_outlives_its_variant():
    variant = rs.RSC_EntityVariant(rsc.entity.FloorFlat(_LONG_NAME))
    floor = variant.value
    del variant
    reused = _reuse_freed_memory()
    assert floor.name == _LONG_NAME


def test_variant_field_outlives_its_owner():
    account = rsc.simulation.UserAuthenticationConstantAccount(_LONG_NAME, "secret")
    user = rsc.simulation.User(
        authentication=rsc.simulation.UserAuthenticationConstant(accounts=[account])
    )
    authentication = user.authentication
    del user, account
    reused = _reuse_freed_memory()
    assert authentication.accounts[0].name == _LONG_NAME


# ======================================================================================
# A view of a variant member shows what the member is assigned, when the type is the same
# ======================================================================================
def test_variant_value_view_shows_a_new_value_of_the_same_type():
    variant = rs.RSC_EntityVariant(rsc.entity.FloorFlat("before", height=0.5))
    view = variant.value
    variant.value = rsc.entity.FloorFlat("after", height=0.9)
    assert view.name == "after"
    assert view.height == pytest.approx(0.9)
    assert variant.value is view


def test_variant_field_view_shows_a_new_value_of_the_same_type():
    account = rsc.simulation.UserAuthenticationConstantAccount
    user = rsc.simulation.User(
        authentication=rsc.simulation.UserAuthenticationConstant(
            accounts=[account("before", "secret")]
        )
    )
    view = user.authentication
    user.authentication = rsc.simulation.UserAuthenticationConstant(
        accounts=[account("after", "secret")]
    )
    assert view.accounts[0].name == "after"
    assert user.authentication is view
