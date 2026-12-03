# Test Suite

This document describes the test categories under `tests/custom/suite/` — what each one covers, and the individual suites it contains.

| Category | Focus |
|---|---|
| [Unit](#unit) | Individual components in isolation: the reactor and its timers, sockets and their time limits, tasks, sleeping, timeouts, endpoints, the timer queues and `UniqueFd`. |
| [Integration](#integration) | The echo servers on real sockets. One shared scenario set (`support/echo_harness.h`) holds the callback and coroutine servers to identical behaviour, and a sharded server checks several loops on one port. |
| [Lifecycle](#lifecycle) | Ownership and destruction of `Task`s and `Socket`s, including mid-suspend. |
| [Concurrency](#concurrency) | Real threads: tasks resumed across threads, `post()` / `stop()`, `offload`, `LoopGroup` and cross-thread socket use. All of it runs under ThreadSanitizer in CI. |
| [Regression](#regression) | Bugs that must stay fixed, and the randomized timeout / I/O / cancellation race test that checks every outcome against a model. |

---

## Unit

Individual components in isolation: the reactor and its timers, sockets and their time limits, tasks, sleeping, timeouts, endpoints, the timer queues and `UniqueFd`.

### Suites

| File | What it covers |
|---|---|
| `build.cpp` | EventLoop build smoke test suite — Library version string is reported; ThreadPoolPro, FunctionPro and PoolPro (PoolAllocator) headers compile and link into… |
| `endpoint.cpp` | EventLoop::Endpoint test suite — IPv4 and IPv6 parsing, port and text round trips; Rejection of malformed addresses; Conversion from a kernel-provided sockaddr |
| `reactor.cpp` | EventLoop::Reactor test suite — Registration, modification and removal of descriptors; Dispatch of readiness events with the reported flags; Level- vs edge-triggered delivery; and 3 more |
| `reactor_affinity.cpp` | EventLoop::Reactor thread-ownership test suite — While a loop runs, loop-thread-only members refuse other threads; post() and stop() stay available to every thread; Before run() and after it ends, any thread may set up or tear down; and 1 more |
| `reactor_defer.cpp` | EventLoop::Reactor::defer test suite — Deferred callbacks run on the next wait without blocking; They run after the events of that wait; A callback deferred from a deferred callback waits for the next wait; and 1 more |
| `reactor_timers.cpp` | EventLoop::Reactor timer test suite — at/after/cancelTimer with a controllable clock; Timers run after I/O in the same iteration; Ordering, never early, handle safety; and 2 more |
| `sleep.cpp` | EventLoop::sleepFor / sleepUntil test suite — A sleeper resumes at its deadline and not before; A due deadline does not suspend; Destroying a sleeping Task cancels its timer; nothing resumes later; and 1 more |
| `socket.cpp` | EventLoop::Socket test suite — read/write/writeAll: immediate completion, suspension and resumption; EOF, errors, empty sockets and bad arguments; One waiter per direction, reader and writer running together; and 2 more |
| `socket_timeouts.cpp` | EventLoop::Socket time limit, cancellation and back-off test suite — .within() on read, writeAll and accept; Data that is ready beats a timeout that is also due; Closing under a timed operation, and destroying its Task, leave no timer; and 1 more |
| `stall.cpp` | EventLoop::Reactor stall detector test suite — A callback that blocks the loop is reported, with its kind and duration; Fast callbacks and a disabled detector report nothing; Event, timer, posted and deferred callbacks are each attributed correctly; and 1 more |
| `start.cpp` | EventLoop::spawn and Task::start test suite — spawn() runs eagerly up to the first suspension; Detached tasks finish when whatever they wait on fires; Bad arguments are rejected; and 1 more |
| `task.cpp` | EventLoop::Task test suite — Lazy start, results, void tasks and move-only results; Exception propagation through awaits; Misuse that must fail loudly rather than corrupt state; and 1 more |
| `timeout.cpp` | EventLoop::withTimeout test suite — Success, timeout, and exceptions; A timed-out task is cancelled: locals destroyed, never resumed, its I/O deregistered; Tie-breaking and the zero limit; and 2 more |
| `timer_queues.cpp` | Timer queue test suite: TimerHeap and TimerWheel — Ordering, "never early", and one-millisecond resolution; Cancellation, stale handles, slot reuse; Callbacks that cancel or insert timers while a pass is running; and 2 more |
| `unique_fd.cpp` | EventLoop::UniqueFd and setNonBlocking test suite — Ownership and closing on destruction; Move, release and reset semantics; setNonBlocking success and failure |

---

## Integration

The echo servers on real sockets. One shared scenario set (`support/echo_harness.h`) holds the callback and coroutine servers to identical behaviour, and a sharded server checks several loops on one port.

### Suites

| File | What it covers |
|---|---|
| `coro_echo_server.cpp` | CoroEchoExample::EchoServer (coroutine version) integration suite — Coverage: the shared echo scenarios in <support/echo_harness.h>, run against the Phase… |
| `echo_server.cpp` | EchoExample::EchoServer (callback version) integration suite — Coverage: the shared echo scenarios in <support/echo_harness.h>, run against the Phase… |
| `sharded_echo.cpp` | Sharded echo server: several loops, one port, SO_REUSEPORT — Every loop listens on the same port and echoes correctly; The kernel spreads connections over more than one loop; A large payload survives, and shutdown is clean |

---

## Lifecycle

Ownership and destruction of `Task`s and `Socket`s, including mid-suspend.

### Suites

| File | What it covers |
|---|---|
| `socket_lifetime.cpp` | EventLoop::Socket lifetime test suite — Destroying a Task suspended on a socket deregisters its operation; A Task that owns its Socket closes it when destroyed mid-read; Closing or destroying a Socket wakes pending operations with ECANCELED, from the loop…; and 1 more |
| `task_lifetime.cpp` | EventLoop::Task lifetime test suite — The Task owns its frame: destroying it mid-suspend runs destructors of everything…; Parameters are owned by the frame; Awaiters that deregister make destruction safe against late resumption; and 1 more |

---

## Concurrency

Real threads: tasks resumed across threads, `post()` / `stop()`, `offload`, `LoopGroup` and cross-thread socket use. All of it runs under ThreadSanitizer in CI.

### Suites

| File | What it covers |
|---|---|
| `cross_thread.cpp` | Cross-thread Task test suite — syncWait blocks until a task that another thread resumes finishes; syncWait is safe to call from many threads at once |
| `loop_group.cpp` | EventLoop::LoopGroup test suite — One thread per loop; setup and teardown run on that loop's thread; Loops run independently; Failures in setup and in a running loop stop the group and are reported; and 1 more |
| `offload.cpp` | EventLoop::offload test suite — Work runs on a pool thread and the coroutine resumes on its loop thread; Values, void, exceptions and move-only results; The loop keeps serving other work while a job blocks; and 2 more |
| `reactor_post.cpp` | EventLoop::Reactor::post / stop across threads — post() wakes a loop that is blocked waiting; Order, posting from the loop itself, and from many threads at once; Round trips between two threads (no lost wakeup); and 2 more |
| `socket_threads.cpp` | EventLoop::Socket cross-thread behaviour — Closing or destroying a Socket from a thread that does not own its loop is handed to…; Awaiting a socket operation from the wrong thread is refused |

---

## Regression

Bugs that must stay fixed, and the randomized timeout / I/O / cancellation race test that checks every outcome against a model.

### Suites

| File | What it covers |
|---|---|
| `stale_events.cpp` | Reactor stale-event regression suite — A descriptor number closed and reused inside one dispatch batch must not receive the… |
| `timeout_races.cpp` | Timeout/I-O/cancellation race regression suite — `.within()` reads and `withTimeout()`-wrapped reads, mixed; Data, timeout, and cancellation outcomes at identical and adjacent steps; No leaked timers or registrations afterwards |

---

## Conventions

- **One file, one suite.** Each `.cpp` holds `static void` cases, a `run_tests()` that calls `RUN()` for each, and `REGISTER_TEST_SUITE();` at the end. A file name is its suite name.
- **Shared test doubles** live in `support/reference.h` and the headers it includes: `Pipe` (a non-blocking descriptor pair), `Gate` (a hand-driven awaitable), `ManualClock` (test-controlled time) and `LoopThread` (a loop on its own thread). `support/echo_harness.h` holds the echo scenarios.
- **No real waiting.** Timer behaviour is driven by `ManualClock` through the `Reactor` constructor, so time-based tests are instant and deterministic. Where real threads are needed, `waitFor()` polls a condition instead of sleeping a fixed time.
- **Counters gotcha.** `CHK`, `RUN` and friends update file-scope counters named `pass`, `fail` and `total`, so a local variable with one of those names is silently clobbered by the next `CHK`.

The deliberate-misuse programs in `tests/misuse/` are separate from these suites; see `docs/Lifetimes.md`.
