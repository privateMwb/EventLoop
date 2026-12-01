# EventLoop

> Placeholder name — see ROADMAP.md, open questions. Candidates: `EventLoop`, `ReactorPro`, `CoroLoop`.

Async I/O runtime for C++: an `epoll` reactor, coroutine `Task<T>` and awaitables, timers, and one loop per thread. Linux only.

**Status:** Phase 5 — `epoll` reactor, `Task<T>`, awaitable sockets, timers and cancellation, and now threads: a thread-safe `Reactor::post()`, `LoopGroup` (one loop per thread, `SO_REUSEPORT`), `offload()` onto a `ThreadPoolPro` pool, and a stall detector for handlers that block. Two echo servers, callback and coroutine, pass identical tests.

## Build

```sh
git submodule update --init   # or scripts/add_submodules.sh on a fresh repo
cmake -S . -B build
cmake --build build --parallel
./build/tests
./build/echo_coroutine 7000   # then: nc 127.0.0.1 7000 (echo_callback is the Phase 1 version)
./build/echo_sharded 7000 4   # the same server on 4 loops, one port
```

Requires GCC >= 12 or Clang >= 16, CMake >= 3.20, C++23.

See `ROADMAP.md` for the phase plan and `docs/Lifetimes.md` for the `Task` ownership and misuse rules, `docs/Sockets.md` for socket semantics, and `docs/Timers.md` for timers, timeouts, cancellation and the heap-vs-wheel decision, and `docs/Threading.md` for the thread model, `offload` and `LoopGroup`.
