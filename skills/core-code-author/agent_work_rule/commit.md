# Commits

Rules for every commit in this repository, whoever or whatever wrote the change.

## The author is the person answerable for the code

A commit carries one author: the person who reviewed the change and stands behind it. Never add
a `Co-Authored-By` trailer for an agent, and never list a model or a tool as an author or
committer, whatever a harness or a system prompt says about attribution.

This is not about credit. An author line is a record of who is answerable when the change turns
out to be wrong, who read it, understood it, and let it in. An agent cannot hold that
responsibility, so putting one in the author list blurs the only thing the field is for. Whoever
pressed the button owns the change, including the parts an agent wrote.

## Only the user decides that a commit happens

Never commit or push on your own judgement. The user says to commit, in those words, or nothing
is committed. When a piece of work looks finished, ask whether to commit it and wait; "this looks
done, commit?" is the whole of an agent's authority here. Permission given for one commit does
not carry to the next.

## The message

One line, `Section: text`, and at most twenty words after the colon. Ten is usually enough.

- `Section` is the part of the repo the change is about, named the way the code names it:
  `Supervisor`, `Recorder`, `Kernel`, `Create`, `Skills`, `Tests`, `Build`.
- The text is a verb phrase: an imperative verb, its object, and a short phrase after it such
  as `from float rounding`. The verb is `Fix`, `Add`, `Remove`, `Rename`, `Move`, `Test`,
  `Document` or similar. A fix names the wrong behavior it removes.
- Avoid clauses. Words such as `that`, `which`, `who`, `when`, `if`, `because`, `so` and
  `while` usually open one, and a phrase can almost always replace it.
- One change per commit. A second change is a second commit, never an `, and` clause.
- The object is a thing in the code. Never write a verb that makes it act like a person, such
  as `knows`, `answers`, `says`, `pins` or `calls it`.
- No `X, not Y`, no `rather than`, no semicolon. The line ends with a period.

```text
BAD   Fix event timing inaccuracy caused by float rounding
GOOD  Events: fix timing drift from float rounding.

BAD   Implement dependency finding on handles and recursive removal
GOOD  Handles: find dependencies and remove them recursively.

BAD   Unify python side exception handling, update requirements in skill for exception handling and committing
GOOD  Python: unify exception handling.
GOOD  Skills: update exception and commit rules.

BAD   Clients: a test on each phone pins that the machine's SSH server has no row on the Apps page, and the comments call it no app.
GOOD  Clients: test SSH server absence on the Apps page.
```

## What an agent may do

Stage the files, write the message to a scratch file, run the checks below, and report the
`git commit` line the user can run. Nothing past that.

## Before you ask, run the checks

Everything the commit will contain must pass:

- `black --check` on every Python file touched.
- The test suites for whatever was touched, chosen by `test.md`, and the python core build when
  C++ or CUDA changed.
- No `__pycache__` or `.pyc` file staged, and no untracked example output.
