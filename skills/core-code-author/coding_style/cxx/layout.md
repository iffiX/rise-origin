# C++ layout

A file reads as a coherent thesis: related items grouped, ordered in a progression a reader
can follow from the top. A pile of items with no order is unacceptable.

## Example: a header top and a class

```cpp
// BAD, no SPDX, guard does not match the file, includes unsorted, members and methods
//      interleaved, helper declared before the method it serves
#pragma once
#include "rs_kernel_data_manager.h"
#include <string>
#include "rise_origin/utils/rs_def.h"
namespace rise {
class RS_KernelTorqueManager : public RS_KernelDataManager {
   public:
    void commit() override;
    using SupportedRSC = RS_Variant<rsc::RSC_Torque>;
   private:
    void _initKernelData();
    RS_KernelManager *_kernel_manager = nullptr;
};
}

// GOOD
// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_KERNEL_TORQUE_MANAGER_H
#define RS_KERNEL_TORQUE_MANAGER_H

#include "rise_origin/core/rs_world_signal.h"
#include "rise_origin/utils/memory/rs_memory.h"
#include "rise_origin/utils/rs_def.h"
#include "rs_kernel_data_manager.h"

namespace rise {

class RS_KernelManager;

class RS_KernelTorqueManager : public RS_KernelDataManager {
   public:
    using SupportedRSC = RS_Variant<rsc::RSC_Torque>;

    RS_KernelTorqueManager(RS_KernelManager *kernel_manager, const SupportedRSC &torque_rsc);
    void commit() override;
    void decommit() override;
    bool hasControllerSignal();

   private:
    RS_KernelManager *_kernel_manager = nullptr;
    RIndex _structure_gid = RS_NULL_INDEX;
    bool _is_kernel_data_inited = false;

    void _initKernelData();
    void _freeKernelData();
};

}  // namespace rise

#endif  // RS_KERNEL_TORQUE_MANAGER_H
```

## Rules

- Organization comes first. If a file is already disorganized, stop and reorganize it before
  any other work.
- Member variables are declared before methods, inside every access section.
- A published header lives in `include/rise_origin/`. Everything else lives beside its
  source in `src/rise_origin/`.
- Definition order in a `.cu` or `.cpp` follows declaration order in its header.
- Edits are surgical and in place. Never overwrite a file wholesale from its `.bak`.
- Do not add banner comments unless asked, except the main banner of a new header section. An
  existing banner whose title is a clause is fixed as part of any change in its file; a noun
  phrase keeps its text.
- Do not extract a tiny helper that looks like an existing function.
- No `std::function` or lambda parameter unless it is a genuine callback.
- Mirror the closest sibling at every layer.
- Keep the change small. Do not restructure code you were not asked to restructure, do not
  add a layer for a case nobody has, and do not generalize something used once.
- Do not hand-format what `.clang-format` settles.

## Organize before anything

Every file presents a logical flow. Group related items and order them in a natural
progression. Give each unit a name and a `@brief` that states what it covers. Disorganized
code does not count and gets deleted whether or not it works, so reorganizing a
disorganized file is the first task, before the change you came to make.

## Member variables before methods

Inside every access section, all data members come first and all methods after. When editing
a class whose order violates this, reorder it.

## Where a file goes

| Path | Holds |
| --- | --- |
| `include/rise_origin/core/` | the world handle, session, record, signal and controller API |
| `include/rise_origin/rsc/` | the `RSC_` characterization classes users build worlds from |
| `include/rise_origin/utils/` | `rs_def.h`, `rs_exception.h`, math, memory, string, serialization |
| `src/rise_origin/core/` | kernel managers, executor, handle, session, remote, recorder |
| `src/rise_origin/device/` | device primitives: compute, sort, scan, reduce, constant memory |
| `src/rise_origin/logic/` | the per-object memory layouts and the compute functions |
| `src/rise_origin/python/` | the `RSPY_` binding layer |

