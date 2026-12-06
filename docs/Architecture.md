# Architecture

Three pictures: what one trip around the loop does, what happens to a socket
operation from `co_await` to resume, and which thread owns what. Each is drawn
from the source (`Reactor::runOnce`, `Socket.cpp`, `LoopGroup`); the written
rules behind them are in `Sockets.md`, `Timers.md` and `Threading.md`.

## One loop iteration

`Reactor::runOnce(timeout)` is the whole loop body; `run()` repeats it.

```mermaid
flowchart TD
    A["runOnce"] --> B{"deferred or posted work waiting?"}
    B -- yes --> C["wait time = 0"]
    B -- no --> D{"any timer armed?"}
    D -- yes --> E["wait until the earliest deadline, or the caller's limit if sooner"]
    D -- no --> F["wait for the caller's limit, or forever"]
    C --> G["epoll_wait"]
    E --> G
    F --> G
    G --> H["for each ready descriptor"]
    H --> I{"wake token?"}
    I -- yes --> J["clear the wake flag"]
    I -- no --> K{"registration still the same one? same descriptor and generation"}
    K -- no --> L["skip: the event is stale"]
    K -- yes --> M["run its callback"]
    J --> N["expired timers, in deadline order"]
    L --> N
    M --> N
    N --> O["callbacks posted from other threads"]
    O --> P["deferred callbacks queued before this point"]
    P --> Q["return the number of callbacks run"]
```

The order inside one iteration is deliberate and tested
(`regression/timeout_races.cpp`):

1. **I/O before timers.** A completion that lands in the same iteration as its
   time limit is handled first and can cancel the timer.
2. **Timers armed during the pass wait for the next pass.**
3. **Posted, then deferred.** Deferred work is only what was queued before
   this point, so a task that keeps re-deferring itself cannot starve I/O.
4. **Nothing is re-entrant.** `runOnce()` throws `std::logic_error` if called
   from inside its own dispatch.

A callback that blocks freezes everything on this loop for as long as it
blocks (`Pitfalls.md`, 1).

## An awaitable's life

What `co_await socket.read(buffer)` does. `write`, `writeAll` and `accept`
follow the same shape.

```mermaid
flowchart TD
    A["co_await socket.read"] --> B["try the system call now"]
    B --> C{"result"}
    C -- "data, EOF or error" --> D{"16 immediate completions in a row?"}
    D -- no --> E["resume at once, no suspension"]
    D -- yes --> F["suspend; retry through defer, after this batch of events"]
    C -- "EAGAIN" --> G["suspend and become the waiter for this direction"]
    G --> H{"another waiter in this direction?"}
    H -- yes --> I["throw std::logic_error"]
    H -- no --> J["arm the time limit, if within was used"]
    J --> K["wait"]
    K --> L{"what happens"}
    L -- "edge arrives" --> M["the callback runs the system call itself"]
    M --> N{"still would block?"}
    N -- yes --> K
    N -- no --> O["resume with the result"]
    L -- "limit passes" --> P["resume with ETIMEDOUT, socket stays usable"]
    L -- "socket closed or destroyed" --> Q["wake with ECANCELED, queued through defer"]
    L -- "the Task is destroyed" --> R["the operation's destructor deregisters and cancels its timer; nothing resumes"]
```

Why it is built this way:

- **The system call runs first**, so data that arrived earlier is found
  without waiting for an event. With one edge-triggered registration per
  socket, that is what makes a missed event impossible.
- **The dispatcher retries, not the coroutine.** A stale edge (data already
  consumed directly) is harmless: the retry finds nothing and the operation
  keeps waiting.
- **Every exit removes the hand-off.** Cancelling a task is destroying its
  frame, and the awaiter's destructor is what keeps a cancelled task from
  being resumed later (`Lifetimes.md`, rule 5).

## Thread layout

One reactor per thread. A reactor and everything created on it belongs to its
loop thread and never moves. Parallelism is several independent loops;
blocking work leaves a loop through a thread pool and comes back by `post()`.

```mermaid
flowchart LR
    subgraph main["main thread"]
        S["start, stop, clients"]
    end
    subgraph loops["LoopGroup: one thread per loop"]
        subgraph l0["loop 0"]
            R0["Reactor 0: sockets, timers, coroutines"]
            L0["listener on the shared port"]
        end
        subgraph l1["loop 1"]
            R1["Reactor 1: sockets, timers, coroutines"]
            L1["listener on the shared port"]
        end
    end
    subgraph pool["ThreadPoolPro threads"]
        W["blocking work"]
    end
    K["kernel: SO_REUSEPORT spreads incoming connections"]
    K --> L0
    K --> L1
    S -- "post, stop" --> R0
    S -- "post, stop" --> R1
    R0 -- "offload: detach" --> W
    R1 -- "offload: detach" --> W
    W -- "post: resume the coroutine on its own loop" --> R0
    W -- "post: resume the coroutine on its own loop" --> R1
```

- A connection is accepted by one loop and stays on it for its whole life.
  Nothing is shared between loops.
- `post()` and `stop()` are the only calls that are safe from any thread
  (`Threading.md` lists the rest). Closing or destroying a `Socket` from
  another thread is also safe: the teardown is handed to its loop with
  `post()`.
- Shutdown order: the loops must outlive the pool's work, and every socket
  must be destroyed before its reactor.
