# Misc

A flat pile of settled details that do not fit a rule page. Each one is a decision already made in
the code, written down so it is not re-derived or undone by accident.

## Worked example, the scoped memory provider

This is the layer rules applied to memory ownership. The problem: a sub manager allocates many
buffers and must free every one when it dies, without a manual `free` call per buffer.

- `RS_MemoryProvider` has a virtual `base()`, declared first, before `free()`, returning `this`.
- `RS_MemoryScopedProvider::base()` returns `_real->base()`.
- `device::castProviderPtrAndCall` (`src/rise_origin/device/platform/rs_platform.h`) switches and
  `dynamic_cast`s on `provider->base()`, never on `provider`.
- There is no `real()` accessor. Use `base()`.

Why it is shaped that way: the scoped provider copies the real provider's `type` field but is a
different class, so `dynamic_cast<RS_MemoryCudaProvider *>(scoped)` returns null and the process
crashes. Routing through `base()` lets every buffer, including the compute buffers whose
`fill(non-zero)`, `RS_Value` and `resize` all go through `castProviderPtrAndCall`, be allocated out
of a per-manager scoped arena and freed when the manager is destroyed.

How to apply it in a new sub manager:

- Allocate per-manager buffers through `_scoped_provider->allocate` or `allocateHost`, or pass
  `_scoped_provider.get()` to `RS_Array`, `RS_Vector` or `RS_DoubleBuffer` `init`.
- Do not write manual `.free()` calls in `_free*Data`; the arena frees them.
- Keep the context vector storage and the kernel launches on the real provider, reached through
  `kernel_manager->getDeviceProvider()`.

## Worked example, the kernel data critical zone

This is the layer rules applied to failure. The question a failed command has to answer is one
question: is the kernel context still good, or is the world dead? That decision is made in exactly
one place.

The split, and who throws:

- **Prepare** is the sub manager's constructor and its `build`. The constructor resolves references
  and takes its gid registrations. `build` checks limits and geometry and allocates the buffers. Both
  run before the context is touched, and a sub manager throws only there,
  `RS_InvalidCharacterizationException` for a bad characterization and `RS_ExecutionException` for a
  host job that will not finish.
- **Commit** is what runs inside the kernel data critical zone, where the built form reaches the
  context. A built sub manager never throws: commit, decommit, reference, dereference and every
  getter either do the work or log, because they run on the stepping thread and in destructors,
  where a throw ends the process.
- A registration or a shared manager's reference object (`RS_KernelGidRegistration`,
  `RS_KernelMaterialReference`) throws in its constructor, because it is built during another
  manager's prepare. Releasing one never throws.
- A shared manager, today the material manager and the texture manager, throws wherever it refuses,
  because it is called both from a handle command and from a sub manager's prepare.
- `RS_KernelManager` throws where a handle call asked it to: a find, a remove or a freeze on a name
  that is not there, and a name already taken.

The bracket and the single decision:

- Every context-mutating manager wraps only the actual context mutation with
  `kernel_manager->enterKernelDataCriticalZone()` and `exitKernelDataCriticalZone()`. Manager-local
  preparation (upsampling, the sky cook, the host build, buffer allocation) stays outside the
  bracket, so an out-of-memory there is still recoverable.
- The marker is a depth counter, `_kernel_data_critical_zone_depth`, not a bool, so nested regions
  work (reference material calls reference texture; cosmic calls reference texture).
- Exit is reached only on success. An exception unwinding past it leaves the depth non-zero, which
  is the signal that the context is broken.
- `_is_kernel_data_inited` is set true only at the very end of a fully successful init and reset in
  `free()`, so any init failure leaves it false. The context teardown in `free()` is guarded by it,
  which makes `free()` always safe to call from a catch and leaves the flag alone.
- `_addEntity` and `_addSignal` build a local manager, init it, and insert into the map only on
  success. The catch is cleanup only: `catch (...) { mgr->free(); throw; }`, with no recoverability
  check.
- The one recoverability decision lives in the sync thread. It checks
  `isInKernelDataCriticalZone()` in its catch. Zone entered means a dead-zone failure, so it posts
  an ERROR and terminates the kernel. Zone clear means a configuration error before the dead zone,
  so it posts an ERROR naming the id and carries on. All validation is hoisted before the dead
  zone, so the only failures that reach it are genuine out-of-memory.

## Standing constraint, `rs_world_executor.cu` stays one file

`src/rise_origin/core/executor/rs_world_executor.cu` is 2629 lines and the slowest object in the
build at 288 s. Splitting it into 12 translation units was tried, measured and reverted. Do not
retry it while the logic layer stands as it is.

- The split cannot reach the include cost, which is what actually triggers rebuilds. Each of the 12
  files still needed the same 22 `logic/*_c.h` headers, so editing any logic header dirtied all 12
  at once. That case went from 288 s to 1129 s of processor time, so the common edit got worse.
- Per-file include pruning is the fix for that, and it is blocked by the `*_c.h` headers not being
  self-contained, as described under "Which way dependencies point".
- Measured numbers worth reusing: an empty `.cu` including `rs_world_executor.h` costs 26.7 s,
  adding `rs_world.h` costs 2.2 s more, adding all 22 logic compute headers costs 8.7 s more. So
  the per-file fixed cost is about 37 s and everything above it is template instantiation.
- Compile cost tracks how big each kernel is, not how many launches there are. `_updateVisionAndRay`
  has 17 launches and takes 183 s; `_runRigidbodyContactUpdate` has 28 and takes 55 s. Never
  estimate compile cost by counting `run<` calls.
- The precondition for revisiting the split is decoupling `logic/*_c.h` so each is self-contained.
  Until that happens, attack the include graph, not the file count. This is about this file and this
  logic layer, not a general rule against splitting.
