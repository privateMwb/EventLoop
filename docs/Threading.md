# Threading

## The model

One reactor per thread. A reactor, and everything created on it (sockets,
timers, coroutines), belongs to the loop thread that runs it and never moves.
Parallelism comes from running several independent loops, and blocking work
leaves a loop by way of a thread pool.

```
          main thread                loop threads (LoopGroup)           pool threads
        ┌─────────────┐         ┌───────────────────────────┐        ┌───────────────┐
        │ start/stop  │ post()  │ Reactor 0  sockets timers │ detach │ ThreadPoolPro │
        │ clients ... ├────────►│ Reactor 1  coroutines     ├───────►│  blocking     │
        └─────────────┘ stop()  │ Reactor N  ...            │◄───────┤  work         │
                                └───────────────────────────┘ post() └───────────────┘
```

Nothing is shared between loops. A connection is accepted by one loop and
stays on it for its whole life.

## What is thread-safe

Exactly this, and nothing else on a reactor:

| Call | From any thread? |
|---|---|
| `Reactor::post(task)` | **yes** |
| `Reactor::stop()` | **yes** |
| `LoopGroup::stop()` | **yes** |
| `ThreadPoolPro::ThreadPool` | yes (its own rules) |
| `Reactor::now()` | yes (reads the clock) |
| `add`, `modify`, `remove`, `at`, `after`, `cancelTimer`, `defer`, `setStallHandler`, `runOnce`, `run` | loop thread only |
| `size()`, `contains()`, `timerCount()` | loop thread only; not enforced, racy from elsewhere |
| awaiting a `Socket` operation or `offload` | the owning loop's thread only |

**Enforcement.** While a loop is running, the loop-thread-only calls above throw
`std::logic_error` when made from another thread. `cancelTimer()` is
`noexcept`, so it prints a message and aborts instead. A suspension of a socket
operation or an offload from the wrong thread throws too. Before `run()` starts
and after it ends nothing is enforced: setup and teardown may use whichever
thread is doing them, and the thread start/join provides the ordering.
`Reactor::onLoopThread()` tells you whether the calling thread may use the
loop-thread-only members right now.

A `Socket` may be closed or destroyed from any thread: off the loop thread the
teardown (deregistering, closing the descriptor, waking pending operations
with `ECANCELED`) is handed to the loop with `post()`.

## Waking a blocked loop

`post()` pushes onto a mutex-guarded queue and writes an `eventfd` that is
registered in the loop's epoll set. A loop blocked in `epoll_wait` wakes, and
runs the posted callbacks after that iteration's I/O and timers.

The protocol that prevents a lost wakeup:

- `post()` enqueues first, then signals (at most one write per batch, tracked by
  a flag).
- The loop, on seeing the eventfd event, **reads it and clears the flag first,
  and only then drains the queue.** A `post()` that lands after the flag
  clears signals again, so it wakes the next wait; one that lands before is
  found by the drain.
- Any wait starts with a zero timeout if the queue is non-empty, so a task
  queued while the loop was running is never slept through.

`stop()` sets an atomic flag and signals the same way. A `stop()` made before
`run()` starts makes that `run()` return immediately; either way it is consumed
when `run()` returns. This is what lets `LoopGroup` stop loops that have not
begun running yet.

Tested by a round-trip test of 2,000 hand-offs between two threads, eight
threads posting 500 callbacks each, and a run of the whole suite under
ThreadSanitizer (checked, in this environment, to detect a deliberate race).

## Blocking work: `offload`

A blocking call in a handler freezes every connection on its loop for as long
as it blocks. Two tools:

**Find it.** `Reactor::setStallHandler(threshold, handler)` reports any
callback (I/O, timer, posted, deferred) that ran longer than `threshold`, with
its kind, descriptor and duration. The time is real time, regardless of the
replaceable timer clock. A coroutine that blocks after a `sleepFor` shows up
as a timer stall, because a timer resumed it.

