# Python types and exceptions

Which type carries a count or a byte size, which exception kind to raise, and where a kind
may be declared.

## Example: counts and byte sizes

```python
# BAD, a row count stored in a 32-bit array, wraps past 4 G rows
voxel_num = np.zeros(frame_num, dtype=np.uint32)

# GOOD, a Python int in code, a 64-bit dtype in an array
voxel_num = np.zeros(frame_num, dtype=np.uint64)
```

## Example: exceptions

```python
# BAD, a builtin raised from inside the package
raise KeyError(f"no entity named {name}")

# BAD, a kind invented for one module
class HDF5ReaderError(RuntimeError):
    """A reader operation that cannot be applied."""

# GOOD, the kind from the core's table
from rise_origin import RS_NotFoundException

raise RS_NotFoundException(f"File {file_path!r} holds no entity named {name!r}")
```

## Rules

- A count, an index or a byte size in Python code is a plain `int`. It never wraps.
- The same value inside a numpy array, an HDF5 dataset or a buffer handed to the core is a
  64-bit dtype, `np.int64` or `np.uint64`, never a 32-bit one.
- Every raise in the package uses a kind from the core's exception table, imported from
  `rise_origin`. Never a builtin, never a kind declared in a Python module.
- Never raise a group base such as `RS_LogicException` or `RS_RuntimeException`.
- A module adds a narrower kind only when a caller acts differently on it. That kind is a
  subclass of a table kind, declared at the top of the module right after `__all__`, and
  there is never more than one such subclass step.
- Never name a kind after a subsystem.

## One exception table, the core's

The C++ core already declares the whole table in `include/rise_origin/utils/rs_exception.h`
and binds every kind into Python through `rspy_init_exception.cpp`, so the Python side does
not declare its own. The system stays consistent because a failure in the core and a failure
in the wrapper raise the same tree, and a user catches the whole package with one
`except RS_BaseException`. (In a pure Python project, with no C++ table to share, set up one
exceptions table first, in one module, before writing any code that can fail, so the whole
project stays uniform.)

The package cannot be imported without the core, `rise_origin/__init__.py` refuses to load
otherwise, so every Python module in the package can import the table.

```python
from rise_origin import RS_InvalidArgumentException, RS_NotFoundException, RS_OutOfBoundsException
```

The bound kinds carry only `RS_BaseException` above them, never a builtin, so a user's
`except KeyError` does not catch `RS_NotFoundException`. That is by design: the caller of
this package catches this package's kinds.

Before adding a kind, check whether an existing one fits and put the detail in the message
instead. A kind that is truly new goes into the C++ table and its binding, never into a
Python module, so the two sides never drift.

## Choosing the kind: inside the code or outside it

`RS_LogicException` means the error lives inside the code. Every fact needed to avoid it was
already in the caller's hands, a retry gives the same answer, and the code has to change.

`RS_RuntimeException` means the error lives outside the code. The call was written correctly
and a system resource could not be taken or kept, another process or the hardware decided
it, and a retry or fallback is a real answer.

The test at a raise site: could the caller have avoided this using information it already
had.

Tie-breaks:

| Situation | Kind |
| --- | --- |
| A name, a key or a path the caller asked for that is not there | `RS_NotFoundException` |
| An index past the end | `RS_OutOfBoundsException` |
| An argument of the wrong value or shape | `RS_InvalidArgumentException` |
| A value of the wrong type | `RS_InvalidCastException` |
| A call in the wrong state, such as after `close()` | `RS_InvalidOperationException` |
| A name that already exists | `RS_DuplicateException` |
| A case the code does not handle yet | `RS_NotImplementedException` |
| A local file or device | `RS_IOException` |
| Anything across a network | `RS_CommunicationException` |
| Bytes not decoding once you have them | `RS_SerializationException` |

At a raise site, run the inside-or-outside test first, then pick the narrowest leaf that
fits. If no leaf fits, the message needs to be better, not a new kind.
