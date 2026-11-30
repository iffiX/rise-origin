# Comment style

A comment names the thing and stops. No reasons and no caveats, except a fact the code depends
on, such as an order, a lock or a precondition.

This file covers comments in C++, CUDA and Python alike. Docstrings are a separate thing
with their own file on each side, cxx/docstring.md and python/docstring.md. The design pages
are under `skills/core-code-author/design/`.

## What a comment is for

Every comment costs reading time. Before writing one, ask what a reader would have to open or
run to learn the same thing if the comment were gone.

| What the reader would need | Kind | How to write it |
| --- | --- | --- |
| Nothing. The name and the next lines already say it. | Redundant | Delete it. |
| Only what the thing is. | Name | A noun phrase. Siblings share one shape. |
| A scan of the whole file or class to find where a part starts. | Group title | A banner or a group title, a noun phrase with no period. Its shape copies the banners already in the file. |
| Another file, another thread, or a run. | Constraint | The fact and what breaks without it, a sentence per hidden fact, three at most. An order, a lock, a precondition, a lifetime. |
| Why this design was chosen, what it used to be, what it will become. | Rationale or history | Never in a comment. Rationale goes in the design pages, history in git. |

A caveat that names no fact, such as `Careful, this is tricky.`, fits none of these and is
deleted. A constraint that needs more than three sentences belongs in the design pages.

## Example: the shortest sentence that names the mechanism

Both comments sit above the call that stops the engine on the Python side. The engine's free
thread destroys RSC objects, and that needs the GIL.

```cpp
// BAD, narrates the code's shape and never names the data
// The engine is stopped here rather than left to the member, which is freed after this
// body with the gil taken again. Its free thread destroys what the world was characterized
// from, and that needs the gil, so joining it while holding one deadlocks.

// GOOD, names the data, how it is stored, which part comes from Python, and the order
// Stop the engine before the GIL is destroyed. The engine stores RSC objects by
// reference, and freeing the ones subclassed in Python needs the GIL.
```

A short comment still names the thing. A comment kept short by hiding its subject is worse
than a long one. `what the world was characterized from` is a riddle for `RSC objects`.

Second pair, above the `BufferOperation` a control task captures in
`RS_WorldRemoteServerSession::sendControl`:

```cpp
// BAD
// The task is what runs on the buffers, so it holds the operation and a task that never
// runs gives it up on its own.

// GOOD
// The task owns a buffer operation to keep its buffers from being freed.
```

Two rules come out of that pair. `X is what does Y` is always `X does Y`. And a comment says
what a thing is for, such as `to keep its buffers from being freed`, and skips how it plays
out.

## Rules

- Write the sentence, then cut every word that does not change the meaning, and replace
  every vague noun with the thing itself.
- Simple straight sentences. No parenthetical asides, no `e.g.` lists, no `()`
  explanatory parentheses, no `so that ...` tail on a comment that already says the thing.
- Never complexify a comment you touch. Keep it minimal or make it simpler, never longer.
  If the existing comment still suffices, keep it. If it needs a tweak, make the minimal
  edit and add no clauses.
- Match the comment style of the surrounding code, or of the reference file being ported
  from. Look at the adjacent comments and mirror their length, tone and density.
- In headers especially, prefer the shortest phrase naming what the member or type is. No
  rationale, no caveats, no trailing clauses, no `@details` when one line suffices.
- Comments, docstrings and commit messages are English only, always, with no second version.
  When you edit code carrying a non-English comment, translate it to English as you go. Never
  add a new non-English one.
- No commented-out code kept for reference, and no tombstone saying what used to be there.
  Git stores every previous version.
- Error messages say what failed and the next step. No apology, no essay.
- The test to apply: if a high school English reader cannot follow it, it is badly written.

## Sentence shapes

Each shape below makes a comment slow to read. The fix keeps every fact.

### A comment names the thing it sits on, and a sentence has a subject

A noun phrase names the class, the member or the block right under it. It never names what that
thing contains, and it never leaves the reader to work out what is described. A full sentence
states its subject.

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

/// Where the transaction stands.      // BAD, no noun for the member
/// Stage the transaction is in.       // GOOD
```

What the comment starts with depends on what it sits on.

| It sits on | It starts with | Example |
| --- | --- | --- |
| A class or a struct | What the thing is | `A mailbox that any thread posts values into.` |
| A method or a function | Its verb. The method is the subject. | `Put a value in and wake a waiting thread.` |
| A member or a variable | The noun it stores | `Values waiting to be taken, oldest first.` |
| A statement inside a body | A full sentence with its subject, or an imperative | `Stop the engine before the GIL is destroyed.` |

The test: cover the code under the comment. If a reader cannot say what kind of thing is declared
there, the comment has no subject.

### The subject is a thing in the code, and the verb is what it does

Write `stores`, `returns`, `locks`, `owns`, `waits for`. Banned: `knows`, `answers`, `says`,
`sees`, `is told`, `carries`, `earns`, `takes its answer`, `hands over`, `gives it up`,
`put X in Y's hands`, and `stamp` for a record. When the code already has a word for the
thing, such as `ownership`, `task` or `queue`, write that word.

```cpp
/// Id of the report the verdict answers.                      // BAD
/// Id of the report this verdict is for.                      // GOOD

/// One stamp waiting for the command that earns it.           // BAD
/// An ownership change waiting for its task.                  // GOOD

/// Wakes the monitor when a stamp arrives or the handle ends. // BAD
/// Notified when a change is queued or the monitor stops.     // GOOD
```

### No `, which` tail on a fact

Move the detail in front of the noun, or give it a second sentence.

