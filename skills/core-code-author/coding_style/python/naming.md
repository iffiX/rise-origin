# Python naming

How to name a method, a variable, a container, a class, a module and a file on the Python
side, so a reader learns the structure without opening a body.

## Example: the four shapes at once

```python
# BAD
num_voxels = 0                       # noun first
structure_referenced = False         # bare predicate
session = []                         # singular container
def _voxel_signatures(self): ...     # computes, no verb
def check_point(self, p): ...        # says nothing about what it does

# GOOD
voxel_num = 0
is_structure_referenced = False
sessions = []
def _get_voxel_signatures(self): ...
def get_material_sid_at_point(self, point): ...
```

## Rules

- Classes are `CamelCase`, everything else is `snake_case`: methods, variables, module-level
  constants in upper snake case, modules and files in `under_score`.
- A method that computes, looks up, constructs, or otherwise does work starts with a common
  verb. Only a method returning one of its own stored attributes may omit it.
- Every bool variable and every bool-returning method starts with `is_` or `has_`.
- Variables read qualifier first, noun last: `voxel_num`, `block_num`, `rigid_body_num`.
- Containers are plural. An uncountable element takes its unit noun.
- A component of a public class carries the parent's name.
- Ordinary software engineering vocabulary only, nothing fancier and nothing plainer.
- A member or argument name must agree with its type's vocabulary. `frame: Pose` is banned.
- The seven rsc nouns are reserved and may not name a new create-layer concept.
- This is a world engine. "Simulation" names only the `RSC_Simulation` parameter block.

## Verb prefixes on methods

Keep the verb set small and common: `get`, `make`, `compute`, `resolve`, `parse`, `build`,
`find`, `iterate`, `apply`. So `_geometries_mesh` becomes `_make_geometries_mesh`,
`_urdf_inertial` becomes `_get_urdf_inertial`, `_voxel_signatures` becomes
`_get_voxel_signatures`.

`make` is allowed in Python, and only in the create module. Real ones in this tree:
`get_pose`, `get_bounds`, `find_node_by_name`, `iterate_subtree_nodes`,
`_resolve_node_in_scope`, `_get_node_pose_in_self`.

Reuse a verb already used in the file rather than introducing a new one. Pre-existing
violators in a file you touch, such as `_pose_matrix` or `_sphere_mask`, are worth fixing.

## Bool prefixes

Every bool attribute and every bool-returning method starts with `is_` or `has_`. Real ones
in this tree: `is_fixed` on a `Draft` node, `is_deterministic` on a create module. Never a
bare predicate like `structure_referenced`, `fixed` or `enabled`.

## Noun last on measures

`voxel_num`, `block_num`, `elem_num`, `group_num`, never `num_voxels` or `num_active`. The
thing comes first and what is measured comes last, so grepping by the noun groups every
count together. This applies to counts most often but is the general rule for any measure
noun. Check the surrounding scope for an existing name of the same shape first.

## Containers are plural

Name a container by the plural of what it holds: `sessions`, `controllers`, `records`,
`children`, `nodes`. Not `session` for a list of sessions.

An uncountable element does not get pluralized. Name the unit and pluralize that:
`rgb_frames` not `rgbs`, `data_chunks` not `datas`, `memory_blocks` not `memories`.

Three or four parallel containers indexed in lockstep become one container of one dataclass.

```python
# BAD, the indices can drift apart
stream_name = []
stream_rgb = []
stream_width = []
stream_height = []

# GOOD
streams: List[Stream] = []
```

Apply this to new code now. A singular container in old code is not a bug to fix on sight.

## Dependent classes carry the parent's name

If B is a smaller part of the public class A, name A `SomeTool` and B `SomeToolComponent`,
and place B directly before A in the file. Real groups in this tree: `DraftPlanViewBox` and
`DraftPlanViewCluster` declared right before `DraftPlanView`, `EditorJournalEntry` right
before `EditorJournal`, `EditorMaterialRequireTable` and `EditorMaterialDataTable` in
`editor/material.py`.

Prefer longer method names that say what the method does or returns. `check_point()` reads
like "checkpoint" and hides that it returns the material sid at a world point.

## Two or three words, and care with one

A member or a method is usually two or three words that say what it holds or does. One word
is not refused, but it is a decision to make on purpose, not a default. It fits in two cases.

