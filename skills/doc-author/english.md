# English register

An English page here reads as a native technical writer's page, in the register
the Google, Microsoft, GitHub and GitLab guides describe. Nothing in it is a
rendering of a Chinese sentence.

## Authorities

| Guide | What it settles here |
| --- | --- |
| Google developer style | present tense, second person, conditions before instructions, no future features |
| Microsoft style | the step shape, verbs first, brevity, sentence-case headings |
| GitHub docs style | procedure order, placeholders, alerts, code blocks, link text |
| GitLab word list | the banned words and their reasons, no em dash |
| Diátaxis | which sentences belong to which kind of page |
| vale-ai-tells | the named sentence shapes that mark machine prose |
| humanizer:humanizer (upstream `blader/humanizer`) | one pass over the whole page after drafting; it removes padding and never swaps a term for an everyday word; where it differs from this page, the stricter rule holds |

## Voice

| Rule | Reason |
| --- | --- |
| Present tense; `will` only for an event at a stated later moment. | The page describes standing behaviour, and a future promise ages. |
| Second person for the reader; a reference entry addresses nobody and states facts. | Person drifting between pages has no principle behind it. |
| The writer is absent: no `we`, `us`, `let's`, `I`. | The writer is not beside the reader. |
| Active voice, with the acting component named. | Passive hides which component acts. |
| An instruction is an imperative sentence. `You can` states an option only. `You should` never appears; a requirement says `must`, an option says `can`. | `should` leaves the reader asking what happens if not. |
| At most 25 words and two clauses per sentence; at most four sentences per paragraph. | Longer sentences hide the verb; longer paragraphs hide the point. |
| Sentence-case headings, no end punctuation, no bold inside. | Headings are scanned in a sidebar. |

## The step shape

A procedure is an ordered list introduced by one line ending in a colon, with
its prerequisites stated before the list, never inside a step.

| Inside one step | Rule |
| --- | --- |
| Order | optional marker, then condition or location, then the action, then the result |
| Marker | `Optional:` at the start when the step can be skipped |
| Condition or location | first, as a short clause: `In the viewer,` or `If the world has no camera,` |
| Action | one imperative verb, one action; a menu path is `**A** > **B**` |
| Result | only when success and failure look alike to the reader; in the same paragraph as the action |
| Form | a complete sentence with a period; markup `1.` on every item |
| Count | at most nine steps; a longer task splits at a heading |
| Single step | one bullet |

`Select` for anything on a screen; `run` for a command; `open` for a page or
file. `Click` and `navigate to` do not appear.

## Placeholders, code and output

| Item | Rule |
| --- | --- |
| Placeholder | `<kebab-case>` inside a code span or block; the sentence before its first use says what replaces it |
| Placeholder in prose | never; the sentence names the thing (`the output path`) |
| Code block | opens with a language tag (`bash`, `python`, `json`, `text`); no `$` prompt |
| Output | its own `text` block after the command block; long output cut with `...` on its own line |
| Inline code | commands, flags, file paths, classes, fields, values the reader types |
| UI label | bold, exactly as the interface shows it |
| Exception | its class in inline code, quoted exactly; a one-clause gloss after it once |
| Unit | every physical value has its unit: `0.01 m`, `5 ms`; a code value keeps the unit in the sentence beside it |

## Product terms

| Write | It means | Never |
| --- | --- | --- |
| rise-origin | this engine, the single-device edition of RISE; lowercase with the hyphen, also at the start of a sentence | RiseOrigin, Rise Origin, Rise-Origin |
| `rise_origin` | the Python package and the C++ library, in code font | rise-origin in code |
| RISE | the whole system rise-origin belongs to | Rise, rise |
| world | the thing that runs | sim, simulation, scene (for the running thing) |
| simulation | the `RSC_Simulation` parameter block alone | any other use, apart from the category word in a definition |
| characterization | the description of a world, built with `rise_origin.rsc`; it holds no device memory and runs no physics | spec, config |
| voxel structure | one `StructureVoxel`, made of bodies and constraints | object, model |
| handle | what a program holds to read and change a running world | pointer, connection |
| create layer, module, draft, editor | the content layer over `rsc` and its parts | catalog, plugin |
| backend | `cuda12`, `cuda13`, `cpu` | build, flavour |
| CUDA | the GPU platform, spelled as this repository spells it | any other spelling |

## Banned words