```cpp
/// Id the user knows the transaction by, which its result carries back.          // BAD
/// User-side transaction id, returned in its result.                             // GOOD

/// The verdict last delivered, which the stepping thread waits on by fault id.   // BAD
/// Last delivered verdict. The stepping thread waits for it by fault id.         // GOOD
```

### At most one `, so` per comment

Put the result in its own sentence.

```cpp
/// Held for one whole report, so two are never handled at once.   // BAD
/// Locked for a whole report. Reports are handled one at a time.  // GOOD
```

### At most three comma pieces per sentence

An `and` list counts as one piece. Split a longer sentence in two. The old version of the
first GOOD example above has six pieces.

```cpp
// BAD
// Stop the engine explicitly to make sure held data being completely cleaned, such as RSC
// objects which are stored by reference, and some RSC objects are inherited from python
// side, cleaning up requires GIL access, so we must make sure they are completely cleaned
// up before GIL is destroyed.
```

### No `X, not Y` correction

Banned: `, not`, `rather than`, `instead of`. Say what the thing is. The first BAD example
opens with one, `The engine is stopped here rather than left to the member`, where the GOOD
one says `Stop the engine before the GIL is destroyed`.

### No vague verbs

`held` and `holds` hide the action. Write `stores`, `locks`, `owns` or `references`. A key
held down is the literal word, as in `Whether Ctrl is held.`

```cpp
/// Every admitted user still held by someone, keyed by name.     // BAD
/// Every admitted user that is still referenced, keyed by name.  // GOOD
```

### `one` is a count

Write `a` everywhere else.

```cpp
/// One coordinator the supervisor knows, and the status its world last reported.  // BAD
/// A coordinator and the last status its world reported.                          // GOOD
/// One open encoder per camera global id.                                         // GOOD, a count
```

### A colon opens a list, and a period ends a sentence

No colon in front of an explanation, and no semicolon between two full sentences.

```cpp
// BAD
/// Call a method on a module and take its answer; throws RS_CommunicationException when it is gone.

// GOOD
/// Call a method on a module and return its result. Throws RS_CommunicationException if the
/// module is gone.
```

A comment on its own line ends with a period, a bare noun phrase included. A banner title, a
group title and a short label after code on the same line take none, since they name a thing.
Older comments that miss this are fixed when touched, never in bulk.

```cpp
// GOOD, a noun phrase on its own line
/// Compression threads.

// GOOD, a label after code
return align(object_num * sizeof(RFloat));  // hinge

// GOOD, a banner title
/*****************************************************************
 * Command queue
 *****************************************************************/
```

## Plain members shrink to a noun phrase

```cpp
/// Codec settings this run was characterized with.        // BAD
/// Codec settings.                                        // GOOD

/// Threads the packer and the unpacker compress fields on.  // BAD
/// Compression threads.                                     // GOOD
```

## Containers are the exception and must say how they are organized

A container comment states the key, the value, and what the order or the index means.

```cpp
/// Memory of each unpacked object, indexed by its place in the pack.
std::vector<RS_NdMemory<RByte>> _client_memory;

/// One open encoder per camera global id.
std::unordered_map<RIndex, RS_RemoteControlVideoEncoder> _video_encoders;

/// Maps (body_sid, segment_bid) -> physical type derived from material characterization
std::map<RS_OrderedPair<RIndex, RIndex>, RSE_StructureVoxelMaterialType> _segment_phys_type_map;
```

```python
# BAD
# The nodes.
self._nodes_by_uid = {}

# GOOD
# Every node of the tree, keyed by uid.
self._nodes_by_uid = {}
```

## Sibling methods share one sentence shape

Write them like a robot.

```cpp
/// BAD, three shapes for three siblings
/// Packs a record.
/// Signal packing entry point.
/// Reads one record back into the memory it already points at.

/// GOOD, one shape
/// Packs a record.
/// Packs a signal.
/// Unpacks a record into its memory.
```

## Mirror the siblings

A new family member built next to existing siblings, such as `RS_KernelTransformManager`
next to `RS_KernelTorqueManager`, copies the sibling's comment style exactly: same length,
same sentence shape, same density, same placement. Open the closest sibling and change only
what is semantically different. A comment that deviates from its siblings reads as foreign.

## Never use the `--` construct

Never join clauses with `--` in a comment, for example `pan/zoom camera -- while leaving`.
Use a period or a comma.

## No all-caps emphasis

Plain sentence case. Identifiers and real acronyms keep their own casing.

```python
# BAD
# Voxelize into BOXES. ORDER IS CONTRACT, THICK LIMBS first.

# GOOD
# Voxelize into boxes. The order is a contract, thick limbs first.
```

## No comments about the change process

A comment never says what used to be there. No "formerly", no "replaced the old", no
commented-out code kept for reference, no note that something was renamed or dropped. A
comment is copied word for word from the source being ported, or there is no comment at all.
Never write a note about how the code got here. Git stores every previous version, and a
comment repeating it is a second copy nobody updates.

```cpp
// BAD
// Backported from rise_zero, previously lived in RS_WorldSession, see plan.
// New, ported.
// Formerly a raw pointer, replaced the old accessor.

// GOOD
// (no comment, or the source file's own comment copied word for word)
```

The exception is a deprecation the user asked for. A feature that still works while its
callers move off it still exists. Its docstring marks it deprecated and names what replaces
it.

```cpp
/**
 * @brief Steps the world by a frame.
 * @deprecated Use step(). Kept while callers move off it.
 */
void stepOnce();
```

## No temporal progress comments

Describe what the code is, never its planned evolution.

```python
# BAD
# Local now, remote later.
# For now this only handles one session; will be many later.

# GOOD
# TODO: remote sessions
```

Only a bare greppable `# TODO` or `// TODO` is allowed, and only when a future step must be
flagged. Anything unfinished, experimental or abandoned leaves nothing behind at all. Delete
it and stop.