- A member that is one noun and the class holds exactly one of that kind: `_journal`,
  `_cache`, `_editor`. A class may hold several locks, queues or threads, so those say which:
  `_realize_queue_lock`, `_monitor_thread`.
- A method whose one word the repo already agrees on and that shortens every use of the
  class a great deal: `size()`, `data()`, `realize()`. Ask whether the new one is in that
  company before writing it.

No adjective or bare state word as a member. `_suspended`, `_in_flight`, `_pending` say a
state and hide the noun. Write the noun: `_suspended_drafts`, `_in_flight_realizations`.

```python
# BAD
self._suspended = []
self._lock = threading.Lock()
def _prepare(self, ...): ...
def _check(self, ...): ...
def _finish(self, ...): ...

# GOOD
self._suspended_drafts = []
self._realize_queue_lock = threading.Lock()
def _prepare_draft(self, ...): ...
def _check_draft_under_lock(self, ...): ...
def _finish_draft(self, ...): ...
```

## Plain common words only

Use the ordinary vocabulary of software engineering. Two failures, one on each side.

| Failure | Bad | Good |
| --- | --- | --- |
| Fancy or figurative | `axis` for a grid dimension | `dimension` |
| Fancy or figurative | `cadence` for an interval | `interval` |
| Fancy or figurative | `relief` for bark surface | `detail` |
| Fancy or figurative | `look` for an optical property | `optical_mid`, `optical_mid_grid`, `*_optical_mids` |
| Fancy or figurative | `swell`, `knuckle` | "short and wide", "thick piece" |
| Fancy or figurative | `release` for freeing memory | `clear` |
| Over-plain dodge | "hold the entity out of the step" | "the entity does not participate in simulation, control and record" |
| Over-plain dodge | "take part in" | "participate" |

The test: would this word appear in ordinary software engineering writing about this
mechanism? If yes, use it even when a simpler everyday word exists. `participate`,
`register`, `commit`, `reference`, `transaction` are ordinary engineering words and are the
right ones. `release` stays in use for module version releases only. When a precise term
seems necessary and is outside engineering usage, ask first. When the user supplies the verb,
use that verb.

## A name must agree with its type

```python
# BAD
frame: Pose = Pose()

# GOOD
relative_pose: Pose = Pose()
```

Pick a name from the type's own vocabulary, or rename the type. A mismatch between the two
is rejected on sight.

## The seven reserved rsc nouns

**entity, essence, resource, signal, record, recorder, controller** are rsc vocabulary and
may not name a new concept in `rise_origin/create`. `MaterialRecord` was banned for this.

```python
# BAD
class MaterialRecord: ...
class ModuleSignal: ...

# GOOD
class MaterialRequire: ...
class ModuleDeclaration: ...
```

Fields that literally hold rsc objects, such as a bundle's `entities` and `essences` lists,
are fine; new classes and members are not. Before naming anything in `rise_origin/create`,
check the name against the seven nouns, then prefer the design docs' own vocabulary:
require, provide, spec, use, bundle, declaration.

## World engine, not simulator

The thing that runs is a world. The whole API is shaped around `hello(world)`. Say "world",
"running world", "engine", "instance" in names, docstrings and comments. Reserve "simulation"
strictly for the internal simulation parameter block, the `RSC_Simulation` config with time
step and solver settings, and its Python wrapper `Simulation` in
`rise_origin/rsc/simulation/`. An instance runs a world, never a "sim".

## Files and modules

Files and directories use `under_score`, never a hyphen, never `CamelCase`. A file is named
after the one concept the module owns: `draft.py`, `folder_manager.py`, `granite_boulder.py`,
`weber_penn.py`. No `utils.py`, `helpers.py` or `misc.py` dumping ground inside a package.
`rise_origin/create/utils/` is the one shared-primitive package and even there each module
owns one concept, such as `torch_device.py`.

## Chinese replies keep the terms in English

When writing to the user in Chinese, keep every technical term in English: cell, tile, bin,
band, halo, box, level set, particle, union, march, corner. Never translate them, `cell` as
`格子` was rejected. Write the Chinese sentence around the English noun, for example
"320 × 320 列的 cell", "halo 里的 band".
