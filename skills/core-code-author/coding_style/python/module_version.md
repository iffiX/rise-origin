# Create module versions

Every create module stays at version `1.0.0` and is edited in place.

## Example: an output change

```python
# BAD, the output changed so the version was bumped
@cr.module(
    name=MODULE,
    version="1.1.0",
    is_deterministic=False,
    settings=cr.settings(...),
)

# GOOD, the body changed, the version did not
@cr.module(
    name=MODULE,
    version="1.0.0",
    is_deterministic=False,
    settings=cr.settings(...),
)
```

## Rules

- Never bump the `version=` of any create module, material package or generation module
  alike.
- Every module is pinned at `"1.0.0"`.
- When a module's output changes, edit the body and leave the version alone.
- Do not add a new version string.
- Do not add a deprecation.

## Why the version stays put

The whole catalog is still pre-release under active iteration, so the same-identity means
same-bytes contract is not being relied on by any saved world worth preserving. Version churn
just adds noise to the diff and to the module list.

This overrides the create-module-author skill's "any output change is a new version" rule
for now.

## What to do instead

- Change the body of the module and keep `version="1.0.0"`.
- If the change alters what a setting means, rewrite that setting's `doc=` text in the same
  edit so the module still describes itself correctly.
- If the old behavior still has to exist, it is a second module with its own name, not a
  second version of this one.

```python
# The settings doc moves with the behavior, in the same edit.
weathering=cr.Float(
    0.0,
    1.0,
    default=0.35,
    doc="Trades a fresh blocky fragment at 0 for a corestone-rounded shape at 1.",
),
```

Every module in `rise_origin/create/modules/` currently reads `version="1.0.0"`, from
`mineral.py` through `granite_boulder.py`, `basalt_columns.py`, `slate_block.py`,
`cumulonimbus.py` and `stratus.py`. A single module carrying anything else is the mistake.
