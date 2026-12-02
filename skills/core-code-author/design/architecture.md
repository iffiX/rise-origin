# Architecture

rise-origin is a **world engine**. One process builds a world from its characterization, runs it on
the GPU, and hands out handles so a local program, a session component and a remote client can read
and change that world while it runs. The thing that runs is a *world*, never a "sim" or a
"simulation". The word `simulation` names only the `RSC_Simulation` parameter block, which carries
the time step, the solver settings, the gravity and the vision settings.

This page is the overview: what the parts are and which rules shape them. How to shape one class is
in [class_design.md](class_design.md), and settled details that fit nowhere else are in
[misc.md](misc.md).

## 1. The overall file structure

| Path | What it is |
| --- | --- |
| `include/rise_origin/` | The public C++ headers users of the library include. |
| `src/rise_origin/` | The engine itself, plus every internal header. |
| `rise_origin/` | The Python package shipped on top of the compiled module. |
| `test/` | `test/cxx/` for the C++ suite, `test/python/` for the Python one. |
| `examples/` | Runnable scenes and demos. |
| `skills/` | The agent skills this repo carries. `rise_origin/skills` symlinks to it. |

## 2. The C++ side

| Directory | What it owns |
| --- | --- |
| `include/rise_origin/utils/` | Building blocks with no world in them: `RS_Variant`, `RS_JSON`, `RS_Bytes`, the math types (`RVec3rf`, `RQuat3rf`, `RS_Bound`), `RS_MemoryProvider`, `RS_NdMemory`, `RS_ThreadPool`, the one exception table in `rs_exception.h`, logging, serialization, `RS_Version`. |
| `include/rise_origin/rsc/` | The characterization types: `RSC_Base`, the seven families (resource, essence, entity, record, signal, recorder, controller), `RSC_World`, `RSC_Simulation`, and the file, archive, registry and validator. A characterization holds no device memory and runs no physics. |
| `include/rise_origin/core/` | The public engine surface: `RS_WorldHandle`, `RS_WorldTask`, `RS_WorldCallback`, `RS_WorldController`, `RS_WorldSession`, `RS_WorldSessionComponent`, `RS_WorldSessionAccess`, and the record and signal structs a controller reads. |
| `include/rise_origin/rise_origin.h` | The one entry class, `RiseOrigin`, with `hello(world)`, `connect(url, username, password)` and `stop()`. |
| `src/rise_origin/device/` | The device toolbox. Containers (`RS_Array`, `RS_Vector`, `RS_SoA`, `RS_BVH`, `RS_HashMap`, `RS_Sparse`), algorithms (sort, scan, reduce, search, random) and the platform layer. It knows nothing about worlds. |
| `src/rise_origin/logic/` | Physics and rendering math in header pairs, grouped by subject (`soft`, `rigid`, `vision`, `ray`, `record`, `signal`, `mesh`, `metric`, `data`, `utils`). `*_m.h` is one thing's memory layout, `*_c.h` is the compute over it. |
| `src/rise_origin/core/` | The running world. See the table below. |
| `src/rise_origin/rsc/` | The bodies of the `include/rise_origin/rsc/` headers. |
| `src/rise_origin/python/` | The nanobind module, one `rspy_init_*.cpp` per header it exposes, plus `common/`. |
| `src/rise_origin/apps/` | The standalone `rise_origin_instance` binary. |

Inside `src/rise_origin/core/`:

| Directory or file | What it owns |
| --- | --- |
| `rs_layout.h` | The pooled layouts the kernel context grows its device buffers with. |
| `kernel/` | `RS_KernelContext` in `rs_kernel_context.h`, one flat block of device buffers built from the logic `*_m.h` structs plus the accessor macros (`CTX_G`, `RB_G`, `L_G`); `RS_KernelManager` and one sub manager per characterization kind, such as `RS_KernelStructureVoxelManager` and `RS_KernelForceManager`. |
| `executor/` | `RS_WorldExecutor`, which runs the step. |
| `worker/` | `RS_WorldWorker`, which runs one world on one device: it builds the kernel manager, the io manager and the executor and steps them on its own thread. `RS_WorldWorkerPartition`, the share of a world one worker holds: its managers, its message log and the status it last reached. |
| `handle/` | `RS_WorldLocalHandle` runs every call that reaches the world on the local server, `RS_WorldForwardHandle` passes every call down to the handle below it, `RS_WorldRemoteHandle` drives a served world over its client. |
| `session/` | `RS_WorldSession`, `RS_WorldSessionDatabase`, `RS_WorldSessionHandle` and the components (generic, camera, VR, MCP). |
| `supervisor/` | `RS_WorldSupervisor`, which admits users and runs their transactions over the participants, its database `RS_WorldSupervisorDatabase` and its lock table `RS_WorldSupervisorLockTable`. |
| `sentinel/` | `RS_WorldSentinel`, which takes the fault reports of the workers, picks a response, drives the supervisor through it and sends the worker its verdict. |
| `service/` | `RS_WorldServiceIdGenerator`, which hands out every characterization's gid, and `RS_WorldServiceCharacterizationStore`, which holds the characterization of every object the world has committed. |
| `local/` | `RS_WorldLocalServer`, which serves the local user: it runs every call of the local handle on the supervisor under the user's name and keeps the user's messages, status and pending tasks. |
| `remote/` | `RS_WorldRemoteServer`, `RS_WorldRemoteServerSession`, `RS_WorldRemoteClient` and the control and video codecs. Boost.Asio TCP with optional TLS. |
| `guest/` | `RS_WorldGuest`, which attends a world served elsewhere and owns the remote client, the remote handle and the callback for it. |
| `io/` | `RS_IOManager`, the recorders and controllers of one world and a participant like the kernel manager; `RS_IORecorder` and `RS_IOHDF5Recorder`. |
| `common/` | What several modules share. `rs_world_module.h` holds `RS_WorldModule`, its two references and the three verbs. `rs_world_transaction.h` holds `RS_WorldTransaction` and `RS_WorldTransactionReport`, the command and vote grains, and `RS_WorldTransactionParticipant`, the two phase contract every manager that lands a transaction implements. The rest: `RS_WorldMessageLog`, `RS_WorldStatusReceiver`, which keeps the status and info a handle last heard and whether it is still valid, the fault report and verdict, the controller route, the record batch, and the metadata structs the handle and the kernel both read. |

