# RSC references

An RSC object is a node, a C++ object that C++ and Python both reach through a shared pointer. A
characterization is a graph of such nodes. The kind of a member decides which nodes a copy shares,
which object a read returns and what a write reaches. Scripts and the create layer depend on every
row of the tables here. The engine terms, such as handle, command and archive, are in
[architecture.md](architecture.md).

## Kinds of member

A member of an RSC class is a value, a ref or a vec. The owner of a member is the object the
member belongs to, and a slot is a position in a vec.

| Kind | Declared as | Examples | In a copy of its owner |
| --- | --- | --- | --- |
| Value | A plain member: a scalar, a string, a `std::vector`, a nested struct or an `RS_Variant` | `name`, `material_references`, `simulation.vision`, `vision.denoise` | Copied |
| Ref | `RSCRef<T>` | `world.simulation`, `structure.record` | Shared. Both owners reference the same node |
| Vec | `RSCVec<T>` or `RSCVec<Base, Variant>` | `structure.bodies`, `world.entities` | The list is copied and every node in it is shared |

`RSCVec<Base, Variant>` is a vec whose elements are nodes of several types, for example
`RSCVec<RSC_EntityBase, RSC_EntityVariant>`. `Base` is the abstract base class of those types, so
a single vec stores nodes of all of them. `Variant` is an `RS_Variant` that lists the types the vec
accepts, and an alternative is one of them. The seven lists of `RSC_World` are declared this way:
`resources`, `essences`, `entities`, `records`, `signals`, `recorders` and `controllers`.

| Rule | Reason |
| --- | --- |
| A vec with a `Variant` checks the type of a node in `push_back(ref)`, `insertRef` and `setRef`, the methods that put a node in. It throws `RS_InvalidCharacterizationException` for a null ref and for a type that is not listed. | Every element converts to the variant later, when the supervisor turns the world into commands and when the archive writes it. |
| `push_back(const T &)`, `emplace_back`, `set` and `insert`, the methods that copy a `T` by value, do not compile on a vec with a `Variant`. | `Base` is abstract, and a copy through it keeps the base part only. |
| `getVariant(i)`, `getAlternativeIndex(i)` and `push_back(variant)` compile only on a vec with a `Variant`. `getVariant(i)` copies the element into a variant, and `push_back(variant)` makes a new node with a copy of the alternative. | Only that vec has both the base class and the list of types. |

In Python, appending or assigning an object that is not of the base class raises `RuntimeError`
from the cast in the binding, before the vec checks anything.

## What a copy shares

| Copy | Value members | Ref and vec members |
| --- | --- | --- |
| The copy constructor in C++, `shallow_copy()` in Python | Copied | The copy references the same nodes |
| `deepCopy()` in C++, `deep_copy()` in Python | Copied | Every node is copied one time. Two places that shared a node share its copy |
| pickle, `copy.deepcopy`, `copy.copy` | Copied | Every node is copied. A node behind a ref or in a vec without a `Variant` is stored one time and shared in the result. A vec with a `Variant` writes its element in every slot, so a node in two slots becomes two nodes |
| `save` to a `.rsct` text file or a `.rscb` binary file, then `load` | Copied | Every node is copied. A node behind a ref or in a vec without a `Variant` is stored one time and shared in the result. A vec with a `Variant` writes its element in every slot, so a node in two slots becomes two nodes |

`copy.copy` is a pickle round trip, so it returns a deep copy. `shallow_copy()` is the shallow one.
`shallow_copy` and `deep_copy` take `field=value` arguments that set fields on the copy.

An entity in two slots of `world.entities` is one node. After pickle, or after `save` and `load`,
the two slots are two nodes. A body shared by two structures is still one node.

## What a read returns

A view is a Python object that points into the memory of its owner.

| Read | Returns | Lifetime |
| --- | --- | --- |
| A ref member, an element of a vec | The Python object of the node. For a node that Python put there, it is the object that was assigned or appended | The returned object shares the node |
| A value member that is a struct or a variant, `variant.value` | A view of the member inside its owner | The returned object keeps the owner alive |
| An element of a `std::vector` value member | A view of the element for a struct, a copy for a scalar or a string | A view keeps the owner alive |

A node made in C++, for example by `load`, gets its Python object at the first read. A later
read returns that object while Python has a reference to it. After the last reference is dropped,
the next read makes a new Python object for the same node.

```python
floor = rsc.entity.FloorFlat("ground")
world = rsc.World("w", entities=[floor])
assert world.entities[0] is floor
```

## What a write reaches

| Write | Effect | Seen by |
| --- | --- | --- |
| `node.field = value` | Writes the node | Every owner that references the node, a shallow copy included |
| `owner.ref_member = other` | The ref references the node of `other` | This owner. An owner that shared the old node still references it |
| `vec[i] = other` | The slot references the node of `other`. The object that was in the slot is unchanged and stays valid | This vec. A shallow copy of the owner still has the old object |
| `vec.append(other)`, `vec.insert(i, other)` | A new slot references the node of `other`, with no copy | This vec |
| `del vec[i]`, `vec.clear()` | Removes slots | This vec |
| Assigning a variant value member, `variant.value = x` | Copies `x` into the member. The alternative the member had is destroyed, and the copy is built in the same memory | The owner. A view read from the member earlier points at that memory. Read the member again, as the section on reading again states |
| A handle call such as `handle.add_entity(x)` | Copies `x` into a command | The running world has its own copy. A later write to `x` does not reach it |

```python
night = world.shallow_copy(name="night")
night.entities[0] = rsc.entity.FloorFlat("lava")
assert world.entities[0] is floor

floor.height = 0.9
assert world.entities[0].height == floor.height
```

## Where a variant is used

A variant stores its alternative by value. A Python object has its own memory, so it cannot share
memory with an alternative. A container that Python reaches by reference therefore stores nodes.

| Place | Why a variant fits there |
| --- | --- |
| The arguments of a command, the parameters and return values of a handle | A command has its own copy, passed by value from thread to thread |
| The kernel manager and the io manager, where a type selects a manager | `visit` gives the concrete type at compile time |
| The archive and the remote protocol | The bytes name an alternative by its position in the variant |
| The second parameter of `RSCVec` | It is the single list of the types a vec accepts |
| A value member such as `vision.denoise` | The owner has exactly one of the alternatives, and a copy of the owner copies it |

## Read again after a write

A view is valid while the memory it points at has the object the view was made for.

| Rule | Reason |
| --- | --- |
| After a variant value member is assigned, read the member again before using it. | The assignment builds the new alternative in the memory the old view points at. A view of the same type shows the new value. A view of another type reads that memory with the wrong layout. |
| After a `std::vector` value member grows or shrinks, read its elements again. | The vector moves its elements to new memory. |
| An object read from a ref member or from a vec stays valid after a write to its slot. | It shares the node, and the write changes which node the slot references. |

## Changing a row

Every row of these tables is a key behavior. A change to a row is reported to the user first, with
the consequence a script sees, and is made after the user authorizes it. A bug fix must leave
every row as it is.
