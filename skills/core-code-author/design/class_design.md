# Class design

How to design one class here, in the order you actually decide things. The mechanical rules, where
members sit, how a header is ordered, how a name is spelled, are in
[../coding_style/cxx/](../coding_style/cxx/) and [../coding_style/python/](../coding_style/python/).

The pair to hold in mind, the create material resolver before and after:

```python
# BAD, one stateless class holding the data and running the verb at once.
class MaterialResolver:
    def resolve(self, node, requires, registry, cache): ...

# GOOD, two tables manage the data, the Editor runs the verbs.
class EditorMaterialRequireTable:  # the declared requires
    def add_requires(self, requires): ...
    def get_requires(self): ...

class EditorMaterialDataTable:     # the resolved material rscs
    def add_essence(self, essence): ...
    def has_material(self, name): ...

class Editor:                      # the verbs over both tables
    def create(self, name, settings): ...
    def realize(self): ...
```

## Step 1, write the sentence

Say in one plain line what the class manages. "What each component in a session owns." "One force
signal, from its characterization to its device buffer."

- If you cannot write that line, it is two classes, or it is none.
- A class with no state, or with a single method, is not a concept. Fold its lines into its owner.
- Check first whether a class already holds that role. If one does, add to it.

## Step 2, decide whether it manages data or runs verbs

Never both in one class.

| | Table class | Owner class |
| --- | --- | --- |
| Manages | Data, one kind of it | The verbs over that data |
| Methods | `add`, `set`, `get`, `find`, `has`, `remove` | `attach`, `run`, `step`, `commit`, `create`, `compile` |
| Reaches its owner | Never | Holds the tables |
| Real ones | `RS_WorldSessionDatabase`, `RS_WorldUserDatabase`, `EditorMaterialRequireTable` | `RS_WorldSession`, `RS_KernelManager`, `Editor` |

`RS_WorldSessionDatabase` is the model. Its whole api is set, remove, find an owner, list one kind,
read and write json. It runs nothing. `RS_WorldSession` does the running.

Dependencies point one way. A table never reaches up into its owner, and no class touches another
class's privates.

## Step 3, pick the root it nests under

There are four roots. Every other class is a component of one of them, by name and by location.

| Root | What nests inside |
| --- | --- |
| `RiseOrigin` | The process entry. `hello(world)` starts a local world, `connect(url, ...)` attends a served one. |
| `RS_World` | One running world: kernel manager, validator, message log, recorder table, controller table, user database. |
| `RS_WorldSession` | The component world: pool, raw handle, callback, message broker, session database, components. |
| `Editor` | The editing world: journal, realization cache, scene index, material tables, folder manager, access wall, root draft. |

- A flat list of parallel nouns (Session, Draft, Cache, Contract, Manager) is refused. Name the root
  that owns your class before you write it.
- A new root has to be shown orthogonal to these four first.
- Same rule for files. Do not flatten a package into many top-level files. The create layer groups
  into `data/`, `draft/`, `editor/`, `protocol/`, `algorithm/`, `modules/`, `utils/`.
- A component of a public class carries the parent's name and sits directly before it:
  `RS_KernelStructureVoxelReference` before `RS_KernelStructureVoxelManager`, `EditorJournalEntry`
  before `EditorJournal`.

## Step 4, choose the members

- A member's name must agree with its type. `frame: Pose` is banned, either the member is
  `relative_pose` or the type is renamed. Copy `RS_WorldSession::_callback` being an
  `RS_WorldCallback` and `_database` being an `RS_WorldSessionDatabase`.
- Pass what the class needs as named constructor arguments: `RS_WorldSession(handle, callback,
  session_path)`. No settings bag threaded between classes. Where a framework demands a
  configuration object, build it privately inside the constructor.
- No `Callable` or lambda parameter to smuggle in an object dependency. A function parameter is
  allowed only as a genuine callback, such as `RS_WorldCallback::Callback`.

## Step 5, choose the method names

- Spell out the object and the action, even when it makes the name longer. `check_point()` reads as
  "checkpoint" and hides that it returns the material sid at a world point. The name is
  `get_material_sid_at_point`. Compare `getRigidBodyPositionFromRelativeAnchor`.
- Fewer, clearer concepts beat many thin ones.

## Step 6, if it is an RSC or a kernel sub manager

An RSC is a description, never a machine.

- It holds fields and `operator==`, no device memory and no physics.
- Its behavior is the hooks every RSC overrides and only those: `_validate`, `_read`, `_write`,
  `_deserialize`, `_serialize`, `_shallowCopy`. A new RSC adds fields and fills those. It does not
  grow verbs.
- `RSCRef<T>` embeds one sub characterization, `RSCVec<T>` many, so a copied parent shares children.
- A family is a variant listed once in `rsc_world.h`. A new kind is appended in place.
- Never name an rsc concept "object". That word means one sub part of a record or a signal, as in
  `RS_WorldObjectGroupMetaDataBase`.

A kernel sub manager holds exactly one characterization and its device form. Copy
`RS_KernelForceManager`: a `SupportedRSC` variant, a constructor that binds and builds and is the
only place it throws, the four `RS_KernelDataManager` calls `commit`, `decommit`, `retire`,
`unretire`, then plain reads. Its whole state is one thing, this signal's live form. Where it may
throw is in [misc.md](misc.md).

## Step 7, place it in the file

- The file presents one logical flow. Related items grouped, groups ordered so a reader starting at
  the top understands what the file does, in that order.
- A pile of classes with no narrative is not acceptable. Disorganized code does not count and gets
  deleted whether or not it works.
- If the file you are adding to is already disorganized, reorganize it first. That comes before the
  change you came to make.
- The top-of-file docstring lays out the flow. `rsc_world.h` groups its includes under resource,
  essence, entity, record, signal and I/O, in the order its variants are then declared.
- No banner or heading comments unless asked.

## Step 8, if you were asked for a redesign

The answer is the design as it will stand, never a list of changes against what is there.

- Per file and class: one sentence saying what it manages, then a member list with one short line
  per member.
- Write it as if the old design never existed. No diff framing, no "currently ... instead we will".
- No abstract phrases. "Genuine state" and "the plain result value" name nothing.
- Stop at any call the user may dislike and ask, rather than closing the hole yourself. See
  [../agent_work_rule/report.md](../agent_work_rule/report.md).