## 3. The Python side

`rise_origin/` ships on top of the compiled module: `rsc` authoring classes, the `create` content
layer, and `runtime` (viewer, MCP tool registry).

`rise_origin/create` is the content layer over `rise_origin.rsc`. Every object kind is built by a
pure Python function, placed into a `Draft` tree, and compiled into world characterizations. The
authoring api, the settings field types and the module protocol tables are in the
`skills/create-module-author` skill. Read that before writing a module, and do not restate it here.

| Path | Holds |
| --- | --- |
| `create/data/` | The value types: `Pose`, `Box`, `Path`, `Dir`, `Identity`, `MaterialRequire`, `Annotation`, `Result`, `ModuleReference`, `WorldUpdate`. |
| `create/draft/` | `Draft` and `DraftPlanView`. |
| `create/editor/` | `Editor`, `EditorAccess`, `EditorJournal`, `RealizationCache`, `SceneIndex`, `EditorMaterialRequireTable`, `EditorMaterialDataTable`, `FolderManager`, the agent kernel. |
| `create/protocol/` | `@cr.module`, the registry, `Rng`, the worker pool, the logger, the shared types. |
| `create/algorithm/` | Use-or-ignore library code: fields, grid spans, tree, cloud, sediment. |
| `create/modules/` | First-party content. It is `modules/`, never `catalog/`, because a `catalog` subpackage would clobber the `cr.catalog` registry attribute. |

The create layer has four parts, and each manages one thing:

- **Module.** One pure function registered under a versioned name. Identity is
  `(name, version, settings json)`, and the same identity always produces the same content. All
  randomness comes from the seed. No file, network, environment or module-level mutable state, and
  a body cannot read the scene. The one declared exception is `is_deterministic=False` for content
  that comes out of a simulation. Registration is order free, the organization segment is the
  collision boundary, and monkey patching is banned: compose or supersede instead. The registry
  owns the dependency graph, `validate()` reports every problem together, and `resolve_pins` pins
  one version per module the way pip does.
- **Draft.** The build-side working copy, "as designed", against the world handle which is "as it is
  now". The tree is recursive with no separate entity node type, and interior nodes are untyped.
  Placement re-parents, so `place(x, on=y)` makes `x` a child of `y` and the tree is the dependency
  structure: supporters are the parent chain, dependents are the subtree. There is no relation
  graph. Every geometric query is a `Draft` method, and the receiver is both the scope and the
  reference frame, so `house.cast_ray` sees the house and `world.cast_ray` sees everything. Leaf box
  covers come from greedy meshing. Dynamic poses are stale by default.
- **Editor.** The owner, and the only door to session mutations. It holds the journal, the
  realization cache, the scene index, the material require table, the folder manager, the access
  wall and the root draft. `Draft.insert` is detached structural attach only. The boundary rule is
  zero cross-class privates: a draft holds only an `EditorAccess`, gated on a placed node, so a
  module body stays scene-blind. Sessions persist under uuid folders with an exclusive
  `session.lock`, `FolderManager` names every disk path, and `Editor.close` releases the lock.
- **Journal.** Strictly linear history, undo and retract only. Branching is `editor.fork`, which
  copies the session folder. Uids replay to their recorded values and the root uid is always 0. An
  op carries its own inverse, `undo(n)` walks back, and `retract(entry)` refuses when the entry has
  dependents. Disk is truth: no live objects cross processes.

## 4. Design rules and traps

### Which way dependencies point

```
utils  <-  rsc  <-  core public headers  <-  python bindings  <-  rise_origin/ package
utils  <-  device  <-  logic  <-  core internals
```

- `utils/` and `device/` include nothing else from the project. No world type, no characterization,
  no logic header.
- `rsc/` never includes `core/`. A characterization describes a world, it does not know a running
  one.
