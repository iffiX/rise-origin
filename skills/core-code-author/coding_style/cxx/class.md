# C++ class shape

The shapes every class in this tree already follows: how a characterization declares its
fields, how a getter is written, how ownership is spelled, and how a kernel manager and a
compute function are built.

## Example: a getter and a stored back reference

```cpp
// BAD, copies the variant on every call, cannot be called on a const manager,
//      raw owning pointer, member left indeterminate
class RS_KernelTorqueManager {
   public:
    SupportedRSC getRSC();
    std::unordered_set<RIndex> getDependentMaterialGID();
   private:
    RS_MemoryScopedProvider *_scoped_device_provider;
    RIndex _rigid_body_sid;
};

// GOOD
class RS_KernelTorqueManager {
   public:
    [[nodiscard]] const SupportedRSC &getRSC() const;
    const std::unordered_set<RIndex> &getDependentMaterialGID() const;
   private:
    RS_KernelManager *_kernel_manager = nullptr;                       // non-owning
    std::unique_ptr<RS_MemoryScopedProvider> _scoped_device_provider;  // owning
    RIndex _rigid_body_sid = RS_NULL_INDEX;
};
```

## Rules

- A getter that hands back stored data returns `const T &` and is `const`.
- `[[nodiscard]]` on a getter whose result is the whole point of the call.
- A parameter that is only read is `const T &`. A raw pointer parameter means the callee
  keeps a non-owning back reference.
- Owned things are held in `std::unique_ptr`, shared ones in `std::shared_ptr`. A raw
  pointer never owns.
- Every index and handle member is initialized at its declaration with the null constant.
- Every override writes `override`. Every abstract base writes `virtual ~X() = default;`.
- `RS_ENUM` is the only way an enum is declared.
- Never write `__device__` or `__forceinline__` directly, use the qualifier macros.
- A device compute function is an `RSCF_` class with one static `run`.
- Kernel data is allocated in `_initKernelData()` and given back in `_freeKernelData()`,
  guarded by one `_is_kernel_data_inited` flag.
- Every data manager implements all five lifecycle verbs.

## The `RSC_` class member set and order

A characterization states its public fields first, each with a `///` line, then the
protected serialization hooks in this fixed order.

```cpp
class RSC_Force : public RSC_SignalBase {
   public:
    /// Name of the structure to apply the force signal to.
    std::string structure_name;

    /// Voxel range (bound) to apply the force signal to.
    RBound3ri voxel_range;

    /// Structure scope ID of the body to apply force to (default RS_NULL_INDEX for all).
    RIndex body_sid = RS_NULL_INDEX;

    bool operator==(const RSC_Force& other) const;

   protected:
    void _validate(RS_RSCValidator& validator) const override;
    void _read(const RS_RSCFileTreeReader& tree) override;
    void _write(RS_RSCFileTreeWriter& tree) const override;
    void _deserialize(RS_RSCArchive& archive) override;
    void _serialize(RS_RSCArchive& archive) const override;
    RSCRef<RSC_Base> _shallowCopy() const override { return RSCRef<RSC_Base>::fromThis(this); }
};
```

A new characterization copies that member set in that order. Do not reorder the hooks, do
not add one, do not drop one.

## Null-constant initialization at the declaration

```cpp
// BAD
RIndex body_sid;
RHandle _torque_signal;

// GOOD
RIndex body_sid = RS_NULL_INDEX;
RHandle _torque_signal = RS_NULL_HANDLE;
```

An index or handle is never left indeterminate, in a public field or a private member alike.

## `RS_ENUM` is the only enum form

```cpp
// BAD
enum class RSE_WorldTaskState { PENDING, SUCCESS, FAIL };

// GOOD
RS_ENUM(
    RSE_WorldTaskState,
    unsigned int,
    (RSE_WORLD_TASK_PENDING, 0),
    (RSE_WORLD_TASK_SUCCESS, 1),
    (RSE_WORLD_TASK_FAIL, 2)
)
```

The macro takes the enum name, its underlying integer type, then one parenthesized name and
value per entry. Values are written out explicitly, never left implicit.

## The CUDA qualifier macros

