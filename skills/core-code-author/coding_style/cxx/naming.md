# C++ naming

How to name a method, a variable, a container, a type and a file in the C++ and CUDA tree,
so a reader learns the structure without opening a body.

## Example: the four shapes at once

```cpp
// BAD
RSize num_voxels = 0;                       // noun first
bool _structure_referenced = false;         // bare predicate
std::vector<RS_Session> session;            // singular container
std::string _voxelSignatures();             // computes, no verb
version.check_point();                      // says nothing about what it does

// GOOD
RSize _voxel_num = 0;
bool _is_structure_referenced = false;
std::vector<RS_Session> _sessions;
std::string _getVoxelSignatures();
RIndex getMaterialSidAtPoint(const RVec3rf &point);
```

## Rules

- A method that computes, looks up, constructs, or otherwise does work starts with a common
  verb. Only a method returning one of its class's own stored properties may omit it.
- Every bool variable and every bool-returning method starts with `is` or `has`.
- Variables read qualifier first, noun last: `_voxel_num`, `_block_num`, `_rigid_body_num`.
- Containers are plural. An uncountable element takes its unit noun.
- A component of a public class carries the parent's name and sits right before it.
- Ordinary software engineering vocabulary only, nothing fancier and nothing plainer.
- A member or argument name must agree with its type's vocabulary. `frame: Pose` is banned.
- Types carry their family prefix: `RS_`, `RSE_`, `R`, `RSC_`, `RSCF_`, `RSPY_`.
- This is a world engine. "Simulation" names only the `RSC_Simulation` parameter block.
- A file is `rs_<what_it_holds>.h`, all lower case with underscores.

## Verb prefixes on methods

Methods are lower camel case: `getSignalName`, `syncControllerSignal`, `hasControllerSignal`.
Keep the verb set small and common.

`make` is Python only. Never use it in C++. In C++ pick the verb that says what actually
happens: `allocate`, `init`, `build`, `pack`, `unpack`, `get`, `resolve`, `commit`, `sync`.
`_makeRecord` becomes `_allocateAndUnpackRecord`.

Reuse a verb already used in the file rather than introducing a new one. A method that just
hands back a stored member may drop the verb only when it truly returns that member and
nothing else.

## Bool prefixes

Members are `_is_*` or `_has_*`, methods are `is*` or `has*`. Real ones in this tree:
`_is_structure_referenced`, `_is_kernel_data_inited`, `hasControllerSignal()`,
`isInKernelDataCriticalZone()`. Never a bare predicate like `_structure_referenced`.

## Noun last on measures

Member variables are lower snake case with a leading underscore when private:
`_voxel_num`, `_block_num`, `_elem_num`, `_group_num`, never `_num_voxels` or `_num_active`.
The thing comes first and what is measured comes last, so grepping by the noun groups every
count together. This applies to counts most often but is the general rule for any measure
noun. Check the surrounding scope for an existing name of the same shape first.

## Containers are plural

Name a container by the plural of what it holds: `_sessions`, `_controllers`, `_records`.
Not `_session` for a vector of sessions.

An uncountable element does not get pluralized. Name the unit and pluralize that:
`_rgb_frames` not `_rgbs`, `_data_chunks` not `_datas`, `_memory_blocks` not `_memories`.

Three or four parallel containers indexed in lockstep become one container of one struct.

```cpp
// BAD, the indices can drift apart
std::vector<std::string> _stream_name;
std::vector<RS_NdMemory<RByte>> _stream_rgb;
std::vector<RSize> _stream_width;
std::vector<RSize> _stream_height;

// GOOD
std::vector<Stream> _streams;
```

Apply this to new code now. A singular container in old code is not a bug to fix on sight.
Record and signal classes have their own rules in their docstrings, and those win.

## Dependent classes carry the parent's name

If B is a smaller part of the public class A, name A `SomeTool` and B `SomeToolComponent`,
and place B directly before A in the file. `VoxelBlockView` sitting next to `OccupancyIndex`
shows no relation; it should read as `OccupancyIndexBlock`. Real pairs in this tree:
`RS_KernelControllerBundle` before `RS_KernelManager`, `RS_WorldSupervisorTransaction` before
`RS_WorldSupervisor`.

Prefer longer method names that say what the method does or returns. `check_point()` reads
like "checkpoint" and hides that it returns the material sid at a world point.

## Two or three words, and care with one

A member or a method is usually two or three words that say what it holds or does. One word
is not refused, but it is a decision to make on purpose, not a default. It fits in two cases.

- A member that is one noun and the class holds exactly one of that kind: `_world`,
  `_database`, `_kernel_manager`. A class may hold several mutexes, queues or threads, so those
  say which: `_transaction_queue_mutex`, `_report_queue_cv`, `_monitor_thread`.
- A method whose one word the repo already agrees on and that shortens every use of the
  class a great deal: `size()`, `data()`, `ptr()`, `commit()`, `retire()`. Ask whether the
  new one is in that company before writing it.

No adjective or bare state word as a member. `_suspended`, `_in_flight`, `_pending` say a
state and hide the noun. Write the noun: `_suspended_transactions`, `_in_flight_transactions`.