- `handle/`, `session/`, `remote/`, `supervisor/` and `io/` never include a logic header. The
  supervisor is the only thing that turns a handle call into a transaction, and it reaches the
  kernel manager and the io manager only through `RS_WorldTransactionParticipant` and their reads.
  Every handle passes the call down to its user.
- The kernel manager and the io manager are peers. Neither includes the other, and neither waits on
  the other: each runs its transactions in slices on the worker's stepping thread and never blocks
  on the supervisor's decision. Cross participant data, the records a recorder writes, goes
  through the coordinator as a batch that owns its memory.
- The stepping thread is the only thread that reads or writes the kernel context and the committed
  tables of the two participants, so the executor takes no guard. Every other thread hands its
  work to a participant through an `RS_Mailbox`, and only a cancel or a stop takes the
  participant's running transaction mutex.
- No data class reaches back up into its owner, and no class touches another class's privates. A
  sub manager holding a bare `RS_KernelManager *` and calling its public methods is a dependency,
  not a reach into privates.

The one loop that exists, and the debt it names: `core/kernel/rs_kernel_context.h` includes the
logic `*_m.h` layouts, so layouts sit below the context, while the logic `*_c.h` compute headers
include `core/kernel/rs_kernel.h` and `core/rs_layout.h`, so compute sits above it. The `*_c.h` headers are
not self-contained, they depend on each other's include order, and macros such as `RB_G` reach them
only through an earlier header in the list. Of the 26 `*_c.h` headers, `logic/rigid/rs_constraint_c.h`
has zero includes of its own. Do not add to this loop. A new compute header includes its own `*_m.h`
and whatever else it actually names.

### Create layer naming

- Strict `rise_origin:area.group.kind`, where `rise_origin` is the publisher org domain. In code the
  four levels are dotted, `organization.area.group.kind`. The colon is reserved for a material a
  module releases, `rise_origin.material.wood.oak:heartwood`, with a hash for one of its properties,
  `...:heartwood#soft`.
- A kind is a real, recognizable, real-world thing: `nature.tree.maple`, `vehicle.plane.concorde`.
  Areas name the subject only. Mechanism, scale and motion are columns in the row, not areas.
- No test-suite or robotics naming. MuJoCo style names such as "ant" and "quadruped" belong only
  inside the `machine.robot` group.
- Generation methods M1 to M26 are a cookbook applied inline. Extract shared code only by the rule
  of three, never as up-front infrastructure.

### The maker is an opaque black box

- The boundary between a generator and the rest of the system is a bundle plus a declaration. The
  bundle is the rsc parts. The declaration says which materials are used, the per-structure voxel
  sizes, the extents, the driver and the sensors, and it is what grounds automatic simulation
  management.
- Never build an ontology of geometry representations. No SDF kind, no grid kind, no curve kind, no
  "plane". The ontology is placement and meaning over finished voxels: rest spot, holder, joint,
  line-up face, open tags, driver, sensors.
- The test before adding any vocabulary: would this still make sense if the thing were a plain block
  of voxels with no memory of how it was built? If not, it does not go in.
- Helpers such as an SDF sampler, a stamp or WFC are use-or-ignore library code, never system
  vocabulary. Multi-resolution is one recorded voxel size per thing.
- Comprehension reads the voxels deterministically, renders views, and validates any action by
  occupancy. Markings are a fast path, never a gate.
- No ports, connection points, sockets or interface specs. Placement is solved from covers, legality
  from material classes. Joints stay inside the lowest generation module's leaf payload, because the
  engine keeps constraints within one `RSC_StructureVoxel`, so jointed things merge into one leaf,
  which is one physics unit.
- Annotations are named 3D data (point, region, path, view, note), the loosely coupled exported
  protocol of generators. They are never matched like connection points, and comprehension accepts
  annotation names as arguments only.

### Materials and dt

- A material module is a pip-like package that releases several materials. The world reference
  grammar is `module.name:material#property`.
- `MaterialRequire` is a parsed module reference plus a material reference plus a tuple of voxel
  sizes, all three mandatory.
- One version per material module per world, pinned by intersecting every version text. Require
  tables merge and dedupe per (module reference, material) and freeze through `freeze()` and
  `unfreeze()`.
- Pair and optical modules enter through `@cr.module` dependencies, and the dependency closure
  registers at compile.
- World essences compile in the order material, unary property, pair property, because the engine
  validates references backward and rejects a pair named before its materials.
- `dt` is derived, never guessed: the smallest voxel size over the pressure wave speed of the
  stiffest soft material, divided by `SOFT_INTEGRATION_FREQUENCY_MULTIPLIER`, with a rigid candidate
  from `RIGID_CONSTRAINT_DT_PER_VOXEL_SIZE`. Both constants live in `rise_origin/create/constants.py`,
  and `Editor.get_simulation_rsc` takes the smallest candidate. When no candidate exists, the
  engine's own default stands.

### The realization cache

`RealizationCache` is keyed by identity, `(module@version, settings, seed)`, so purity is a content
address. It is a SQLite index plus `.rscb` blobs. Covers and declarations persist, voxel bundles
evict first. Queries are realization-oblivious, the node's generation module decides. Known trap: a
module root with no rscs of its own restores from cache empty and marked realized.
