# Examples Suite

This document describes the example categories under `examples/suite/` — what each one shows, and the individual examples it contains.

| Category | Focus |
|---|---|
| [Quickstart](#quickstart) | Start here: a Reactor, a Task, and a sleep, each in a few lines. |
| [Patterns](#patterns) | Everyday techniques: time limits, cancellation, socket deadlines, offloading blocking work, and posting from another thread. |
| [Integration](#integration) | Complete servers: the callback and coroutine echo servers, and a sharded server across a `LoopGroup`. Each starts a server and talks to it, then exits. |
| [Advanced](#advanced) | A fake clock for instant, deterministic timers, and the stall detector. |
| [Misuse](#misuse) | Mistakes the library catches instead of letting them corrupt state: what you might expect, what EventLoop does instead, and the fix. |

Every example is self-contained and finishes on its own: it builds a `Reactor`, starts the coroutines it needs with `spawn()`, and drives the loop with `pumpUntil()` until they are done. Examples never open a fixed port or wait on input; servers listen on a port the OS picks.

---

## Quickstart

Start here: a Reactor, a Task, and a sleep, each in a few lines.

### Examples

| File | What it shows |
|---|---|
| `hello_reactor.cpp` | Hello, Reactor — creating a Reactor, the epoll loop everything else runs on; scheduling work with defer() and after(); running the loop and stopping it from inside a callback; and 1 more |
| `hello_sleep.cpp` | Hello, Sleep — sleepFor(), an awaitable delay that does not block the thread; spawn(), which starts a Task<void> with no one waiting on it; several tasks sharing one thread, interleaved by the Reactor; and 1 more |
| `hello_task.cpp` | Hello, Task — Task<T>, a lazy coroutine: creating one runs nothing; starting a task by hand with start(), and reading result(); co_await between tasks to compose them; and 1 more |

---

## Patterns

Everyday techniques: time limits, cancellation, socket deadlines, offloading blocking work, and posting from another thread.

### Examples

| File | What it shows |
|---|---|
| `cancel_task.cpp` | Cancel a running task — Task::cancel(): destroys a suspended task on the spot; locals inside the task are destroyed, in the usual order; the task's pending timer is cancelled with it; and 1 more |
| `offload_work.cpp` | Run blocking work off the loop — offload(): run a function on a ThreadPoolPro pool and co_await its result; the loop staying free while the work runs; the coroutine resuming back on the loop thread |
| `post_from_thread.cpp` | Hand work to a loop from another thread — post(): the thread-safe way to run a callback on a loop; the callback running on the loop thread, not the caller's; stop() from a posted callback to end run() |
| `socket_deadlines.cpp` | Put a deadline on one socket operation — .within(): fail a read with ETIMEDOUT if it stays suspended too long; catching the failure as std::system_error at the co_await; the socket staying usable after a timed-out operation |
| `with_timeout.cpp` | Time-limit a task — withTimeout(): a task that finishes in time returns its value; a task that runs over is cancelled and TimeoutError is thrown; the cancelled task's timer is gone afterwards, nothing leaks |

---

## Integration

Complete servers: the callback and coroutine echo servers, and a sharded server across a `LoopGroup`. Each starts a server and talks to it, then exits.

### Examples

| File | What it shows |
|---|---|
| `callback_echo.cpp` | Callback echo server — the Phase 1 server: Reactor::add() with a readiness callback per socket; no coroutines on the server side -- just events and state; a coroutine client talking to it over loopback on the same loop; and 1 more |
| `coroutine_echo.cpp` | Coroutine echo server — the same server written with Task<T> and awaitable sockets; one coroutine per connection, reading like blocking code; identical behaviour to the callback server (the tests hold both to it); and 1 more |
| `sharded_echo.cpp` | Sharded echo server — LoopGroup: N loops, each on its own thread; one server per loop on a single port, via SO_REUSEPORT; per-thread setup and teardown hooks that build and destroy each server; and 1 more |

---

## Advanced

A fake clock for instant, deterministic timers, and the stall detector.

### Examples

| File | What it shows |
|---|---|
| `manual_clock.cpp` | Drive timers with a fake clock — the Reactor constructor's replaceable clock; timers firing in deadline order as fake time advances; no sleeping: a 10-second timer fires instantly when time is moved; and 1 more |
| `stall_detector.cpp` | Find handlers that block the loop — setStallHandler(): report any callback that runs longer than a threshold; which kind of callback ran long (event, timer, posted, deferred); why a blocked loop matters: every other connection waits behind it |

---

## Misuse

Mistakes the library catches instead of letting them corrupt state: what you might expect, what EventLoop does instead, and the fix.

### Examples

| File | What it shows |
|---|---|
| `close_cancels_pending.cpp` | Closing a socket under a pending read — what you might expect: the read is silently abandoned and hangs forever; what EventLoop does: the read is woken with ECANCELED; the wake coming from the loop, so closing is safe from anywhere; and 1 more |
| `double_start.cpp` | Starting or reading a Task at the wrong time — what you might expect: a second start() re-runs the body, or result() waits for it; what EventLoop does: both throw std::logic_error; the fix: start a Task once, and read result() only when done() |
| `reentrant_run_once.cpp` | Running the loop from inside a callback — what you might expect: a nested loop that "waits" for something; what EventLoop does: runOnce() rejects re-entry with std::logic_error; the fix: finish the callback and let the outer loop do the waiting; to wait inside a… |
| `wrong_thread_call.cpp` | Using a Reactor from the wrong thread — what you might expect: a race that corrupts the timer heap now and then; what EventLoop does: loop-thread-only members throw std::logic_error while the loop runs; the fix: post() the work to the loop instead |

---

## Conventions

- **One file, one example.** Each `.cpp` defines `run_examples()` and ends with `REGISTER_EXAMPLE_SUITE();`; the file name is the example name.
- **Output** is printed with `setTitle()` section headings so each run reads top to bottom.
- **Timing.** Waits are short (tens of milliseconds) with a wide margin between events, so output order does not depend on machine speed. The advanced `manual_clock` example shows how to remove real time entirely.