`rs_def.h` defines five macros that stand in for the CUDA qualifiers and compile away on a
host-only build. Never write the CUDA keyword directly.

| Macro | Expands to |
| --- | --- |
| `GLOBAL_QUALIFIER` | `__global__` |
| `DEVICE_QUALIFIER` | `__device__` |
| `HOST_DEVICE_QUALIFIER` | `__host__ __device__` |
| `DEVICE_INLINE_QUALIFIER` | `__device__ __forceinline__` |
| `HOST_DEVICE_INLINE_QUALIFIER` | `__host__ __device__ __forceinline__` |

## The `RSCF_` compute function shape

A device compute function is a class deriving from `device::RS_ComputeFunction<Self>` with
one static `run` templated on the kernel type.

```cpp
/**
 * @brief Resolves each joint's body and signal references.
 */
class RSCF_ResolveConstraintJointDependency
    : public device::RS_ComputeFunction<RSCF_ResolveConstraintJointDependency> {
   public:
    template <typename Kernel>
    HOST_DEVICE_INLINE_QUALIFIER static void
    run(Kernel *k, RSize constraint_joint_segment_offset, RSize rigid_body_segment_offset) {
        RHandle constraint_joint = index1D() + constraint_joint_segment_offset;
        auto &ctx = k->ctx;
        ...
    }
};
```

- The class name says what the pass does, and it is the whole comment target. The `@brief`
  sits on the class, not inside `run`.
- `run` takes the kernel pointer first, then the offsets, and reads its element index from
  `index1D()`.
- The kernel context is bound once as `auto &ctx = k->ctx;` before any field access.

## The manager init and teardown pair

Kernel data is allocated in `_initKernelData()` and given back in `_freeKernelData()`, and a
single `_is_kernel_data_inited` flag guards both.

```cpp
// BAD, free runs on a manager that never allocated
void RS_KernelTorqueManager::decommit() {
    _freeKernelData();
}

// GOOD, the flag is set after init and cleared after free, and free checks it again
void RS_KernelTorqueManager::commit() {
    _initKernelData();
    _is_kernel_data_inited = true;
}

void RS_KernelTorqueManager::decommit() {
    if (_is_kernel_data_inited) {
        _freeKernelData();
        _is_kernel_data_inited = false;
    }
}
```

## The five lifecycle verbs

`RS_KernelDataManager` declares five verbs and every data manager implements all five, in
this order.

| Verb | What it does |
| --- | --- |
| `build` | generate the built form and allocate its buffers, reading and writing this manager only |
| `commit` | put the built form into the kernel context |
| `decommit` | take the built form out of the kernel context |
| `retire` | give back every name and every reference, leaving the context untouched |
| `unretire` | take back what `retire` gave up |

A new manager overrides all five in that order and mirrors the closest existing manager line
for line.

The constructor and `build` split one rule. What reaches outside the manager stays in the
constructor: registering the name and the id, taking a reference, reading a manager it depends
on. What reads and writes this manager only goes into `build`, which the kernel manager may run
on another thread. Both may throw; nothing after `build` does.

## The four component verbs

Every component of a world, a module such as `RS_WorldSupervisor` or `RS_WorldWorker`, a
manager such as `RS_KernelManager`, an executor or a server, has the same four verbs, in this
order. The constructor and the destructor are empty.

| Verb | What it does |
| --- | --- |
| `init` | take the ids, the config and the local resources: memory, logger, child components, own objects. Starts no thread, takes no reference to another module, calls no other component's `start`. |
| `start` | take the weak references to the modules it talks to, start the child components, start the threads, then register with the modules it reports to as the last step. |
| `stop` | tell the threads to end, stop the child components, give the references up. Idempotent, and safe on a component that never started. |
| `free` | join the threads, free the child components in the reverse order of `init`, give the local resources back. Idempotent, and safe after an `init` that threw. |

A component with no threads and no children still has all four, empty, so the spawner calls one
set on every component: `init` on each in dependency order, `start` in the same order, `stop`
and `free` in reverse. What a module does between `start` and `stop`, such as a worker being
synced or permitted to exit, is a call between modules and never a fifth verb.
[design/communication.md](../../design/communication.md) holds the call rules.
