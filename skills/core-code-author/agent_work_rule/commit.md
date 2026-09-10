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

## What an agent may do

Stage the files, write the message to a scratch file, run the checks below, and report the
`git commit` line the user can run. Nothing past that.

## Before you ask, run the checks

Everything the commit will contain must pass:

- `black --check` on every Python file touched.
- The test suites for whatever was touched, chosen by `test.md`, and the python core build when
  C++ or CUDA changed.
- No `__pycache__` or `.pyc` file staged, and no untracked example output.
