# C++ types and exceptions

Which integer type carries a byte count, which exception kind to throw, and where a kind may
be declared.

## Example: byte sizes

```cpp
// BAD, a 64-bit byte size truncated on store into a 32-bit RSize
RSize _buffer_bytes = 0;
RSize getBufferBytes() const { return sizeof(RS_Voxel) * _voxel_num; }

// GOOD, every byte-holding member, return and parameter is RBigSize
RBigSize _buffer_bytes = 0;
RBigSize getBufferBytes() const { return sizeof(RS_Voxel) * _voxel_num; }
```

```cpp
// BAD, both operands 32-bit, the product wraps before it is stored
RBigSize total_bytes = chunk_num * ChunkBytes;

// GOOD, one explicit cast because there is no sizeof operand
RBigSize total_bytes = RBIG_SIZE(chunk_num) * ChunkBytes;
```

## Rules

- Any value representing memory bytes is `RBigSize`. Never `RSize`, never `RIndex`, never
  `size_t` in our own declarations.
- Element counts and element indices that never become a byte address stay `RSize` and
  `RIndex` by design.
- A position in an array, a table or a list is `RIndex`, and none is `RS_NULL_INDEX`. A
  position that may be negative, or a difference of two positions, is `RSignedIndex`. `RSize`
  is a count or a length and never a position. The 64-bit forms `RBigIndex`, `RBigSignedIndex`
  and `RBigSize` follow the same split, with `RS_NULL_BIG_INDEX` for none.
- `rs_exception.h` is the only place an exception kind may be declared.
- Always `RS_THROW(X(...))`, never a bare `throw X(...)`.
- Never throw a group base.
- Every kind is bound in `rspy_init_exception.cpp`, parent before child.
- A new kind is a child of an existing group, never a new tier, and never more than three
  steps deep counting `RS_BaseException`.
- Never name a kind after a subsystem.

## `RBigSize` for every byte value

Allocation size, byte size, byte offset, byte capacity, a `count * sizeof(T)` product, a
pointer-arithmetic offset: all `RBigSize`, the 64-bit `unsigned long long`. `RSize` and
`RIndex` are 32-bit and cap at about 4 GB.

A real crash came from this: `Copy size is greater than destination size`, source
`size=4294697664`, just under `UINT32_MAX`, from a 64-bit byte size truncated into a 32-bit
`RSize` when a structure buffer crossed 4 GB.

The key point: `sizeof(T)` is `size_t`, so `sizeof(T) * count` is already computed in
64-bit. The bug is almost always truncation on store or return into a 32-bit destination,
not the multiply. So the fix is mostly retyping byte-holding members, returns, parameters
and locals to `RBigSize`. Add an explicit `RBIG_SIZE(x)` cast only when a byte product has
no `sizeof` operand and both operands are 32-bit.

`RS_MemoryPtr` and `RS_MemoryProvider` use `RBigSize` for `bytes` and `offset_bytes`, for
`size()` and `offset()`, and for `allocate`, `allocateHost`, `set` and `copy`. Container
`extraBytes()` and `baseBytes()` return `RBigSize`.

Residual `size_t` that is unavoidable, do not flag it as missed: std and CUDA function
parameters (`std::malloc`, `memcpy`, `cudaMemcpy`), CUB temp-storage `size_t&` out
parameters that `RBigSize` cannot bind to, compile-time `constexpr` `offsetOf` and
`sharedMemLayoutSize`, template non-type parameters, `operator[]` indices, loop counters.

Element counts and element indices that never become a byte address stay `RSize` and
`RIndex`, kept 32-bit on purpose for the simulation memory units. A value stored into a
32-bit `RIndex` slot, such as the hashmap `value_index` in `bucket_values->values[]`, is a
32-bit element index by design. Keep it `RIndex`; the array's `get()` does the 64-bit byte
math. Widening it creates a narrowing inconsistency.

## One exception table

Never write `RS_MAKE_EXCEPTION` in any other header, in either project. rise-world's
`include/rise/utils/rs_exception.h` is the master and rise-origin's
`include/rise_origin/utils/rs_exception.h` holds the same 24-kind list word for word. The
two files differ only in the SPDX header and the macro body, since rise-origin has no
`enumToCString` and so no enum formatter. A kind added to one must be added to the other.

```cpp
// BAD
throw RS_NotFoundException("no such signal");
RS_THROW(RS_LogicException("something failed"));

// GOOD
RS_THROW(RS_NotFoundException("Signal {} is not registered", signal_name));
```

The binding layer's `nb::index_error`, `nb::value_error` and `nb::type_error` are the
exception to `RS_THROW`, since those are the intended Python errors. `rs_def.h` also keeps
`std::invalid_argument`, because including `rs_exception.h` there would make a cycle.

Never throw a group base such as `RS_LogicException` or `RS_RuntimeException`. They exist so
a caller can catch a family. Throwing one says "something failed and I will not say what".

Every kind is bound in `rspy_init_exception.cpp`, parent before child, generated from the
header so the order cannot drift. An unbound kind reaches Python as its nearest bound
parent, so the name is silently lost.

Before adding a kind, check whether an existing one fits and put the detail in the message
instead. If it truly needs a new name, add it to both headers and to the binding, then run
`diff` on the `RS_MAKE_EXCEPTION` lines of the two headers and expect no output.

## Choosing the kind: inside the code or outside it

`RS_LogicException` means the error lives inside the code. Every fact needed to avoid it was
already in the caller's hands, a retry gives the same answer, and the code has to change.

`RS_RuntimeException` means the error lives outside the code. The call was written correctly
and a system resource could not be taken or kept, another process or the hardware decided
it, and a retry or fallback is a real answer.

The test at a throw site: could the caller have avoided this using information it already
had.

Tie-breaks:

| Situation | Kind |
| --- | --- |
| Over a compile-time maximum | logic |
| Out of device memory | runtime |
| Text built in this process | logic |
| Bytes read from outside | runtime, which is why `RS_SerializationException` sits there |
| A local file or device | `RS_IOException` |
| Anything across a network | `RS_CommunicationException` |
| Getting a handle open | I/O |
| Bytes not decoding once you have them | `RS_SerializationException` |
| `RS_ConcurrencyException` | runtime, by where the catcher lives, not by fault |

Three steps deep at most, counting `RS_BaseException`. A new kind is a child of an existing
group, never a new tier. A kind exists only when a catcher acts differently on it, in C++ or
in Python.

Never name a kind after a subsystem. `RS_JSONSerializationException` and `RS_TimeException`
were deleted for exactly this: a subsystem name forces one kind to carry unrelated failures,
so `RS_TimeException` held both an integer overflow and a failed PTP device open, and nobody
ever caught either.

There is no simulation or physics exception. All 14 former `RS_SimulationException` sites
turned out to be preconditions or limits, none were physics divergence. Physics trouble is a
log plus self-recovery, not a throw. This is also why "simulation" is a reserved word here,
naming only the `RSC_Simulation` parameter block.

At a throw site, run the inside-or-outside test first, then pick the narrowest leaf that
fits. If no leaf fits, the message needs to be better, not a new kind.
