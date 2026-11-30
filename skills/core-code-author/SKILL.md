---
name: core-code-author
description: The rise-origin engineering standard. Read before writing or
  changing any code in this repository, C++, CUDA or Python. Covers comment and
  docstring style, naming, file and class layout, C++ and CUDA conventions,
  types and exceptions, the layer architecture, class design, the create layer,
  how work enters the repo, building, and tests. Use when writing
  a new class, reviewing a diff, reorganizing a file, naming anything, choosing
  an exception kind, or planning a change before implementing it.
---

# The rise-origin engineering standard

This directory is the single source of truth for how code in rise-origin is
written. Read this file, then open the documents your change touches.

rise-origin is a world engine. A C++ and CUDA core under `src/` and `include/`,
a Python package under `rise_origin/`, and a create layer that builds worlds on
top. It exists to serve the distributed world and the agent research, and
nothing else goes in.

## Three reading paths

Pick the one your change is in. Each path is self-contained, so the files inside
`coding_style/` do not link to each other and a rule that applies to both
languages is written out in full on both sides.

| Writing | Read |
| --- | --- |
| Any code at all | [coding_style/comment.md](coding_style/comment.md) |
| C++ or CUDA | [coding_style/cxx/](coding_style/cxx/), all five files |
| Python | [coding_style/python/](coding_style/python/), all six files |

## Must read before writing any code

| Document | What it settles |
| --- | --- |
| [design/architecture.md](design/architecture.md) | The overview: the file structure, the C++ side, the Python side including the create layer, and the design rules and traps for both. |
| [coding_style/comment.md](coding_style/comment.md) | A comment names the thing and stops. The worked bad and good pairs to match, on both sides of the repo. |
| [agent_work_rule/report.md](agent_work_rule/report.md) | The three report shapes: a design before implementing, a code audit, an experiment. |
| [kill_on_sight.md](kill_on_sight.md) | The self-check to run before you say a change is done. |

## The C++ and CUDA side

| Document | What it holds |
| --- | --- |
| [coding_style/cxx/naming.md](coding_style/cxx/naming.md) | Verb prefixes, `is` and `has` bools, noun last, plural containers, the `RS_` `RSE_` `R` `RSC_` `RSCF_` `RSPY_` families, the house patterns already in core, file names. |
| [coding_style/cxx/layout.md](coding_style/cxx/layout.md) | Organization first. Where a file goes, the file top and include order, what `.clang-format` settles, members before methods, banner shapes, definition order, no `.bak` overwrite, no tiny helpers, no `std::function` parameters. |
| [coding_style/cxx/class.md](coding_style/cxx/class.md) | The `RSC_` member set, the getter shape, const references versus a stored back pointer, `RS_ENUM`, the CUDA qualifier macros, the `RSCF_` compute function, manager init and teardown, the five lifecycle verbs. |
| [coding_style/cxx/docstring.md](coding_style/cxx/docstring.md) | The Doxygen `@brief` block on every member, when `@details` earns its place, the 5-line brief limit, no all-caps, no "ours". |
| [coding_style/cxx/type_and_exception.md](coding_style/cxx/type_and_exception.md) | `RBigSize` for every byte value, the one exception table, and how to choose a kind. |

## The Python side

| Document | What it holds |
| --- | --- |
| [coding_style/python/naming.md](coding_style/python/naming.md) | Verb prefixes, `is` and `has` bools, noun last, plural containers, the seven reserved rsc nouns, a name must agree with its type, files and modules. |
| [coding_style/python/layout.md](coding_style/python/layout.md) | Organization first. The file top, class member order, static private helpers at the class end, black, no tiny helpers, no `Callable` parameters. |
| [coding_style/python/class.md](coding_style/python/class.md) | `@staticmethod` over `@classmethod`, `from_xxx` on a bound type, rsc wrappers, frozen dataclasses, exceptions from the core's table, type annotations. |
| [coding_style/python/type_and_exception.md](coding_style/python/type_and_exception.md) | Plain `int` in code and 64-bit dtypes in arrays, why the Python side shares the C++ exception table, and how to choose a kind. |
| [coding_style/python/docstring.md](coding_style/python/docstring.md) | Google `Args`, one line on a private helper, the 5-line brief limit, no all-caps, no "ours". |
| [coding_style/python/module_version.md](coding_style/python/module_version.md) | A create module never changes its version while pre-release. |