| Word | Reason | Use instead |
| --- | --- | --- |
| simply, simple, easy, easily, just, obviously | tells a stuck reader they are slow | delete |
| please | a step is not a request | delete |
| note that, it is worth noting, keep in mind | announces instead of stating | delete the phrase, keep the fact |
| currently, at the moment, for now | dates the page | delete; the page is now |
| in order to | filler | `to` |
| utilize, leverage | formal register | `use` |
| via | vague preposition | `through`, `with`, `by` |
| e.g., i.e., etc. | abbreviations read badly aloud and in translation | `for example`, `that is`, list the items |
| once (as "after") | ambiguous with "one time" | `after`, `when` |
| may, might | reads as doubt | `can` for ability, `must` for a requirement |
| should | ambiguous between advice and requirement | `must`, or state the consequence |
| allow, enable (as "lets you") | passive framing of a feature | name what the reader does |
| above, below | breaks when content moves | `earlier`, `following`, or a link |
| and/or | ambiguous | `or`, or both cases spelled out |
| robust, seamless, powerful, comprehensive | unmeasured adjectives | the number, the list, or delete |
| delve, harness, embark, landscape, tapestry | machine vocabulary | plain verb or delete |
| stunning, realistic, photorealistic, massive | unmeasured adjectives on a render | the voxel count, the GPU, what the picture shows |

## Banned sentence shapes

Each name is a rule in vale-ai-tells. Recognise the shape, then rewrite the
whole sentence. A swapped word keeps the shape.

| Shape | Recognise it by | Do instead |
| --- | --- | --- |
| Counted lead-in | "three things", "two ways", then a list | drop the count; the list shows its length |
| Contrastive pivot | "not X, but Y", "rather than X", "X, not Y" | state Y; X was never proposed |
| Negated fact | "no configuration is required", "needs no database", "never leaves" | state what is present, or delete |
| Stacked absence | "No X. No Y. No Z." | one sentence with the positive fact |
| Anthropomorphism | the engine waits, wants, decides, refuses, answers | the verb it performs: returns, raises, stops, steps |
| Graded mechanism | "brittle", "benign", "smart" on a component | the measurable property |
| Trailing participle | ", making every read a miss", ", ensuring consistency" | a second sentence with its own subject, or delete |
| Shell noun copula | "The problem is that", "The point is" | state the fact as the sentence |
| Label and explain | "The takeaway: always test." | a sentence with a verb |
| Announcement heading | "What you'll learn", "Overview of this page" | a heading naming the content |
| List introduction | "Here's a breakdown", "Below you'll find" | the introducing line names the list's subject and ends in a colon |
| Hedge stack | "could potentially", "may possibly", "it's important to note" | one modal or none |
| Formal transition | "Moreover", "Furthermore", "Additionally" at sentence start | delete; order the sentences instead |
| Sequencing marker | "Firstly", "Secondly", "Finally" | an ordered list, or plain sentences |
| Conclusion marker | "In conclusion", "Ultimately", "In short" | delete the paragraph |
| Rhetorical self-answer | "The catch? ..." , "Why? Because" | state the fact |
| Verb tricolon | "build, test, and deploy" as the default rhythm | the actual number of items |
| Mic drop | "It matters." "Full stop." | delete |
| Figurative verb | mints, rides, travels, lives, owns, carries, earns, lands, surfaces, fires, clears, ships (for a release), wires, stands (for exists), hands out, spins up, lights up, bakes in | generates, is sent, is in, has, includes, returns, appears, is released, exists, gives |
| Unbaselined comparison | "significantly faster", "much lower" | the number and what it was measured against, or delete the adverb |
| Self reference | "as mentioned above", "as we'll see", "this page explains" | a link, or delete |

Over-correction is its own tell. A rewrite subtracts and sharpens; it adds no
first person, no invented numbers, and no manufactured stakes. Sentences of
varied length stay.

## Manual anti-patterns

A manual page is technical documentation. The reader wants to know what a thing
is and how to use it.

