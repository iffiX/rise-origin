# Python docstrings

A docstring states what the thing is, then documents every parameter in its own `Args:`
entry. Parameter semantics never live in a prose paragraph.

## Example: a public method

```python
# BAD, parameter semantics buried in prose
def get_bounds(self, node=None, rotation=None) -> AABB:
    """Return cover bounds in this draft's frame. With ``node=None`` the whole
    subtree is bounded, and passing a rotation bounds the subtree under that
    hypothetical orientation at its current position instead.
    """

# GOOD, description holds only what is not tied to one parameter
def get_bounds(self, node=None, rotation=None) -> AABB:
    """Return cover bounds in this draft's frame.

    Args:
        node: The sub node whose subtree is bounded, given directly or by name;
            ``None`` bounds the whole subtree of this draft.
        rotation: Bounds the subtree's cover under this hypothetical orientation
            at its current position; ``None`` keeps the current orientation.

    Returns:
        The axis-aligned cover bounds.

    Raises:
        RS_InvalidArgumentException: If the node lies outside this draft's subtree.
    """
```

## Rules

- Every public API docstring is Google style: a description, then an `Args:` entry for every
  parameter, plus `Returns:`, `Raises:` and `Note:` when they carry a contract, always in that
  order. A binding's docstring in the `rspy_*` files follows the same shape.
- The description holds only behavior not tied to one parameter. Every per-parameter fact
  moves into its `Args:` entry. Redistribute the information, never delete it.
- Constructor parameters are documented under the class docstring's `Args:`, matching the
  rsc wrappers. A dataclass uses `Attributes:` instead.
- A private method gets one terse line and no sections.
- Module and class docstring briefs stay within 5 lines of prose.
- No all-caps emphasis words. Plain sentence case, identifiers and real acronyms excepted.
- Never write the standalone word "ours".
- Use the shortest sentence that names the mechanism, the same rule as a comment.
- The first line names the thing it sits on. A class docstring starts with what the thing is, a
  method docstring starts with its verb.

## The first line names the thing it sits on

A reader who covers the `class` or `def` line must still be able to say what kind of thing is
declared.

```python
# BAD, names what the class contains and never says what the class is
class Mailbox:
    """Values posted by any thread, kept in the order they arrive."""

# GOOD
class Mailbox:
    """A mailbox that any thread posts values into, taken out in the order they arrived."""

# GOOD, a method starts with its verb
def get_bounds(self) -> AABB:
    """Return cover bounds in this draft's frame."""
```

## Where the parameters are documented

```python
# Class docstring carries the constructor's Args.
class Draft:
    """A node of the build tree: the thing being made.

    Args:
        editor_access: The access wall of the owning editor; the only door a
            node or module body ever holds.
        name: Node name; sibling names uniquify on insert.
        is_fixed: Whether this node's content stands permanently fixed.
    """

# A dataclass documents its fields under Attributes.
@dataclass(frozen=True)
class Pose:
    """A position and orientation in the frame of the draft whose method
    takes or returns it.

    Attributes:
        relative_position: Position ``(x, y, z)`` in meters.
        orientation: Unit quaternion ``(x, y, z, w)``.
    """
```

## A private helper gets one line

```python
# BAD, sections on a private helper
@staticmethod
def _make_geometries_mesh(shapes):
    """Build the mesh.

    Args:
        shapes: The shapes.

    Returns:
        The mesh.
    """

# GOOD
@staticmethod
def _make_geometries_mesh(shapes):
    """Build one mesh from the shape list."""
```

## The brief stays within 5 prose lines

Structured sections such as `Args`, `Attributes`, `Settings` and `Returns` are not counted.
The prose paragraph on top is. State what the thing is and the one or two defining
mechanisms, then stop. A 19-line class brief was rejected as too wordy. Details belong on
the `Args:` entries or in the method docstrings.

```python
# BAD
class Draft:
    """A node of the build tree ... (nineteen lines of mechanism) """

# GOOD
class Draft:
    """A node of the build tree: the thing being made.

    A node holds an author-chosen local frame, a box cover, declared material
    requires, plain rscs, and loose tags and annotations. Drafts never touch the
    Editor; every node holds only an editor access.

    Args:
        editor_access: The access wall of the owning editor.
    """
```

## No all-caps emphasis

```python
# BAD
"""Voxelize the tree into BOXES. ORDER IS CONTRACT, THICK LIMBS come first."""

# GOOD
"""Voxelize the tree into boxes. The order is a contract, thick limbs come first."""
```

Identifiers and real acronyms keep their own casing, so `RSC_Simulation`, `RGB`, `AABB` and
`JSON` are fine.

## Never write "ours"

The paper versus not-a-paper distinction is real in this codebase, but the standalone word
reads badly.

```python
# BAD
"""Small-scale carving of the bark surface; ours."""
"""Named deviations, all ours."""

# GOOD
"""Small-scale carving of the bark surface, not from a paper."""
"""Our small-scale carving of the bark surface."""
```

Plain "our small-scale carving" as an adjective is fine. Dropping the tag and letting the
description stand is also fine.