`src/` carries about twice as many headers as `include/`, because an internal class keeps its
declaration next to its definition and is never published.

A `.cu` holds anything that launches or defines device work. A `.cpp` holds host-only code,
for example `src/rise_origin/core/handle/rs_world_local_handle.cpp`. A definition goes into
a header only when the language forces it: a template, a `constexpr`, or a small accessor
marked `HOST_DEVICE_INLINE_QUALIFIER`. `RS_RigidBodyMem` is a template over `RSE_FloatType`,
so it is header-only in `src/rise_origin/logic/rigid/rs_rigid_body_m.h`.

The `logic/` layer splits by suffix, and the split is consistent across `rigid/`, `signal/`,
`soft/` and the rest.

- `*_m.h` holds the memory layout of one object, for example `RS_RigidBodyMem`.
- `*_c.h` holds the compute functions over that layout, for example
  `RSCF_ResolveConstraintJointDependency`.

## The file top

Two SPDX lines, then an include guard named after the file in upper case, then includes,
then `namespace rise {`. Close with `}  // namespace rise` and `#endif  // <GUARD>`, both
carrying the trailing comment.

Includes come in groups, alphabetical inside each group.

- A `.h`: standard library `<...>` first, then project `"rise_origin/..."` paths, then
  sibling headers in the same directory by bare name.
- A `.cpp`: its own header first, then standard library, then project paths, then siblings.
- A kernel manager `.cu`: `"rise_origin/core/kernel/rs_kernel_manager.h"` first, then its
  own header. The header only forward declares `RS_KernelManager`, so the full definition has
  to arrive before it.

A header that only needs a name declares it, it does not include it. Every kernel manager
header carries `class RS_KernelManager;` above its own class.

`using namespace std;` goes after the includes and before `namespace rise {`, in a `.cu` or
`.cpp` only, about a third of the source files. Never in a header.

## What `.clang-format` already settles

The repo root `.clang-format` is Google based with an indent of 4, a column limit of 100, no
tabs, `BinPackArguments` and `BinPackParameters` off so a wrapped call puts one argument per
line, `AlignAfterOpenBracket: BlockIndent`, and braces attached to the signature. Run the
formatter and do not argue with it in the diff.

Google's `DerivePointerAlignment` is on, so `&` and `*` bind whichever way the file already
does it: `const std::string& name` in `include/rise_origin/core/rs_world_handle.h`,
`const SupportedRSC &torque_rsc` in the kernel managers. Match the file you are editing
rather than reformatting it.

## The two banner shapes

There are two shapes and no others. A main banner splits a class or a file into sections. A
sub banner splits one long function into its steps.

```cpp
    /****************************************************************
     * Data
     ****************************************************************/

    //----------------------------------------------------------------
    // Step 1: Create temporary voxels
    //----------------------------------------------------------------
```

The sub banner also splits member groups inside one main-banner section, for example the
`Config`, `OpenXR` and `Vulkan` groups inside a class's `Data` section. Never use a compact
one-line form such as `/**** Config ****/`; always the three-line dashed sub banner.

A main banner title is a short noun phrase that names the group, such as `Life methods`,
`Command bodies` or `Data manager methods`, never a clause about who calls it or when, such as
`Life, called by the engine`. A sub banner title names its step. Neither takes a period or a
comma tail. A note such as `run by the commit thread` goes in the `@brief` of the members below.

A public section of a Distributed Module, a class deriving from `RS_WorldModule`, ends its title
in `actions` when other modules call it through the three verbs of `rs_world_module.h`, and in
`methods` when its owner or a component in the same process calls it directly: `Life methods`,
`Transaction actions`. A public section of a component ends in `methods`. A private section
keeps a plain noun phrase, such as `State` or `Staging, flush and rollback`. In a module's header
the `methods` sections come before the `actions` sections, `Life methods` first, and the source
defines them in the same order. A component's header is not held to that order.

