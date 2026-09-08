# Python class shape

How a class in `rise_origin/create/` and `rise_origin/rsc/` is put together: which decorator
a helper takes, what `from_xxx` means on a bound type, and the shapes the wrappers and data
classes already follow.

## Example: the helper decorator

```python
# BAD, switched to @classmethod only to reach a sibling helper
class StructureVoxel:
    @classmethod
    def _get_voxel_signatures(cls, shapes):
        return cls._make_geometries_mesh(shapes)

# GOOD, both static, sibling reached through the class name
class StructureVoxel:
    @staticmethod
    def _get_voxel_signatures(shapes):
        return StructureVoxel._make_geometries_mesh(shapes)
```

## Rules

- Stateless private helpers are `@staticmethod`. Do not mix `@staticmethod` and
  `@classmethod` for them without a real reason.
- Reserve `@classmethod` for a method that actually constructs through `cls`.
- `from_xxx` on an `RS_` or `R` type is an instance method, not a static factory.
- Never bind `from_xxx` as a static; expose a constructor overload instead.
- An rsc wrapper subclasses the bound `RSC_*` type and documents its constructor parameters
  under the class docstring's `Args:`.
- A plain value type is a frozen dataclass with an `Attributes:` docstring.
- A module that can fail declares its own error class at the top, named after the module and
  deriving from `RuntimeError`.
- Annotate every public parameter and return type.

## `@staticmethod` over `@classmethod`

Using `@classmethod` only to reach a sibling helper is needless inconsistency; the decorator
should signal genuine use of `cls`. Reserve `@classmethod` for the real alternative
constructors, such as a pure-Python `from_mesh`. Everything else is a `@staticmethod`.

## `from_xxx` means two different things

In plain Python, `from_xxx` is a static or class method returning a new instance, a factory:
`Annotation.from_json(record)`.

In this engine's C++, `fromXXX` is symmetric to `toXXX` and is an instance method that
operates on or mutates an existing object. `RS_Version::fromString` parses into the version
it is called on and pairs with `toString()`.

`RS_XXX` and `RXXX` types seen in Python are C++ bindings, the prefix is the tell, so the
C++ rule governs them.

```python
# BAD, treating a bound from_xxx as a Python factory
version = RS_Version.from_string("2.0.0")

# GOOD, instance method paired with to_string
version = RS_Version()
version.from_string("2.0.0")
```

The binding cannot make one name both a static factory and an instance method; the
descriptor is one or the other and mixing them conflicts. When you actually want "make a new
one from X", expose a constructor overload instead, `nb::init(...)` in this repo's nanobind
layer, `py::init(...)` under pybind. Never rebind the `from_xxx` name as a static.

## An rsc wrapper subclasses its bound type

A wrapper in `rise_origin/rsc/` subclasses the bound `RSC_*` class, takes keyword arguments
with defaults of `None`, and writes only what was supplied so an omitted argument keeps the
engine's built-in default. The constructor parameters are documented under the class
docstring's `Args:`, never in the `__init__` docstring.

```python
class Environment(RSC_SimulationEnvironment):
    """World environment.

    Args:
        gravity_acceleration: Gravitational acceleration along -Z, in m/s^2.
    """
```

## A value type is a frozen dataclass

```python
@dataclass(frozen=True)
class Pose:
    """A position and orientation in the frame of the draft whose method
    takes or returns it.

    Attributes:
        relative_position: Position ``(x, y, z)`` in meters.
        orientation: Unit quaternion ``(x, y, z, w)``.
    """

    relative_position: RVec3rf = field(default_factory=RVec3rf.zero)
    orientation: RQuat3rf = field(default_factory=RQuat3rf.unit)

    def __post_init__(self) -> None:
        if not isinstance(self.relative_position, RVec3rf):
            object.__setattr__(
                self, "relative_position", RVec3rf(self.relative_position)
            )
```

A mutable default is a `field(default_factory=...)`, never a shared instance. Coercion of a
tuple into a bound vector type happens in `__post_init__`, so a caller may pass either.

## One error class per module

A module that can fail declares its error class at the top, right after `__all__`, named
after the thing that owns it and deriving from `RuntimeError`. A narrower case becomes a
subclass of that one.

```python
# BAD, a bare builtin raised from deep inside the module
raise ValueError("no node named x")

# GOOD
class DraftError(RuntimeError):
    """A Draft operation that cannot be applied."""


class DraftScopeError(DraftError):
    """A node argument that lies outside this draft's subtree."""
```

Real ones in this tree: `EditorError`, `EditorJournalError`, `EditorMaterialError`,
`RealizationCacheError`, `FolderManagerError`, `SceneIndexError`, `ModuleError`,
`SettingsError`.

## Type annotations

Annotate every public parameter and return type, including `-> None`. A forward reference to
the class being defined is written as a string: `def compose(self, child: "Pose") -> "Pose":`.
