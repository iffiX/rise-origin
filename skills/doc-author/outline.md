# The site's outline and the shape of each page

An outline is what a site or a page holds, in order, before any prose exists. This
file holds the docs site's outline, the shape of the overview pages, and the shape
of every kind of page written in this repository: who reads it, how it opens, what
it holds, what it refuses, and the checks a reviewer runs beyond `checklist.md`. How
a finished page looks on screen is in `layout.md` and `visual.md`.

## Outline and finished page

| Stage | Holds | Reason |
| --- | --- | --- |
| Outline of a page | At most 10 very short lines that say what the page does. | The user reads outlines fast, and a long outline tires the reader before any prose exists. |
| Finished manual page | As much as a reader who knows nothing needs to finish the job alone: what to install, what to run, what to change, what appears next, how success looks and what to do when it fails. Its first sentence starts with the thing the title names and says what it is, or speaks to the reader as `you`. It is never a slogan, a question or a list of topics. | The outline's brevity does not carry over, and a page's first sentence is the first thing a technical reader judges it by. |

A finished page is connected prose. A list holds real steps or truly parallel items,
and an item is a whole sentence. A step whose result is a world on screen has a
picture or a video, placed as `layout.md` says.

## The docs site's outline

This outline is a draft until the owner approves it. The sidebar has these groups,
in this order. A group with `+` is folded under its first page. The address of a page
stays the same when its place in the sidebar moves, because READMEs and posts link
to it. English is at the root of the site and Chinese is under `/zh-CN/`, with one
set of renders for both.

| Group | Page | Address |
| --- | --- | --- |
| Overview | What rise-origin is + | `/overview` |
| | How it works | `/how_it_works` |
| | Compared with other engines | `/compare` |
| | FAQ | `/faq` |
| | Quick start | `/quick-start` |
| Install | Choose a backend, pip and conda, offline, from source | `/install/...` |
| Build a world | Worlds and the time step, voxel structures, materials, joints, contact, signals and records | `/world/...` |
| Run a world | The viewer, record a video, record data, controllers, change a running world, serve a world remotely | `/run/...` |
| Vision | Cameras, ray sensors, stereo, VR | `/vision/...` |
| Create | Editor and Draft, use a module, write a module, package a module | `/create/...` |
| Agents | The MCP tools, embody a user in a world | `/agents/...` |
| Examples | One page per folder under `examples/`, with a grid of its runs | `/examples/...` |
| Reference | The `rsc` classes, the `create` API, settings, exceptions, troubleshooting, glossary | `/reference/...` |

## The overview pages

Reader: someone who saw the subsite, has an impression of the engine, and now wants
to know what it really is before installing. The subsite refuses mechanism; these
pages hold it, named exactly.

| Page | Holds, in order | Refuses |
| --- | --- | --- |
| What rise-origin is | The definition. A short version that names the mechanism. One render. Why the engine exists. The core concepts, each in one or two sentences: world, characterization, voxel structure, handle, create module. What the engine does and what the reader remains responsible for. A table from the reader's situation to the next page. | Steps. A row of unconnected claims. |
| How it works | The parts and what each does: the characterization, the kernel, the executor, the supervisor, the handles, the create layer. What runs on the GPU and what runs on the CPU. How a change reaches a running world. How a record leaves it. The technology by name. | Steps. Design history. |
| Compared with other engines | Engines the reader knows, one table, with what each does and the measured numbers. Every number names its scene, voxel or body count, and GPU. | Prices or numbers without their reading date. A number for another engine that the writer did not measure or cite. |
| FAQ | The questions readers asked, grouped, each answered in two or three sentences with a link. | Questions nobody asked. |

### Sentence shapes for an introduction

These shapes come from how comparable products introduce themselves inside their
docs. Each is used once, in words written for this product.

| Shape | Where it was seen | What it does |
| --- | --- | --- |
| A definition naming the category and where it runs | Coolify: "an open source, self-hostable platform for deploying and managing applications... on servers you control" | The reader places the product at once. |
| A short version that names the mechanism | Coolify: "connects to each server over SSH, prepares the server to run Docker workloads, and coordinates builds" | The reader learns what actually happens. |
| Components named, each with its job | NetBird: "four components"; Beszel: hub and agent | Later pages can use the names. |
| Technology named | NetBird: WireGuard, Pion ICE, Coturn | A technical reader can judge the design. |
| What the product does and what stays with the reader | Coolify: "Coolify coordinates", "You remain responsible for" | The reader knows who answers for what. |
| A sentence saying which page to read first | Pangolin: "Read it first." | The reader stops wondering about order. |

## Landing README

Reader: someone on GitHub deciding in one screen whether to install. `README.md` is
English. Opens with the product's name and what the reader gets, in one line.

| Part | Holds | Budget |
| --- | --- | --- |
| Top | the name as the only H1, the site's address, one line on what the reader gets, the badges, links to the site's install and docs, a render | one screen |
| What it is | the definition first, then what each part does and where it runs, then the reader's trouble it removes, one render | one sentence, two lines, one sentence |
| Blocks | one per thing the reader gets: a heading, the text, one render | three blocks, three lines of text each |
| Comparison | one line per claim, then a table against engines the reader knows; the full table on the site | ten rows |
| Install | the simplest case: one GPU, one `pip install`, one example; the other ways folded | three steps |
| FAQ | the questions readers asked, by category and fact, folded | four questions, two lines each |
| Docs and community | the docs, the issues page, a request for help | one list |
| Acknowledgements | the software under `lib/` that the engine ships | one list |
| Licence | the licence | two lines |