A main banner belongs in a header, including a header that holds its definitions such as the
`logic/` files. A new `.cu` or `.cpp` carries no main banner: its order already mirrors the
header, and the header's banners say where each section is. Inside a function a sub banner may
split the steps. An old source file keeps its main banners until it is cleaned on its own.

An existing banner whose title is a clause is fixed as part of any change in its file, and the
note it carried goes into the `@brief` of the members below. A title that is already a noun
phrase keeps its words, however long, and only takes the `actions` or `methods` ending.

This says what a banner looks like, not when to write one. Do not add banners unasked. The one
exception is a new section in a header: it takes a main banner of its own, so the header still
says where each section is, and an old source file that keeps its main banners takes the
matching one.

## Definition order mirrors declaration order

When you add or move an implementation in a `.cu` or `.cpp`, place it at the position
matching its header slot. A helper defined before an earlier-declared method is rejected.

## Surgical edits, never a `.bak` overwrite

When reshaping a file that has a `.bak` sibling, edit the current file in place. The `.bak`
is a reference shape only. Keep the current file's newer Doxygen comment style and naming,
and strip or add just the members that change.

## No tiny lookalike helpers

Do not add a private helper when all three hold: it is 3 to 5 lines, it is very similar to
an existing function such as a guarded wrapper or a variant taking a different argument, and
a first-time reader could not tell from the two names what separates them. Write the lines
inline at each use instead, even four times.

```cpp
// BAD, a reader of the header cannot tell these two apart
void _releaseGrid(RIndex grid_id);
void _releaseEntryGrid(const Entry &entry);

// GOOD, the two lines written inline at each of the four call sites
_releaseGrid(entry.grid_id);
```

The question before extracting: would the second name confuse someone reading the header
cold? If yes, inline it. A helper earns its name only when it is a thing someone can state
plainly. A stateless one-method class is not a concept either.

## No lambda or `std::function` parameters

Passing a lambda or a `std::function` is forbidden unless the callee genuinely needs a
callback: a function it must execute whose implementation truly varies per call site. Wiring
an object's own method through as a function parameter to dodge an include is banned. Pass
the object, or move the logic into the object that owns the dependency.

```cpp
// BAD, the manager's create door smuggled in as a function to avoid an include
void resolveMaterials(RS_KernelStructureVoxelManager &root,
                      const std::function<RIndex(const std::string &)> &create);

// GOOD, the logic lives in the manager that owns the dependency
void RS_KernelManager::resolveMaterials(RS_KernelStructureVoxelManager &root);
```

Real strategy points are allowed: a serializer's store-this-blob hook, a math field function
such as an sdf. The ban targets a bare function, a lambda or a bound method passed as a
parameter to stand in for an object.

## A local lambda as the one repeated block

One exception, and it is about reading, not about passing. When a function repeats the same
block over several members that differ only in type, such as the five manager maps of the
kernel manager, a lambda of more than one line defined in that function and called right
there is the easiest form to read, easier than five copies and easier than a private method
whose definition sits a file away. Write it, and name it like a method: a verb and a noun, two
words or more, `gather_records`, never `gather` or `f`. It stays local, it is never stored,
never passed, and never outlives the function.

```cpp
// GOOD, one block over five maps, read once
auto gather_records = [&batch](auto &managers) {
    for (auto &[name, manager] : managers) {
        ...
        ...
        ...
    }
};
gather_records(_kernel_structure_voxel_managers);
gather_records(_kernel_camera_perspective_managers);
gather_records(_kernel_camera_stereo_managers);
```

## Mirror the siblings

A new family member built next to existing siblings copies the sibling's structure exactly
at every layer: same member ordering, same method set and order, same naming pattern, same
Doxygen and comment style, same layout helpers, same ctx and host_data field naming. Open
the closest sibling, for example the torque manager and torque mem when adding a transform
manager, and copy it line for line, changing only what is semantically different. A member
that deviates from its siblings reads as foreign and breaks the thesis rule.