A local, a loop variable or a visit parameter is named by what it is, with the same words as
the type or the container it comes from: `transaction`, `command_report`, `auth`, `worker`.
Never `one`, `held`, `it`, `item`, `elem`, `x`.

```cpp
// BAD
std::deque<Transaction> _suspended;
std::mutex _mutex;
void _prepare(...);
void _check(...);
void _finish(...);

// GOOD
std::deque<Transaction> _suspended_transactions;
std::mutex _transaction_mutex;
void _prepareTransaction(...);
void _checkTransactionUnderLocks(...);
void _finishTransaction(...);
```

## Plain common words only

Use the ordinary vocabulary of software engineering. Two failures, one on each side.

| Failure | Bad | Good |
| --- | --- | --- |
| Fancy or figurative | `axis` for a grid dimension | `dimension` |
| Fancy or figurative | `cadence` for an interval | `interval` |
| Fancy or figurative | `relief` for bark surface | `detail` |
| Fancy or figurative | `look` for an optical property | `optical_mid`, `optical_mid_grid` |
| Fancy or figurative | `swell`, `knuckle` | "short and wide", "thick piece" |
| Fancy or figurative | `release` for freeing memory | `clear` |
| Over-plain dodge | "hold the body out of the step" | "the body does not participate in simulation, control and record" |
| Over-plain dodge | "take part in" | "participate" |

The test: would this word appear in ordinary software engineering writing about this
mechanism? If yes, use it even when a simpler everyday word exists. `participate`,
`register`, `commit`, `reference`, `transaction` are ordinary engineering words and are the
right ones. `release` stays in use for module version releases only. When a precise term
seems necessary and is outside engineering usage, ask first. When the user supplies the verb,
use that verb.

## The type family prefixes

| Prefix | What it is | Namespace | Example |
| --- | --- | --- | --- |
| `RS_` | a class or struct owned by the engine | `rise` | `RS_KernelTorqueManager`, `RS_WorldMessage` |
| `RSE_` | an enum and its values | `rise` | `RSE_WorldTaskState`, `RSE_WORLD_TASK_PENDING` |
| `R` | a small value type used by host and device | `rise` | `RIndex`, `RBigSize`, `RVec3rf`, `RQuat3rf` |
| `RSC_` | a characterization class users build a world from | `rise::rsc` | `RSC_Torque`, `RSC_Simulation` |
| `RSCF_` | a device compute function | `rise::logic` | `RSCF_ResolveConstraintJointDependency` |
| `RSPY_` | a Python binding type | `rise` | `RSPY_WorldViewBase`, `RSPY_NdArray` |

The `*_m.h` memory layout classes such as `RS_RigidBodyMem` keep the `RS_` prefix and live
in `rise::logic` beside the `RSCF_` functions that read them.

## World engine, not simulator

The thing that runs is a world. The whole API is shaped around `hello(world)`. Say "world",
"running world", "engine", "instance". Reserve "simulation" strictly for the internal
simulation parameter block, the `RSC_Simulation` config with time step and solver settings.
An instance runs a world, never a "sim". This is also why there is no simulation exception
kind.

## House patterns already in core

**Characterization versus RSC.** Identifiers in internal plumbing say RSC. Prose in comments
says characterization. The public handle API says characterization.

- public: `RS_WorldCharacterizationNames`, `getWorldCharacterizationNames`,
  `RS_InvalidCharacterizationException`.
- internal: `getRSC`, `SupportedRSC`, `_getRSCName`, `RS_RSCArchive`, `setSimulationRSC`,
  `getMaterialRSCByName`, the `RS_WORLD_RSC_*` constants.

**"object" is taken.** Never name an rsc family "object". That word belongs to
`RS_WorldObjectGroupMetaDataBase` (`ObjectInfo`, `ObjectMemory`, `getObjects`), where an
object is one sub-part of a record or a signal, such as a camera's rgb or depth.

**Family enums.** `RSE_KernelGidType` is the shape. The prefix names whose register it is,
the value names the family, and the value does not repeat "TYPE".

```text
RSE_KernelGidType    -> RSE_KERNEL_GID_ENTITY, RSE_KERNEL_GID_ESSENCE, ...
RSE_WorldUserRSCType -> RSE_WORLD_USER_RSC_ENTITY, RSE_WORLD_USER_RSC_ESSENCE, ...
```

The seven families are resource, essence, entity, record, signal, recorder, controller, the
same seven that `RS_WorldCharacterizationNames` lists.

## File names

A file is named after the one thing it holds, lower case with underscores, prefixed by the
family of what is inside.

```text
BAD:  KernelTorqueManager.h, rs_utils.h, kernel-torque-manager.h
GOOD: rs_kernel_torque_manager.h, rsc_mechanical.h, rs_rigid_body_m.h, rs_constraint_c.h
```

The include guard is the file name in upper case: `RS_KERNEL_TORQUE_MANAGER_H`.

## Chinese replies keep the terms in English

When writing to the user in Chinese, keep every technical term in English: cell, tile, bin,
band, halo, box, level set, particle, union, march, corner. Never translate them, `cell` as
`格子` was rejected. Write the Chinese sentence around the English noun, for example
"320 × 320 列的 cell", "halo 里的 band".