Refuses: feature-by-feature detail (the docs have it), design rationale (the design
pages have it), roadmap or history, slogans in headings.
Checks: every claim shows in a render or holds in the engine as released; the install
block runs as pasted; every link resolves.

## The subsite's first page

Reader: someone who has not installed and has seen a paper or the RISE site, deciding
from one screen and a short scroll. Opens with what the reader gets, in one line,
over the worlds on screen. Its form is in `visual.md`.

| Part | Holds | Budget |
| --- | --- | --- |
| First screen | the name, one line on what the reader gets, one smaller line, `DOCS ↗` and `GITHUB ↗`, the wall of worlds | one screen |
| Chapters | a title naming what the engine does, the text, one video, its readouts | seven chapters, three lines of text each |
| Start | the simplest case: one `pip install`, one example, one link to the quick start | three lines |

Refuses: a claim the render on screen does not show, a number with no GPU beside it,
internal names such as the kernel manager or the supervisor, a line that holds only in
a case the page does not name, a recap.
Checks: a reader with no background can say what the engine produces; every clip's
script exists and runs; every number was measured on the hardware its readout names.

## Example page

Reader: a user who installed rise-origin and wants to see or reuse one scene, and
knows nothing else. A composite: a how-to with small reference tables. Opens with
what the scene shows and what it demonstrates.

| Section | Holds |
| --- | --- |
| The opening | what it shows, in the page's first sentence, then the facts strip from `layout.md`, then a video of the run |
| Run it | the command, the record variant with `RISE_MODE=record`, what appears, the time and GPU memory it takes on a named GPU |
| How it is built | the script's parts in order, each with its code and one or two sentences |
| Change it | one table of the values worth changing, what each does, and a render where the effect is visible |

Refuses: other examples, theory (the overview and how-to pages have it), design
reasons.
Checks: the page's code matches the file under `examples/`; the command runs as
pasted; the facts strip matches the backends the example was run on.

## Quick start (tutorial)

Reader: a first-time user with a supported GPU who wants a world on screen in one
sitting. Opens by naming what is running at the end and how long it takes.

Shape: prerequisites as a list; then one procedure per stage, each ending in
something the reader can see; the last step shows the world the opening promised.
Every stage ends in a picture or in output the reader can compare.

Refuses: alternatives, options, flags the path does not need, explanation of why,
links out mid-procedure. Every step on the path works on a fresh machine.
Checks: a fresh reader following only the page reaches the promised state; no step
has a choice in it; each stage ends in a visible result.

## How-to guide

Reader: a user who has one goal and knows nothing else about the engine. Opens with
what the page is or with the first step, then the prerequisites; it does not open
with the state the reader has at the end.

Shape: a title naming the goal ("Record a world to video"); one procedure, or a few
under H3s in the order the reader performs them; options inside a step only when the
goal forks; a term the reader meets first is explained in one clause; a reference
table linked or, when short, placed after the procedure.

Refuses: explaining design, a recap.
Checks: each H3 is a step group; a fork is stated as a condition before its
instruction; a reader who knows nothing reaches the goal from the page alone; every
code block runs as pasted.

## Reference (Python API, settings tables)

Reader: a user mid-task looking up one entry. Opens with a sentence naming the module
or the table's subject; the entries follow.

Shape mirrors the product: one section per family under `rise_origin.rsc` (resource,
essence, entity, record, signal, recorder, controller) and one per `create` part, one
row per class, method or field, in the order the code declares them. Each row: name,
type, what it does in present tense, its unit, its default, the exceptions it raises.

Refuses: procedures, why, opinion, examples longer than a few lines.
Checks: the structure matches the code; every row uses the same column set; every
field has its unit; no sentence addresses "you".

## Troubleshooting

Reader: a user with a symptom on screen. Opens with one line on how to read the page;
entries follow, one per symptom.

Each entry has a fixed shape: the symptom as the reader sees it (the exception class
in inline code, the message quoted, the label in bold), the cause in one sentence, the
fix as a procedure. Entries are grouped by the part the symptom appears in: install,
build a world, run a world, vision, create.

Refuses: explaining the mechanism beyond the cause sentence, listing symptoms nobody
has reported, an English sentence in place of the class.
Checks: each entry's symptom is greppable from the code; each fix ends in a check that
the symptom is gone; the same class and message appear in only one entry.

## Design page (explanation)

Reader: an agent about to change code. Opens with a definition of the concept the page
is about.

Shape: the concept, the rule or the mechanism, the reason, the consequences, in that
order; a table where the content enumerates; each rule is a checkable sentence with its
reason in the same row.

Refuses: procedures, exhaustive option lists.
Checks: a reader can say afterwards why the thing is this way; every rule traces to a
consequence stated on the page; nothing describes a planned state.

## State notes (`tmp-docs/memory.md`)

Reader: the next agent, with no conversation history. Opens with the state of the
product as of the note: versions, what ships, what is open.

Shape: reference in form. One section per area; each line a present-tense fact or an
open item with who decides it. Superseded facts are removed, never struck through or
dated as history.

Refuses: narrative of how the state was reached, opinions, plans without an owner,
anything already in a design page (link to it instead).
Checks: every line still true today; no line duplicates a design page; a fresh agent
can act on each open item without asking what it means.