| Anti-pattern | Bad | Do instead |
| --- | --- | --- |
| Headless opening: the first sentence under the title has no subject | "Build worlds on your GPU, watch them live, and record them to video." | Start with the thing the title names and say what it is, or speak to `you`: "rise-origin is a GPU voxel and multiphysics engine that runs one world on one device." |
| Topic list as an opening | "How characterizations, the kernel and handles fit together, and where a change goes." | State the content: "A handle call becomes a transaction, and the supervisor runs it on the kernel manager and the io manager." |
| Question as a hook | "Have a Blackwell GPU? Install `cuda13`." | A condition: "If your GPU is a Blackwell card, install the `cuda13` backend." |
| Causative definition | "`dt_ratio` turns the solver's step into something safer." | `X is`, in one sentence: "`dt_ratio` is the multiplier on the automatically chosen time step." |
| Parallel items packed into a paragraph | "Rigid segments keep their shape. Soft segments deform under load." | Name the kinds in the introducing line, then one bullet each. |
| Talking to nobody: the page discusses itself | "The design fits in one sentence." "This page walks through each step." | Delete; state the fact, and use `you` when the reader acts. |
| Living object: a thing does what only a person can | "The world must first choose its voxel size." | The person is the subject: "Choose the voxel size first." A program does only what it performs. |
| Everyday word for a term | "The engine cuts the shape into little blocks." | The term the field uses, from the following tables: "The engine voxelizes the shape." |
| One-word answer | "It disappears." | A full sentence with the mechanism: "The sentinel removes the whole structure when one of its voxels holds a NaN." |
| Advertising or attacking another engine | "Forget MuJoCo, rise-origin leaves it far behind." | What each engine does, and each number with its scene and GPU. |
| Sales tone from the subsite | "Beautiful worlds, one click away." | What the call does: "`Viewer.run_interactive` opens a window that redraws the world at `display_fps`, 60 by default." |
| A number with no hardware | "Runs millions of voxels in real time." | The scene, the count and the GPU: "This world of 5 million voxels steps `<n>` times per second on an RTX 4090." |
| A render described by its look | "A stunning, realistic pool." | What it shows: "A pool of water voxels lit by one emissive sphere." |
| Colloquial from top to bottom on an architecture page | "Can another program mess with my world?" | Plain answers go in the FAQ. `How it works` is for technical readers and holds the transaction, the participants and the kernel layout. |
| Stating a date, when the page describes the product as it is now | "These results were measured on 2026-10-26." | Delete the date: "The measured results are:" Only a table surveying other engines states a reading date. |
| A feeling as a condition | "Changed your mind?" | "If you no longer need it" |
| `Same as above` in a table | "Same as above" | Write the content in full. |
| Definition with a sales tail | "The viewer is a live window onto your world, no setup needed, works with every example." | End the definition at the period. The next fact is its own sentence, addressed to `you`. |
| One thing under several names | "the sim", "the scene" and "the run" in one section | One name per thing: "the world". |
| Dangling reference: it, that side, the other end | "When that side stops, the file closes." | Name the noun: "When the world stops, the recorder closes its file." |
| Misplaced subject | "Records wait for the next flush." | The acting component is the subject: "The recorder writes its records at each flush." |
| Empty lead-in | "The settings go like this." | Name the subject in a line ending in a colon: "Each setting means:" |
| Colloquial heading | "What's different", "Later", "Try it", "Careful" | A heading naming the content: "Differences", "Maintenance", "Verify the run", "Risks". |
| Guessing at a cause | "Most likely the body is too small." | "The usual cause is a rigid body under about 30 voxels." |
| Assuming where the reader is | "The rest stays on your side." | Name the thing: "The rest of the step runs on the GPU." |
| Answering half the question | A question about two backends, answered for one. | Answer every part. |

### Terms

Prose uses the right-hand word. A label quoted from the interface stays bold and
exact, whatever this table says.

| Do not write | Write |
| --- | --- |
| sim, simulation, scene (for the running thing) | world |
| block, cube, pixel (for the smallest element) | voxel |
| object, model, creature (for a `StructureVoxel`) | voxel structure, or the name the example gives it |
| piece, part (of a structure) | segment |
| frame (for a solver step) | step; a frame is a rendered image |
| tick (for a solver step) | step |
| speed (with no unit) | steps per second, frame time |
| VRAM, video memory | GPU memory |
| touch, get at (for data) | read, write |
| dial | connect to |
| stuff, things | the named thing, such as a voxel size or a time step |
| says, reads (for a status) | shows |
| comes back | returns, restores |
| by itself (of a program) | automatically |
| one copy (of a running program) | one instance |
| tick (a box) | select |

## Sentence patterns

Each is an example, fits the situation named, and appears at most once per
page. Reuse the shape and none of the words.

| Example | Fits |
| --- | --- |
| `Viewer.run_headless` steps the world with no window until `duration` seconds have passed. | the first line of a reference entry |
| After the package is installed, `import rise_origin` works in this environment, and every step below runs there. | the opening of a how-to guide (each page writes its own; never this sentence on two pages) |
| Before you start, your GPU must be one the chosen backend supports. | a prerequisite line above a procedure |
| In the viewer, select **Pause**. | a step inside the interface |
| If the world has no camera, skip this step. | a conditional step |
| Run `RISE_MODE=record RISE_OUT=boxes.mp4 python examples/basic/boxes.py`. The script opens no window and writes `boxes.mp4` when the run ends. | a step whose result is invisible until stated |
| You can set the time step with `dt` or leave it to `dt_ratio`. | stating an option, the one use of `you can` |
| The engine raises `RS_InvalidCharacterizationException` when a constraint names a segment that does not exist. | a cause line in troubleshooting, with an example class |
| A characterization is the description of a world, and it holds no device memory and runs no physics. | a definition in reference or explanation |
| A draft holds only an `EditorAccess` so that a module body cannot read the scene. | a design page stating a rule with its reason |
