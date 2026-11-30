# Communication between modules

How the modules of a world talk to each other. A module is a class deriving from
`RS_WorldModule` that becomes a Distributed Module of rise-world when the world is distributed:
`RS_WorldSupervisor`, `RS_WorldSentinel`, `RS_WorldWorker`, `RS_WorldLocalServer`,
`RS_WorldRemoteServer`. Nothing else derives from it, and a module has no other base class.

A component is a class a module, or another component, owns and keeps in its own process: the
worker's managers and executor, a server's session, handle and callback box, the supervisor's
database. Its owner calls it directly.

## Actions and methods

- An action is a public method of a module that another module calls through the three verbs
  below. Its arguments and its result are values: a struct with `serialize`, a scalar, a weak
  reference. It never returns a pointer, a reference, a future or a component.
- A method is a direct call inside one process: an owner on its component, a component on what
  its owner gave it. Pointers are fine there, and the owner's lifetime bounds them.
- A module never touches another module's component. What is meant for a component goes to its
  owner as an action, with the component's key, and the owner hands it on by method:
  `deliverTransactionResult(user_name, result)` reaches a session through its server.
- A component may call an action on another module with a weak reference its owner gave it in
  `start`. A session calls the supervisor this way.
- The spawner's four lifecycle verbs on its module are methods. Everything else it calls on the
  module is an action.
- In a module's header the public sections run data members, then every `methods` section with
  `Life methods` first, then every `actions` section. A component's header has only methods.

## The three verbs

rise-world's Distributed Module handle has three verbs, and `rs_world_module.h` mirrors them.

| Verb | rise-world | rise-origin macro | What comes back |
| --- | --- | --- | --- |
| post | `handle.post<Action>(args)` | `RS_MODULE_POST(reference, method, args)` | Nothing. The method's result and anything it throws are dropped. |
| async | `handle.async<Action>(args)` | `RS_MODULE_ASYNC(reference, method, args)` | `RS_WorldModuleFuture<R>` with `wait`, `get`, `isFinished`, `isValid`. `get` returns the value or rethrows. |
| sync | `handle.sync<Action>(args)` | `RS_MODULE_SYNC(reference, method, args)` | The value, or the method's exception. |

In rise-origin the method runs on the calling thread and the future is finished when it is
made. Code never assumes that. It waits or gets, and nothing else.

A module holds another only through `RS_WorldModuleWeakReference`. The spawner holds the strong
`RS_WorldModuleReference` and nobody else. All three verbs throw `RS_CommunicationException` when
the module is gone, and that is the only exception that crosses a module boundary on purpose.

## Direction

- Down is `RS_MODULE_SYNC`: a server or its session to supervisor, supervisor to worker,
  sentinel to supervisor, sentinel to worker, a server to a worker.
- Up is `RS_MODULE_POST`: worker to supervisor, worker to sentinel, worker to a server,
  supervisor to a server.
- The one that posts never waits for the result. The one above runs the handler and sends the
  result down with a call of its own, such as `deliverVerdict`, `permitExit`,
  `deliverTransactionResult` or `deliverControllerSignals`. This is what keeps every thread
  free: no layer ever holds a result it is waiting for from the layer above.
- A service, a module named `RS_WorldService<Name>` under `core/service/`, is below everyone:
  any module or component calls it with `RS_MODULE_SYNC`, it holds no reference to another
  module and never posts. The engine starts it first and frees it last.
- This holds whatever thread the poster runs on. A thread that is not a module's own could wait
  on a future without deadlocking. It still posts. One habit, kept everywhere, is what keeps the
  rule from breaking in the one place nobody checked.

## Handlers

- A handler in a flow between modules, worker, supervisor, sentinel and server among themselves,
  never throws. Success and failure are fields of its return value, such as
  `RS_WorldWorkerSyncResult` and `RS_WorldUserAdmission`, because the side that posts never sees
  an exception.
- An action a handle reaches through `RS_MODULE_SYNC`, such as the supervisor's user actions, may
  throw a kind from `rs_exception.h`. The future carries it back to the caller. Across processes
  rise-world rebuilds it from its name and its message, so every kind is constructible from a
  message alone.
- The verbs themselves throw only `RS_CommunicationException`.
- A handler never waits for an event that only its own module can deliver. In the local backend
  of rise-world a module has one mailbox thread, and such a wait is a deadlock. The rise-origin
  habit of running handlers in place is used for exactly one check, this one, and for nothing
  else. It decides no flow and no exception path.
- Arguments and results are plain structs with `serialize`, or scalars. A weak reference may be
  passed, a strong one never.

## Registration

A module that reports to another receives the weak reference in `start`, registers itself as
the last step of `start`, and gives the reference up in `stop`. A module whose own threads post
through the reference gives it up in `free`, once those threads are joined, since a thread may
be posting while `stop` runs. The supervisor and the sentinel
learn of a worker from `registerWorker`, the supervisor learns of a user from `admitUser`, and of
a server from `registerServer`. The engine never registers one module with another on its
behalf.