**Move it.** `co_await offload(reactor, pool, fn)` runs `fn` on a
`ThreadPoolPro` pool and resumes the coroutine **on its own loop thread** with
the result (or rethrows the exception). The loop serves other work in the
meantime; a test shows 5+ timer ticks during a 150 ms blocking job where
blocking inline would show none.

```cpp
auto digest = co_await offload(reactor, pool, [data] { return slowHash(data); });
```

Rules for `offload`, in order of how easily they bite:

1. **Cancelling the awaiter does not stop the work.** If the coroutine is
   destroyed (a `withTimeout` fired, its Task was cancelled), the callable runs
   to completion on the pool and its result is dropped. It keeps occupying a
   pool thread until then. A blocking call cannot be interrupted from here.
2. **The callable must own everything it uses.** Capture by value or through
   `shared_ptr`. A reference into the coroutine's frame is dangling the
   moment the coroutine is cancelled, while the job is still using it.
   `tests/misuse/offload_dangling_capture.cpp` shows ASan catching exactly that.
3. **Shutdown order:** the reactors must outlive the work. Drain or shut down
   the pool before destroying loops (the tests declare the reactor first so the
   pool is destroyed first).
4. **Do not call `pool.waitIdle()` from a loop thread.** It helps drain the
   pool on the calling thread, so offloaded blocking work could run on your
   loop. (This was found while checking the misuse test: ASan attributed the
   job to the main thread, which was inside `waitIdle()`.)
5. A pool that is shutting down makes the `co_await` throw
   `std::runtime_error`; nothing is left pending.
6. If a completion cannot be posted because memory ran out, the process
   terminates: the coroutine could otherwise never be resumed.

Cost per call: a shared-state allocation, one pool submission, one `post()`
(a mutex and, if the loop was asleep, an `eventfd` write). Not for work that
takes microseconds.

## `LoopGroup` and `SO_REUSEPORT`

```cpp
LoopGroup group(4);
group.start(
    [&](Reactor& reactor, std::size_t index) { servers[index] = makeServer(reactor, port); },
    [&](Reactor&, std::size_t index) { servers[index].reset(); });
// ...
group.stop();
group.join();
```

- Each loop runs on its own thread. The **setup** hook runs on that thread
  before its loop starts running, and **teardown** runs on the same thread
  after it stops, so what an application creates is confined to its loop from
  the first instruction and destroyed on it.
- Every loop listens on the same address with `ListenOptions{.reusePort = true}`
  and the kernel spreads incoming connections across the listeners. With 64
  clients on 4 loops the test requires at least two loops to be used, and in
  every run observed all four.
- `start()` blocks until every setup hook has finished. If one throws, every
  loop is stopped, teardown still runs on every thread, and `start()` rethrows
  the first failure.
- If a callback throws out of a running loop, that loop stops, and so do the
  others; `join()` rethrows it. A handler that can fail should catch its own
  exceptions, because an exception ends its loop.
- With port 0, the first loop picks a port and the others must join it.
  `tests/custom/suite/integration/sharded_echo.cpp` shows the hand-off
  (`std::atomic::wait`). With a fixed port (as in `examples/sharded_echo`)
  there is nothing to coordinate.

`echo_sharded [port] [loops]` runs it. Under 100 concurrent 256 KiB clients on
4 loops it returned every byte intact, shut down cleanly on SIGINT, and
reported no stalls.

## What this does not do

- **No balancing beyond the kernel's.** `SO_REUSEPORT` hashes by connection, so
  connection counts are roughly even, but one loop can get the heavy
  connections, and a long-lived connection never moves. There is no
  migration and no work stealing between loops.
- **No loop-affine pool.** One pool serves every loop; results come back to the
  loop that asked.
- **No measured speedup.** The environment these phases were built and tested
  in has a single core, so this phase demonstrates correctness under real
  threads, not scaling. Phase 6's benchmark is where throughput against
  thread-per-connection gets measured, on real cores.
- `Reactor` timers and fairness budgets are per loop and independent.
