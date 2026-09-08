# Running an experiment

An experiment is work whose result is a measurement, not a feature. Use this workflow when
implementing a new feature that has to be tried before it is kept, or when optimizing an existing
one in a way that touches a lot of code.

Do not run one in the main repository. It stays buildable, and another agent may be compiling in it.

## 1. Make an isolated copy

Copy the whole repository, build directory and venv included, into the folder that holds the
repository, so the copy sits beside the original. Name it after what is being investigated.

Then repoint the copy at itself. A fresh copy still loads the original's binaries, silently, and
every measurement is then taken against the wrong code.

- The installed module symlink in `site-packages` points at the copy's build directory.
- The `.pth` file and the editable-install finder paths point at the copy.
- The `RUNPATH` of the copy's `.so` files is rewritten to the copy's paths. `$ORIGIN` resolves
  through the symlink directory rather than the real file directory, so without this the loader
  falls back to the original.
- Verify before trusting anything: check a running process's loaded library paths while the
  original is mid-rebuild.

Two traps in a copied venv:

- Its `bin` scripts keep shebangs pointing at the original interpreter. Always call
  `venv/bin/python` and `venv/bin/python -m pip` explicitly.
- A script reached through a symlink resolves its own path to the original tree, so its sibling
  imports come from there.

Symlink back only what you want edited in the original tree, usually the example directory the
experiment drives. Edits then land in the main repository while runs use the copy's frozen core.

## 2. The commit tree

### Two kinds of arrow

| Arrow | Meaning | Who records it |
| --- | --- | --- |
| Parent | Which code this code continues | git, automatically |
| Compared against | Which code the number was measured against | only the log |

They are often different edges, which is why an entry carries two hashes.

### One commit is one measured state

Not one variable, not one file. Several build steps go in one commit when the measurement was taken
after all of them.

- A commit no entry names is a working commit. Squash or rewrite it freely.
- A commit an entry names is permanent. Never rebase it, a number hangs off it.

### One branch per arm

An arm is one line of investigation. It branches from the commit it actually continues, so the
parent edge is true without anyone writing it down.

Two shapes come up.

**Fan**, when several ways of doing one thing are being compared. Finish the shared groundwork on
one base branch first, so the arms differ only in the thing under test.

```
baseline            untouched snapshot
    |
  base              shared groundwork every arm needs
    |
    +-------+-------+
    |               |
  arm-a           arm-b        compared against arm-a
```

**Chain**, when the direction is settled and each step continues the last.

```
arm-v0  ->  arm-v1  ->  arm-v2
```

In a chain, say which comparison a number is: against the previous step (what this step bought) or
against the original baseline (how far the whole line has come).

### Never edit a past entry

A finding that overturns an earlier one is a new commit and a new entry, named on the same arm.
Every entry carries its hash, so the later hash is the current answer. Do not go back and amend,
annotate or delete what was written before.

## 3. The two artifacts

```
result.md              the index, kept short
results/
  <arm>/               one directory per arm, named after the branch
    <NN>-<slug>/       one directory per entry
      entry.md
      videos, logs, plots, scripts
```

`result.md` holds three things and nothing else.

1. A header: what is being investigated, the machine, the scenes, the benchmark harness.
2. The arm table.
3. The entry list, one row each, append only.

The arm table stays in step with git. A new branch adds a row the same day it is created.

| Arm | Branch | From | Status | Holds |
| --- | --- | --- | --- | --- |
| base | `base` | `<hash>` | open | shared groundwork |
| a | `arm-a` | `<hash>` | won | the analytic method |
| b | `arm-b` | `<hash>` | closed | the mesh method, slower on every scene |

`open` is still being pushed. `closed` was tried and is not the way, and the entry says why, so
nobody tries it again. `won` is being ported back. Keep every branch, including closed ones.

Entry numbers run globally, not per arm, so a cross-arm reference cannot collide.

Each `entry.md` opens with four facts, then the report body.

```
## 08. Per-frame mesh volume
arm: arm-b
commit: <hash>
compared against: <hash>   (entry 07, the analytic method)
evidence: results/arm-b/08-mesh-perf/

### Setup
### Result
### Cause          only when a failure was traced
### Decisions      a table of open choices, each with a recommendation
### Next
```

If the tree was dirty when the run happened, say so under Setup and list the changed files.

## 4. Measuring

- **Measure the baseline back to back with the change.** Never judge against a number from earlier
  in the session. Stash, rebuild, measure the baseline, restore, rebuild, measure again, all in one
  window. GPU clocks and other agents' builds move a benchmark by several percent across a session.
- **Bracket anything under about five percent.** Measure baseline, change, then baseline again, and
  void the comparison unless the two baseline blocks agree.
- **Discard the first run of every block.** An opening run is warm-up and inflates the mean.
- **Run each configuration at least twice and report the spread**, not a single number.
- **Report the absolute saving next to the percentage.** The same removed work reads as very
  different percentages depending on what else the frame is doing.
- **Prefer a long kernel as the metric.** Short ones are far more sensitive to clock state.
- If something outside the change's blast radius moves, the baseline drifted. Check that before
  theorizing.

## 5. Running

- Start a long run so its completion notifies you. Never detach it and end the turn, and never make
  the user be the one who asks whether it finished.
- One heavy job per command. Building rules are in [build.md](build.md).
- When debugging anything per-pixel, print every pixel unconditionally. No stride, no value
  threshold, no frame gate. Dump the whole frame to a file and filter it offline. Raise the device
  printf buffer first so a full frame is not dropped.
- After a header-only edit, confirm the `.so` timestamp actually advanced before trusting a run.
  Touch the translation unit that instantiates the templates if it did not.

## 6. Closing it out

The copy holds the answer, the main repository holds the change worth keeping. Port the winning arm
back as one ordinary change, with its own design and review, not as the arm's commit history. Mark
the arm `won` and every other arm `closed` in the table, so the closed ones are not tried again.
