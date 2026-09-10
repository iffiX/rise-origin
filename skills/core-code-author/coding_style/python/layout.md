# Python layout

A file reads as a coherent thesis: related items grouped, ordered in a progression a reader
can follow from the top. A pile of items with no order is unacceptable.

## Example: helper placement and class order

```python
# BAD, module-level helper for one class, private method above the public API,
#      lookup table sitting between methods
def _make_geometries_mesh(shapes):
    ...

class StructureVoxel:
    def _get_voxel_signatures(self): ...
    MATERIAL_KINDS = ("rock", "wood")
    def build(self): ...

# GOOD, public vars, private vars, public methods, private methods, static helpers last
class StructureVoxel:
    MATERIAL_KINDS = ("rock", "wood")

    _FACE_OFFSETS = ((1, 0, 0), (0, 1, 0), (0, 0, 1))

    def __init__(self, shapes): ...

    def build(self): ...

    def _get_voxel_signatures(self): ...

    @staticmethod
    def _make_geometries_mesh(shapes): ...
```

## Rules

- Organization comes first. If a file is already disorganized, stop and reorganize it before
  any other work.
- Class member order is public variables, private variables, public methods, private
  methods. All variables come before all methods.
- Helpers are `@staticmethod` privates at the end of the class, called through `cls._name`
  or `self._name`.
- No module-level helper functions for class logic.
- Never split a helper into its own module.
- Format with black.
- Do not extract a tiny helper that looks like an existing function.
- No `Callable` or lambda parameter unless it is a genuine callback.
- Mirror the closest sibling.
- Keep the change small. Do not restructure code you were not asked to restructure, do not
  add a layer for a case nobody has, and do not generalize something used once.

## Organize before anything

Every file presents a logical flow. Group related items and order them in a natural
progression, for example a test file going construct, validate, run, control, guard after
end. Give each unit a name and a docstring that states what it covers, and give the file a
top docstring laying out the flow. Disorganized code does not count and gets deleted
whether or not it works, so reorganizing a disorganized file is the first task, before the
change you came to make.

## The file top

Two SPDX comment lines, then the module docstring, then imports, then `__all__`, then the
module's error classes, then the classes.

```python
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The pose: a position and orientation pair in one draft's frame."""

from dataclasses import dataclass, field

from rise_origin import RQuat3rf, RVec3rf

from ..data.box import AABB

__all__ = ["Pose"]
```

Imports come in groups separated by a blank line: standard library, then the bound engine
types from `rise_origin`, then project modules. Sort alphabetically inside each group.

## Class member order

The order is strictly public variables, private variables, public methods, private methods,
with the private static helpers last of all.

All variables come before all methods because Python has no private-field declaration
section, so grouping the class-level private variables, the `_FOO = ...` constants and
lookup tables, right after the public variables and before any method reads cleanly.

## Helpers are static privates at the class end

Fold each helper into the class that uses it as a `@staticmethod` with a leading-underscore
name, and place all such helpers at the end of the class, after the public methods. Call
them through `cls._name(...)` or `self._name(...)`. Defining them at the end is fine because
Python resolves the reference at call time.

A helper used by only one class goes inside that class. A module-level function is
acceptable only when it is shared by several classes or functions in the same file, or is a
substantial standalone algorithm, and then it must live at the file top, before any class
definition, never sandwiched between classes. `_apply_perspective` in
`rise_origin/rsc/entity/camera.py` is the shared-in-one-file case, and it sits above every
class in that file.

Never give a helper its own module. The one shared-module exception is genuinely
cross-cutting primitives reused across many files, such as the tuple to vector coercers in
`rise_origin/rsc/_utils.py`.

## black

Format every Python file with black. Do not hand-format what black settles, and do not argue
with it in the diff.

## No tiny lookalike helpers

Do not add a private helper when all three hold: it is 3 to 5 lines, it is very similar to
an existing function such as a guarded wrapper or a variant taking a different argument, and
a first-time reader could not tell from the two names what separates them. Write the lines
inline at each use instead, even four times.

```python
# BAD, a reader cannot tell these two apart
def _release_grid(self, grid_id): ...
def _release_entry_grid(self, entry): ...

# GOOD, the two lines written inline at each of the four call sites
self._release_grid(entry.grid_id)
```

The question before extracting: would the second name confuse someone reading the class cold?
If yes, inline it. A helper earns its name only when it is a thing someone can state plainly.
A stateless one-method class is not a concept either.

## No `Callable` parameters

Passing a `Callable` parameter is forbidden unless the callee genuinely needs a callback: a
function it must execute whose implementation truly varies per call site. Wiring an object's
own method through as a function parameter to dodge an import is banned. Pass the object, or
move the logic into the object that owns the dependency.

```python
# BAD, the editor's create door smuggled in as a function to avoid importing editor.py
class EditorMaterialResolver:
    def resolve(self, root, create: Callable): ...

# GOOD, the logic lives in the editor that owns the dependency
class Editor:
    def resolve_materials(self, root): ...
```

Real strategy points are allowed: a serializer's store-this-blob hook, a math field function
such as an sdf. A stateful class instance with `__call__` as its one verb, the `Field`
subclasses holding dials and salt as members and called as `field(grid)`, is an object, not
a smuggled callable. The ban targets a bare function, a lambda or a bound method passed as a
parameter to stand in for an object.

## A local def as the one repeated block

One exception, and it is about reading, not about passing. When a function repeats the same
block over several members that differ only in kind, a `def` of more than one line written
inside that function and called right there is the easiest form to read, easier than several
copies and easier than a private method whose body sits a screen away. Write it, and name it
like a method: a verb and a noun, two words or more, `gather_records`, never `gather` or
`f`. It stays local, it is never stored, never passed, and never outlives the function. A
one-line `lambda` is not this exception; it is either a genuine callback or a comprehension.

```python
# GOOD, one block over three tables, read once
def gather_records(managers):
    for name, manager in managers.items():
        ...
        ...
        ...

gather_records(self._structure_managers)
gather_records(self._camera_managers)
gather_records(self._sensor_managers)
```

## Mirror the siblings

A new module built next to existing siblings copies the sibling's structure exactly: same
file top, same import grouping, same class order, same method set and order, same naming
pattern, same docstring style. Open the closest sibling, for example `granite_boulder.py`
when adding another rock kind, and copy it line for line, changing only what is semantically
different. A module that deviates from its siblings reads as foreign and breaks the thesis
rule.
