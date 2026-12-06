# Pitfalls

The mistakes that bite, in roughly the order people meet them. Each has the
rule, why it happens, and where the library tests or documents it. Details
live in `Lifetimes.md`, `Sockets.md`, `Timers.md` and `Threading.md`; this page
is the checklist.

## 1. Blocking inside a handler stalls the whole loop

A reactor runs callbacks and resumed coroutines one at a time. A call that
blocks (a database write, a DNS lookup, `sleep`, a lock held by another
thread) freezes **every connection on that loop** until it returns. Nothing
in the reactor can interrupt it.

- **Find it:** `Reactor::setStallHandler(threshold, handler)` reports any
  callback that ran longer than the threshold, with its kind and descriptor.
  A coroutine that blocks after a `sleepFor` shows up as a timer stall,
  because a timer resumed it.
- **Fix it:** `co_await offload(reactor, pool, fn)` runs `fn` on a thread pool
  and resumes the coroutine on its own loop. Not for work that takes
  microseconds: each call costs an allocation, a pool submission and a
  `post()`.

See `Threading.md`, "Blocking work".

## 2. Offloaded work cannot be cancelled, and must own its data

If the awaiting coroutine is destroyed (a `withTimeout` fired, the task was
cancelled), the callable **keeps running to completion** on the pool and its
result is dropped. It occupies a pool thread until it finishes.

So the callable must capture by value or through `shared_ptr`. A reference
into the coroutine's frame dangles the moment the coroutine is cancelled while
the job still uses it. `tests/misuse/offload_dangling_capture.cpp` shows ASan
catching exactly this.

Also: do not call `pool.waitIdle()` from a loop thread (it helps drain the
pool on the calling thread, so blocking work can end up on your loop), and
drain the pool before destroying the loops it posts to.

## 3. References, views and spans in a coroutine

A coroutine copies its parameters into its frame, but a reference, pointer,
`std::string_view` or `std::span` copies only the address. The referent must
outlive the **whole coroutine**, not the call.

**Rule:** take owning types by value (`std::string`, not `std::string_view`).
Demonstrated by `tests/misuse/dangling_view.cpp`.

The same applies to buffers given to `read` and `write`: they are spans.
Awaiting immediately, in the same expression, with the buffer in the same
frame, is the safe pattern.

## 4. Lambda coroutines keep their captures in the closure

The frame stores only a pointer to the lambda object. If the closure is
destroyed while its coroutine is suspended (a temporary, a moved-from
object), the coroutine reads dead captures.

**Rule:** never `co_await` inside a lambda coroutine whose closure may die
first; pass state as parameters instead. Demonstrated by
`tests/misuse/destroyed_closure.cpp`.

## 5. Cancellation is destruction

`Task::cancel()` (or dropping the `Task`) destroys the frame wherever it is
suspended. Locals are destroyed in order, and every awaiter in flight removes
its hand-off in its destructor, which is why nothing can resume a cancelled
task.

- An awaitable of your own that hands the coroutine handle to something
  external (a registration, a timer, a queue) **must remove it in its
  destructor.** Skipping that leaves a dangling handle; resuming it resumes
  freed memory (`tests/misuse/stale_resume.cpp`).
- Never destroy a task whose body is currently executing, from inside the
  coroutine itself or from another thread. That is undefined behaviour.
  Destroy only suspended or finished tasks.
- A `spawn`ed task has no handle: there is nothing to cancel it with, and if
  what it waits on never fires, its frame is never freed. Keep the `Task`
  (`start()` it) or wrap the work in `withTimeout()` to be able to stop it.
- An exception escaping a `spawn`ed task calls `std::terminate`. Catch inside.

## 6. `syncWait` on the loop thread

`syncWait(task)` blocks the calling thread. If that is the only thread that
can resume the task (a reactor's own loop thread), it waits forever. Use it
from a thread that does not run the loop it is waiting on.

## 7. Timeouts: what counts from when

- `co_await socket.read(buf).within(200ms)` counts from the moment the
  operation **suspends**, not from when it is written, and fails only that
  operation with `ETIMEDOUT`; the socket stays usable. For `writeAll` the
  limit covers the whole write.
- A limit on a **whole task**, including `connect()`, is `withTimeout()`.
- When things become true in the same millisecond, the order is fixed (and
  tested): I/O completions are handled before timers, so data that arrives as
  a limit expires wins; a task that finishes without suspending succeeds even
  with a zero limit. See `Timers.md`.

## 8. Edge-triggered versus level-triggered `epoll`

`Reactor::add` registrations are **level-triggered by default**: the callback
keeps firing while the descriptor is ready, so a callback that reads only part
of the data is called again instead of stalling. Adding `Event::Edge` makes
delivery edge-triggered: fewer wakeups, but the callback must drain the
descriptor to `EAGAIN` itself or the rest of the data is never reported.

`Socket` uses one edge-triggered registration and is safe anyway, because
every operation runs its system call before waiting. That guarantee belongs to
the socket layer. If you register a descriptor yourself with `Event::Edge`,
you take on the drain-to-`EAGAIN` rule.

## 9. One waiter per direction, and the right thread

- At most one coroutine may wait to read and one to write on a socket. A
  second waiter in the same direction gets `std::logic_error`. A reader and a
  writer together are fine.
- A socket belongs to the loop it was created on. Awaiting its operations
  from another thread throws `std::logic_error`. Closing or destroying it from
  another thread is safe (handed to the loop). Loop-thread-only reactor calls
  made from another thread while the loop runs throw the same way;
  `cancelTimer()` is `noexcept` and aborts instead.

## 10. Closing and finishing sockets

- Closing or destroying a socket wakes pending operations with `ECANCELED`,
  queued through `Reactor::defer()` and delivered from the loop, never inline.
  A coroutine holding a `Socket&` to a destroyed socket must not touch it
  after being woken.
- A **finished** task keeps its parameters alive until the task is destroyed.
  A handler taking `Socket` by value must `close()` it explicitly before
  finishing, or the descriptor stays open until the frame is reaped.
- The reactor must outlive every socket and every task using one:
  `~Socket` calls `Reactor::remove`.

## 11. Fairness and descriptor exhaustion

- A socket whose operations keep completing immediately (a fast sender, an
  always-writable peer) would starve the rest of the loop. After 16
  consecutive immediate completions the next operation suspends and is retried
  through `defer()`, after the current batch of events. Do not rely on the
  exact figure; rely on the loop not being monopolized.
- `accept()` does not fail on `EMFILE`, `ENFILE`, `ENOBUFS` or `ENOMEM`: it
  retries every 100 ms until a descriptor is free or its own limit passes.
  The 100 ms is a constant. A server out of descriptors therefore looks
  stalled, not failed.

## 12. Stack depth depends on the compiler and optimisation level

Awaiting a child and returning to the parent use symmetric transfer, so a
chain of awaits should not grow the stack. **GCC only guarantees that when
optimising (`-O2` and up).** Measured on an 8 MiB stack with 200,000 nested
awaits: GCC 13.3 overflows at `-O0` and `-O1` and is flat at `-O2`; Clang 18.1
is flat at all three. A deep await chain in a GCC Debug build can crash where
the Release build does not.