## Design and work

| Document | Open it when |
| --- | --- |
| [design/architecture.md](design/architecture.md) | Adding anything structural, or unsure which layer a thing belongs in. |
| [design/class_design.md](design/class_design.md) | Adding or reshaping a class, or answering a request for a redesign. |
| [design/communication.md](design/communication.md) | Touching a world module, supervisor, sentinel, worker, user or server: the three verbs, which way is call and which way is post, what a handler may never do, who registers with whom. |
| [design/misc.md](design/misc.md) | A flat pile of settled details: the scoped memory provider, the kernel data critical zone, why `rs_world_executor.cu` stays one file. |
| [design/rsc.md](design/rsc.md) | Changing an RSC type or its Python binding, or writing code that copies, shares or assigns RSC objects: what a copy shares, what a read returns, what a write reaches. |
| [agent_work_rule/build.md](agent_work_rule/build.md) | About to build: the target, the ninja rule, the CPU check, one heavy job per command. |
| [agent_work_rule/experiment.md](agent_work_rule/experiment.md) | Trying a feature or optimizing one heavily: the isolated repo copy, the two artifacts, how to measure. |
| [design/test.md](design/test.md) | Writing a test: what it may never do, how the file is ordered, what a change owes. |
| [agent_work_rule/test.md](agent_work_rule/test.md) | About to run tests: what the tree holds and which part to run. |
| [agent_work_rule/commit.md](agent_work_rule/commit.md) | A change looks done: only the user commits, no agent author line ever, one line `Section: text` of at most twenty words with no clause where a phrase will do, the checks to run first. |
| [../create-module-author/SKILL.md](../create-module-author/SKILL.md) | Authoring an actual create module. That skill holds the API tables and worked examples. |

## The rules that get broken most

Read down. Working with the user comes first, the code rules come after.

### Working with the user

- **Design before implementing.** Present the solution shape and a behavior walkthrough of the
  scenarios that matter here, then wait for approval. Never start editing eagerly.
- **Stop at any call the user may dislike, and ask.** Leave the design broken with the hole marked,
  rather than closing it with your own judgment and presenting it as done.
- **A question mid-work is a full stop.** Answer it standalone, as the whole response. Do not keep
  editing or testing in the same turn. Resume after the answer stands.
- **Never relax a check on your own judgment.** The moment a validator looks too strict, ask.
  Strictness here is usually intentional. A relaxation the user directed is a request, not an
  inference, and that one is fine.
- **Never commit unasked, never sign as an author.** Say "this looks done, commit?" and wait. A
  commit is one finished, tested change, and it carries no agent author line.
  ([agent_work_rule/commit.md](agent_work_rule/commit.md))
- **The machine is shared.** Another agent may be compiling. Check `top -bn1 | head -3` first, and
  run one build or one world per command, never chained.

### Shaping the code

- **Organize before anything.** A file must read as a coherent thesis. If it does not, reorganizing
  it is the work, and it comes first.
- **Do not over-design.** No layer, base class, plugin point or hardening check for a case nobody
  has today. A number is fine, a shape has to be maintained forever.
- **Data management and execution never mix.** The table class registers, looks up and answers. The
  owner runs the verb. ([design/class_design.md](design/class_design.md))
- **One class manages one plainly stateable thing.** If you cannot write that sentence, it is two
  classes or it is none. ([design/class_design.md](design/class_design.md))

### Writing the lines

- **A comment names the thing and stops.** No explaining, no qualifying, no justifying, no aside in
  parentheses, except a fact the code depends on, such as an order.
  ([coding_style/comment.md](coding_style/comment.md))
- **Bools start with `is` or `has`, working methods start with a verb, the noun goes last.**
  `voxel_num`, never `num_voxels`.
- **Every byte value is `RBigSize`.** The failure is a silent truncation on store, not a compile
  error. ([coding_style/cxx/type_and_exception.md](coding_style/cxx/type_and_exception.md))
- **Always `RS_THROW`, and every kind is declared in `rs_exception.h`.**
- **No em dash, in code or in a report.** A comma or a second sentence.

## Building

Build in `cmake-build-release`, target `rise_origin_python_core`. Use the same
ninja the IDE uses, check that CPU is under 90 percent first, and run one build
or one world per command, never chained. Details in
[agent_work_rule/build.md](agent_work_rule/build.md).
