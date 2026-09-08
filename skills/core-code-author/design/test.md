# Test design

How a test is shaped. What the tree holds and which part to run for which change is in
[../agent_work_rule/test.md](../agent_work_rule/test.md).

A test is the plain call sequence a user would write, run against the real thing. It is not
scaffolding built to make a green mark appear.

## What a test may never do

- No blocking step callback to freeze the engine.
- No `sleep`, no timing window, no waiting a fixed number of milliseconds and hoping.
- No betting on a flood rate or a race to reach a state.
- No contrived ordering trick to get past a step that will not cooperate.

Write the test as the plain happy path a user would call: `hello`, `wait_for_running`, call the
method, `terminate`, `wait_for_end`.

If the obvious call sequence cannot be tested reliably, the problem is in the code, not in the test.
When a normal operation such as `terminate()` does not work, that is **a bug**. Keep the
straightforward test, let it surface the bug, and report it. Do not work around it. A test that
depends on a race or on a freeze-the-world hack is neither a real test nor a reliable one; it hides
bugs and breaks at random.

Relaxing an engine check to make a test pass is the same mistake seen from the other side. Stop and
ask instead, per [../agent_work_rule/report.md](../agent_work_rule/report.md).

## A test file reads as a thesis

The organization rule applies to tests before it applies to anything else, because a pile of cases
with no narrative is exactly what a test suite tends to become.

- The top-of-file docstring lays out the flow as a numbered list, and the tests follow that order.
  `test/python/core/test_world_session.py` is the model: attach a component, read under the owned
  scope, write under the owned scope, write under the full scope, the three name views, then holding
  a name. `test/python/integration/test_rise_origin_local.py` does the same for the engine
  lifecycle: construct, validate, run, drive, guard after the end, one world per process.
- The natural progression for a lifecycle suite is construct, validate, run, control, guard after
  the end. Use it unless the subject asks for another one.
- Each test has a name and a docstring saying what it covers.
- The existing suites build their world inline in each test and share no fixtures by design. Follow
  that. The one exception is `conftest.py`, which synthesizes on-disk assets.
- Do not add banner or heading comments unless the user asked for them.
- If a test file is already disorganized, reorganize it before adding to it.

## What a change owes

- A new public class, handle call, session component, RSC type or create verb lands with its
  mirrored test file.
- A bug that reached the tree gets the smallest script that shows it under `bugs/`, and the fix
  lands with a test that would have caught it.
- A test that surfaces a real bug stays in the tree. It is not deleted or weakened to get a green
  run.
