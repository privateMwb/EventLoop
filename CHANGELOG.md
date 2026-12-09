# Changelog

All notable changes to EventLoop are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- **`fuzz_socket_ops`**: a fuzzer for the socket layer. Operation sequences
  (reads, partial writes, `writeAll`, time limits, destroying a task
  mid-suspend, close, half-close, moving a socket, clock jumps) on two
  connected sockets under a fake-clock `Reactor`, checking stream integrity,
  that limits are neither early nor missed, that only documented errors occur,
  and that nothing stays registered. See `FUZZING.md`.
- `docs/Pitfalls.md` and `docs/Architecture.md` (diagrams).

### Fixed
- The vcpkg smoke test's `vcpkg-configuration.json` listed overlay ports from
  `VectorPro` and `HashMapPro`, which this repository does not have, so the
  Packaging / vcpkg job failed before building anything. It now lists only this
  repository's own port (`../vcpkg/ports`), which vendors its libraries itself.
- `fuzz_socket_ops` counted a multi-chunk write's time limit from the task's first
  start, although every chunk is its own `write()` with its own limit. Found by
  the first batch run on GitHub; the library behaved correctly. The failing
  input is kept as a regression seed in `fuzz/corpus/`.
- `fuzz_socket_ops` reports the violated invariant, the operation and the full
  input as hex when it fails, and the fuzzing workflows upload the crash
  directory as an artifact on failure (the crash file was previously lost).
- `.clusterfuzzlite/build.sh` selected sources with `-path '*/src/*'`, which
  never matches `src/EventLoop/`, and also swept in the submodules' packaging
  smoke tests (each with its own `main()`). The fuzzers could not link; they
  now build from the same source set as `CMakeLists.txt`.
- Documentation referred to test files by their old camelCase names
  (`staleResume.cpp` and others); corrected to the snake_case files that exist.

### Changed
- `docs/ROADMAP.md`: C++23, a status table, and the compiler-baseline answer.
- `docs/Lifetimes.md`: the Clang symmetric-transfer claim is now verified for
  Clang 18.1.

## [1.0.0] - 2026-12-03

First stable release. It collects the work done in phases 0 to 6 of the
[roadmap](docs/ROADMAP.md).

### Added
- **Reactor (phase 1).** `Reactor`, an `epoll` wrapper with add / modify /
  remove, `runOnce()` / `run()` / `stop()`, `Event` flags, `UniqueFd` and
  `setNonBlocking`. Level-triggered by default, `Event::Edge` opt-in. Dispatch
  is safe against callbacks that remove their own or other descriptors, and
  against descriptor-number reuse within a batch.
- **Tasks (phase 2).** `Task<T>`: lazy, move-only, owns its frame, symmetric
  transfer. `spawn()`, `syncWait()`, `Task::start()` / `result()`. Lifetime
  rules in `docs/Lifetimes.md`, enforced by ASan misuse programs
  (`-DBUILD_MISUSE_TESTS=ON`) for a dangling view, a destroyed lambda closure,
  a stale resume and an offload with a dangling capture.
- **Sockets (phase 3).** `Socket` with awaitable `read`, `write`, `writeAll`,
  `accept` and `Socket::connect`, plus `Endpoint` (numeric IPv4/IPv6). One
  edge-triggered registration per socket; each operation tries its syscall first
  and the dispatcher retries it on readiness, so stale events are harmless. A
  per-socket fairness budget yields through `Reactor::defer()`. See
  `docs/Sockets.md`.
- **Timers (phase 4).** `Reactor::at()` / `after()` / `cancelTimer()` with a
  replaceable clock, on an indexed binary heap; `sleepFor()` / `sleepUntil()`;
  `withTimeout()` and `TimeoutError`; `Task::cancel()`; per-operation
  `.within()` limits on socket reads, writes and accepts. The heap was chosen
  over a timing wheel by benchmark against a rule fixed in advance; the wheel is
  kept tested as a candidate. See `docs/Timers.md`.
- **Threads (phase 5).** `Reactor::post()` and `stop()` are thread-safe (an
  `eventfd` wakeup with a clear-flag-before-drain protocol).
  `Reactor::onLoopThread()`. `Reactor::setStallHandler()` reports callbacks that
  block a loop. `offload(reactor, pool, fn)` runs blocking work on a
  `ThreadPoolPro` pool and resumes on the loop thread. `LoopGroup` runs N loops
  on N threads with per-thread setup/teardown hooks and failure propagation.
  `ListenOptions` (`reusePort`) for `Socket::listen`. See `docs/Threading.md`.
- **FalconHTTP groundwork (phase 6, partial).** `Socket::release()` hands a
  socket's descriptor back from its loop, used by FalconHTTP's streaming
  handoff. The backend itself lives in FalconHTTP.
- **Test suites.** The custom-framework suites (unit, integration, lifecycle,
  concurrency, regression) are now mirrored by 217 GoogleTest tests under
  `tests/google/`, registered with CTest.
- **Examples.** A runnable examples suite under `examples/suite/` (quickstart,
  patterns, integration, advanced, misuse) with a shared runner.
- **Benchmarks.** Suites for reactor access, dispatch, tasks, reactor and
  socket lifetime, descriptor scaling, `Endpoint` and sleep resume, alongside
  the timer-queue comparison, in both the custom framework and Google
  Benchmark.
- **Regression tool.** `regression/`, which compares a benchmark run against a
  saved baseline (`BUILD_REGRESSION`).
- **Fuzzing.** ClusterFuzzLite harnesses for `Endpoint` parsing and the timer
  queues, with PR and nightly workflows (see `FUZZING.md`).
- **Packaging.** A Conan recipe and a vcpkg port with consumer smoke tests,
  and a script that pins version and hashes on each tag.
- **Documentation.** Doxygen configuration and a Pages workflow, and workflows
  for coverage, benchmarks, packaging and releases.

### Changed
- Closing a `Socket` now wakes pending operations with `ECANCELED` (previously
  they were abandoned).
- `accept()` backs off with a timer on descriptor exhaustion (previously it
  waited for the next connection).
- `Reactor::runOnce()` rejects re-entry with `std::logic_error`.
- Outside `post()` and `stop()`, `Reactor` members are enforced
  loop-thread-only while the loop runs (`std::logic_error`, or abort from the
  `noexcept` `cancelTimer()`).
- Closing or destroying a `Socket` from another thread is handed to its loop.
- Test, benchmark and misuse source files use snake_case names, and the shared
  test helpers moved from `tests/common/` into `tests/custom/support/`.
- `BUILD_BENCHMARKS` now defaults to `ON`, matching the other options.
- The runnable echo servers are now self-terminating demos in the examples
  suite instead of standalone programs.

### Fixed
- The installed CMake package config now calls `find_dependency(Threads)`.
  Without it, `find_package(EventLoop)` failed in any consumer that had not
  already found Threads.
- The install step now installs the submodules' headers, which EventLoop's
  public headers include.

### Known limits
- GCC only guarantees symmetric transfer at `-O2` and above, so deep `co_await`
  chains must be built optimized.
- The phase 6 benchmark against the FalconHTTP backend was not run.
- vcpkg and Conan packages are not yet published to the public registries.

[Unreleased]: https://github.com/privateMwb/EventLoop/compare/v1.0.0...HEAD
[1.0.0]: https://github.com/privateMwb/EventLoop/releases/tag/v1.0.0
