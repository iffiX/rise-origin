# Report shapes

Every report uses the plainest words, bullets over prose, and titled sections. Each claim follows
from the one before it. Pick the shape that fits before writing.

## Design report

Handed to the user before any file is edited, for anything that is not mechanical. Two parts.

1. **The shape.** For each file and class: one sentence saying what it manages, then a member list
   with one short line per member saying what that member does. Write it as the design will stand,
   not as a diff against what is there.
2. **The behavior walkthrough.** Walk that shape through these scenarios.

| Scenario | What to answer |
| --- | --- |
| Same process | The plain path, one caller, nothing else running. |
| Same node, several sessions | Two sessions on one machine hitting the same directory or the same world. A preview window spawning its own engine instance makes this the common case. |
| Several nodes | More than one machine sharing the directory or the world. |
| Failures and races | A step throws, two callers arrive at once, one side dies mid-operation. |

## System report

For design and code audits.

1. One line stating what was audited and the overall verdict.
2. Section "What is actually wrong": numbered issues, each with where (`file:line`) and what. Use a
   table when several issues share a shape.
3. Section "Minimal plan": numbered steps, the smallest set that fixes the issues. Everything else
   goes in a list after.
4. Section "Decisions for the user": a table of open choices, each with a recommendation.

## Experiment report

For numeric experiments, at most half a page.

1. Section "Setup": one line, what world and what was measured.
2. Section "Result": bullets, one measurement per bullet, with its number and pass or fail.
3. Section "Cause", only when a failure was traced: the mechanism in two or three sentences.
4. Section "Next": one line.
