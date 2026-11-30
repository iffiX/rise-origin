# Kill on sight

The self-check to run before you say a change is done. Every item here is
something to remove the moment you see it, in your own new code and in code you
touched for another reason. Each line names the document that explains it.

## Comments and docstrings

- **A comment that explains, qualifies, or justifies.** A comment names the
  thing and stops. Also: a parenthetical aside, an `e.g.` list, a `so that ...`
  tail on a sentence that already said the thing.
  ([coding_style/comment.md](coding_style/comment.md))
- **A comment with no subject.** A brief that names what a class contains and never says what
  the class is, or a member comment with no noun for the member. Cover the code: if the comment
  alone does not say what kind of thing is declared, rewrite it.
  ([coding_style/comment.md](coding_style/comment.md))
- **A vague noun standing in for the real one.** `what the world was
  characterized from` where `RSC objects` was meant. Short by hiding is worse
  than long. ([coding_style/comment.md](coding_style/comment.md))
- **A comment that makes code act like a person, or hangs a tail on a fact.** `the verdict
  answers`, `the user knows`, a `, which ...` tail, more than one `, so`, or more than three
  comma pieces in a sentence. ([coding_style/comment.md](coding_style/comment.md))
- **A comment about the change process.** No "formerly", no "replaced the old",
  no commented-out code kept for reference, no note that something was renamed.
  ([coding_style/comment.md](coding_style/comment.md))
- **A temporal progress comment.** "Local now, remote later", "for now this only
  handles one session". Write a greppable `# TODO` or nothing.
  ([coding_style/comment.md](coding_style/comment.md))
- **The `--` construct.** In any comment or docstring. Use a comma or a second
  sentence. ([coding_style/comment.md](coding_style/comment.md))
- **All-caps emphasis.** In a comment or a docstring. Identifiers and real
  acronyms are the only exception.
  ([coding_style/cxx/docstring.md](coding_style/cxx/docstring.md) and
  [coding_style/python/docstring.md](coding_style/python/docstring.md))
- **A non-English comment.** Translate it as you go, including ones you only
  read past. ([coding_style/comment.md](coding_style/comment.md))
- **Parameter semantics in a prose paragraph.** They belong in Google `Args`
  entries. ([coding_style/python/docstring.md](coding_style/python/docstring.md))
- **A class or module brief past 5 prose lines.** Move the rest into `Args` or
  into the method docstrings.
  ([coding_style/cxx/docstring.md](coding_style/cxx/docstring.md) and
  [coding_style/python/docstring.md](coding_style/python/docstring.md))
- **The word "ours" tagging a docstring.** Say "not from a paper" or drop it.
  ([coding_style/cxx/docstring.md](coding_style/cxx/docstring.md) and
  [coding_style/python/docstring.md](coding_style/python/docstring.md))
- **A new C++ member with no Doxygen `@brief`.**
  ([coding_style/cxx/docstring.md](coding_style/cxx/docstring.md))

## Names

- **A bool without `is` or `has`.** Variable, member, or method.
  ([coding_style/cxx/naming.md](coding_style/cxx/naming.md) and
  [coding_style/python/naming.md](coding_style/python/naming.md))
- **A working method with no verb prefix.** Only a direct return of a stored
  property may omit it.
  ([coding_style/cxx/naming.md](coding_style/cxx/naming.md) and
  [coding_style/python/naming.md](coding_style/python/naming.md))
- **`num_voxels`.** The noun comes last: `voxel_num`.
  ([coding_style/cxx/naming.md](coding_style/cxx/naming.md) and
  [coding_style/python/naming.md](coding_style/python/naming.md))
- **A singular container**, or `rgbs` where `rgb_frames` was meant, or three
  containers indexed in lockstep instead of one container of one struct.
  ([coding_style/cxx/naming.md](coding_style/cxx/naming.md) and
  [coding_style/python/naming.md](coding_style/python/naming.md))
- **A member whose name disagrees with its type.** `frame: Pose`.
  ([coding_style/cxx/naming.md](coding_style/cxx/naming.md) and
  [coding_style/python/naming.md](coding_style/python/naming.md),
  [design/class_design.md](design/class_design.md))
- **A fancy word or an over-plain dodge.** Ordinary engineering vocabulary only.
  When the user gave you the verb, use that verb.
  ([coding_style/cxx/naming.md](coding_style/cxx/naming.md) and
  [coding_style/python/naming.md](coding_style/python/naming.md))
- **One of the seven reserved rsc nouns** naming a new create-layer concept.
  ([coding_style/python/naming.md](coding_style/python/naming.md))
