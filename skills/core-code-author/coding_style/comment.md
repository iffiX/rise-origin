# Comment style

A comment names the thing and stops. It does not explain, qualify, or justify it.

This file covers comments in C++, CUDA and Python alike. Docstrings are a separate thing
with their own file on each side, cxx/docstring.md and python/docstring.md.

## Example: the shortest sentence that names the mechanism

Both comments sit above `_rise_origin.stop()` in `~RSPY_RiseOrigin`, where the engine's
free thread destroys RSC objects that need the GIL.

```cpp
// BAD, narrates the code's shape and never names what is held
// The engine is stopped here rather than left to the member, which is freed after this
// body with the gil taken again. Its free thread destroys what the world was characterized
// from, and that needs the gil, so joining it while holding one deadlocks.

// GOOD, names the data, how it is held, which part comes from Python, and the ordering
// Stop the engine explicitly to make sure held data being completely cleaned, such as RSC
// objects which are stored by reference, and some RSC objects are inherited from python
// side, cleaning up requires GIL access, so we must make sure they are completely cleaned
// up before GIL is destroyed.
```

Short does not mean vague. A comment that is short by hiding what it is about is worse than
a long one. `what the world was characterized from` is a riddle for `RSC objects`.

Second pair, above the `BufferOperation` a control task holds in
`RS_WorldRemoteServerSession::sendControl`:

```cpp
// BAD
// The task is what runs on the buffers, so it holds the operation and a task that never
// runs gives it up on its own.

// GOOD
// The task needs the buffers, so it holds an operation to prevent a free.
```

Two rules come out of that pair. `X is what does Y, so ...` is always `X does Y, so ...`.
And say what a thing is for (`to prevent a free`), not how it plays out (`gives it up on
its own`).

## Rules

- Write the sentence, then cut every word that does not change the meaning, and replace
  every vague noun with the thing itself.
- One simple straight sentence. No parenthetical asides, no `e.g.` lists, no `()`
  explanatory parentheses, no `so that ...` tail on a comment that already says the thing.
- Never complexify a comment you touch. Keep it minimal or make it simpler, never longer.
  If the existing comment still suffices, keep it. If it needs a tweak, make the minimal
  edit rather than patching extra clauses on.
- Match the comment style of the surrounding code, or of the reference file being ported
  from. Look at the adjacent comments and mirror their length, tone and density.
- In headers especially, prefer the shortest phrase naming what the member or type is. No
  rationale, no caveats, no trailing clauses, no `@details` when one line suffices.
- No all-caps emphasis words. Plain sentence case. Identifiers and real acronyms keep their
  own casing.
- Comments are English only, always, with no second version. When you edit code carrying a
  non-English comment, translate it to English as you go.
- No commented-out code kept for reference, and no tombstone saying what used to be there.
  Git holds every previous version.
- Error messages say what failed and the next step. No apology, no essay.
- The test to apply: if a high school English reader cannot follow it, it is badly written.

## Plain members shrink to a noun phrase

```cpp
/// Codec settings this run was characterized with.        // BAD
/// Codec settings.                                        // GOOD

/// Threads the packer and the unpacker compress fields on.  // BAD
/// Compression threads.                                     // GOOD
```

## Containers are the exception and must say how they are organized

A container comment states the key, the value, and what the index means.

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

Write them like a robot. Fluency and variety are noise, not style.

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

## No figurative or spoken-English phrasing

If the code already has a word for the thing, the comment uses that word.

```cpp
/// One stamp waiting for the command that earns it.           // BAD
/// One ownership change waiting for its task.                 // GOOD

/// Wakes the monitor when a stamp arrives or the handle ends. // BAD
/// Notified when a change is queued or the monitor stops.     // GOOD
```

Banned: `put X in Y's hands`, `earns it`, `stamp` for a record, `hands over`, `gives it up`,
`says`, `sees`, `is told`. When the domain word is `own`, `ownership`, `task`, `queue`,
write that word. A picture is harder to decode than the plain noun, always.

## Never use the `--` construct

Never join clauses with `--` in a comment, for example `pan/zoom camera -- while leaving`.
Use a period, a colon, or a comma.

## No all-caps emphasis

```python
# BAD
# Voxelize into BOXES. ORDER IS CONTRACT, THICK LIMBS first.

# GOOD
# Voxelize into boxes. The order is a contract, thick limbs first.
```

## No comments about the change process

A comment is copied verbatim from the source being transplanted, or there is no comment at
all. Never synthesize a note about how the code got here.

```cpp
// BAD
// Backported from rise_zero, previously lived in RS_WorldSession, see plan.
// New, ported.
// Formerly a raw pointer, replaced the old accessor.

// GOOD
// (no comment, or the source file's own comment copied word for word)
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

Only a bare greppable `# TODO` or `// TODO` is allowed, and only when a future step
genuinely must be flagged. Anything unfinished or abandoned leaves nothing behind at all.
Delete it and stop.
