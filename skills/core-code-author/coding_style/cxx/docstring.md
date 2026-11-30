# C++ docstrings

Every class member you add carries a Doxygen `@brief` block that says what it is, in one
sentence. Plain comments inside a function body follow comment.md.

## Example: a member brief

```cpp
// BAD, a bare comment, and a brief that narrates instead of naming
// commit the signal
void commit() override;

/**
 * @brief Turns a step's controllers into bytes and back, for both ends of one
 *        connection.
 * @details A pack carries the controller names and counts as its own meta, then
 *          two fields per record and signal ... (ten more lines)
 */
class RS_ControllerPacker;

// GOOD
/**
 * @brief Commit the built signal to the kernel context.
 */
void commit() override;

/**
 * @brief Packs the records and signals of a step's controllers, and unpacks them back.
 */
class RS_ControllerPacker;
```

## Rules

- Every member you add, method or notable field, gets the three-line `@brief` block. Not a
  single-line `/** @brief ... */`, not a bare `//` comment.
- One plain sentence saying what it does. Cut every clause after the noun or the verb phrase.
- The brief names the thing it sits on. A class or struct brief starts with what the thing is, a
  method brief starts with its verb, a field brief is the noun the field stores.
- The prose brief stays within 5 lines. Structured lines such as `@details`, `@return`,
  `@throws` and `@tparam` are not counted.
- Add `@details`, `@return`, `@throws` or `@tparam` only when they carry something the brief
  cannot. When one line suffices, one line is the whole docstring.
- A plain public data field may take a `///` one-liner instead of a block.
- No all-caps emphasis words. Plain sentence case, identifiers and real acronyms excepted.
- Never write the standalone word "ours".
- Sibling members share one sentence shape.

## The block form on every member

```cpp
/**
 * @brief Bind the signal, reference its emitting structure, and build the host data.
 *        Torque applies to rigid bodies only.
 * @throws RS_InvalidCharacterizationException if the characterization does not hold up.
 */
RS_KernelTorqueManager(RS_KernelManager *kernel_manager, const SupportedRSC &torque_rsc);

/**
 * @brief Read the staged controller signal on the target device.
 */
RS_WorldTorqueSignal getControllerSignal(RS_DeviceLocation target);
```

Siblings read the same way word for word where they do the same kind of thing: "Commit the
built signal to the kernel context." next to "Decommit the signal from the kernel context."
next to "Retire the signal's name and structure reference."

## The brief names the thing it sits on

A reader who covers the declaration must still be able to say what kind of thing is declared.

```cpp
// BAD, the brief names what the class contains and never says what the class is
/**
 * @brief Values posted by any thread, kept in the order they arrive until a thread takes them.
 */
template <typename Value>
class RS_Mailbox;

// GOOD
/**
 * @brief A mailbox that any thread posts values into. A thread takes them out in the order they
 *        arrived.
 */
template <typename Value>
class RS_Mailbox;
```

| The brief sits on | It starts with | Example |
| --- | --- | --- |
| A class or a struct | What the thing is | `A task queue owning one thread.` |
| A method | Its verb. The method is the subject. | `Commit the built signal to the kernel context.` |
| A field | The noun it stores | `Stage the transaction is in.` |

## When `@details` earns its place

`@details` is for a mechanism the brief cannot carry, not for a second telling of the brief.

```cpp
// BAD, the details repeat the brief in longer words
/**
 * @brief Completion state of a world command task.
 * @details This enum says whether the task is done, which is what the completion state of a
 * task means, and it has three values for that purpose.
 */

// GOOD, the details add the state machine and the failure contract
/**
 * @brief Completion state of a world command task.
 * @details A task is PENDING until its command finishes, then terminal SUCCESS or FAIL. A
 * failure is carried as data on the task result, never thrown.
 */
```

A solver that needs a symbol table writes it in the class `@details` as a plain list of
symbol, meaning and unit, the way `RSCF_PGSUpdateJoint` does. Keep it a list, not prose.

## The `///` line on a public field

An `RSC_` characterization class and a `*_m.h` memory layout state each public field with a
single `///` line above it.

```cpp
/// Name of the structure to apply the torque signal to.
std::string structure_name;

/// Structure scope ID of the body to apply torque to (default RS_NULL_INDEX for all).
RIndex body_sid = RS_NULL_INDEX;

/// Plain vector for fields written by deviceAtomicAdd in the contact solver
using Vec3Atomic = RS_Vec3D<typename Vec3M::ElementType>;
```

A container field states the key, the value and what the index means, which is the one place
a longer line is required.

## The brief stays within 5 prose lines

State what the thing is and the one or two defining mechanisms, then stop. Long briefs bury
the point and nobody reads them. Anything past that belongs in `@details`, in the individual
member briefs, or nowhere.

## No all-caps emphasis

```cpp
// BAD
/// Voxelize the tree into BOXES. ORDER IS CONTRACT, THICK LIMBS come first.

// GOOD
/// Voxelize the tree into boxes. The order is a contract, thick limbs come first.
```

Identifiers and real acronyms keep their own casing, so `RSE_WORLD_TASK_PENDING`, `GIL`,
`PGS` and `RGB` are fine.

## Never write "ours"

The paper versus not-a-paper distinction is real in this codebase, but the standalone word
reads badly.

```cpp
// BAD
/// Small-scale carving of the bark surface; ours.
/// Named deviations, all ours.

// GOOD
/// Small-scale carving of the bark surface, not from a paper.
/// Our small-scale carving of the bark surface.
```

Plain "our small-scale carving" as an adjective is fine. Dropping the tag and letting the
description stand is also fine.