- **"Simulator" or "simulation"** for the engine. This is a world engine, and
  `RSC_Simulation` is the only thing that word names.
  ([coding_style/cxx/naming.md](coding_style/cxx/naming.md) and
  [coding_style/python/naming.md](coding_style/python/naming.md))

## Structure

- **A disorganized file.** Reorganize it before doing anything else in it. A
  file that does not read as a coherent thesis does not count as done.
  ([coding_style/cxx/layout.md](coding_style/cxx/layout.md) and
  [coding_style/python/layout.md](coding_style/python/layout.md),
  [design/class_design.md](design/class_design.md))
- **A method declared above a member variable.**
  ([coding_style/cxx/layout.md](coding_style/cxx/layout.md) and
  [coding_style/python/layout.md](coding_style/python/layout.md))
- **A tiny lookalike helper.** A 3 to 5 line extraction that resembles an
  existing function and cannot be explained cold. Inline it at each use.
  ([coding_style/cxx/layout.md](coding_style/cxx/layout.md) and
  [coding_style/python/layout.md](coding_style/python/layout.md))
- **A `Callable` or lambda parameter** that is not a genuine callback. An object
  dependency smuggled in as a function.
  ([coding_style/cxx/layout.md](coding_style/cxx/layout.md) and
  [coding_style/python/layout.md](coding_style/python/layout.md))
- **A module-level Python helper for one class.** Fold it in as a private
  `@staticmethod` at the end of that class.
  ([coding_style/python/layout.md](coding_style/python/layout.md))
- **A helper given its own module.**
  ([coding_style/python/layout.md](coding_style/python/layout.md))
- **`@classmethod` on a stateless helper.**
  ([coding_style/python/class.md](coding_style/python/class.md))
- **A definition order in a `.cu` or `.cpp` that does not follow its header.**
  ([coding_style/cxx/layout.md](coding_style/cxx/layout.md))
- **A banner comment nobody asked for.**
  ([coding_style/cxx/layout.md](coding_style/cxx/layout.md))
- **A file overwritten wholesale from its `.bak`.** Edits are surgical and in
  place. ([coding_style/cxx/layout.md](coding_style/cxx/layout.md))

## Types and exceptions

- **A byte count, offset, or allocation size that is not `RBigSize`.** Not
  `RSize`, not `RIndex`, not `size_t`. The bug is truncation on store.
  ([coding_style/cxx/type_and_exception.md](coding_style/cxx/type_and_exception.md))
- **An exception kind declared anywhere but `rs_exception.h`**, a bare `throw`
  instead of `RS_THROW`, or a group base thrown directly.
  ([coding_style/cxx/type_and_exception.md](coding_style/cxx/type_and_exception.md))
- **A create module version bumped.** Everything stays at 1.0.0 and is edited in
  place while pre-release.
  ([coding_style/python/module_version.md](coding_style/python/module_version.md))

## Design

- **A layer, base class, plugin point, or hardening check added for a case
  nobody has today.** Name the concrete need in the distributed world or the
  agent research, or cut it. A number is fine, a shape is not.
- **A stateless one-method class.** That is not a concept. Fold it into the
  owner that runs it. ([design/class_design.md](design/class_design.md))
- **A class that both holds a table and runs the verb over it.** Data management
  lives in the table class, execution lives in the owner.
  ([design/architecture.md](design/architecture.md))
- **A flat noun list, or a flat pile of files.** Everything nests inside one of
  the few root concepts. ([design/architecture.md](design/architecture.md))
- **A dependency pointing the wrong way.** Check the direction before you add an
  include. ([design/architecture.md](design/architecture.md))
- **A configuration bag passed where explicit constructor arguments belong.**
  ([design/class_design.md](design/class_design.md))

## Work

- **Implementation that started before the design was approved.** Present the
  shape and the behavior walkthrough first.
  ([agent_work_rule/report.md](agent_work_rule/report.md))
- **A check you relaxed on your own judgment.** Pause and ask instead.
- **A decision you made yourself at a point the user may dislike.** Leave the hole
  marked and ask.
- **A commit nobody asked for.**
- **A test that sleeps, blocks on a callback, or floods to win a race.** If a
  normal operation fails, keep the test and surface the bug.
  ([design/test.md](design/test.md))
- **A build chained onto another command**, or started while the machine is
  above 90 percent CPU. ([agent_work_rule/build.md](agent_work_rule/build.md))
- **An em dash in a report or a chat message.**
  ([agent_work_rule/report.md](agent_work_rule/report.md))
