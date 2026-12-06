<p align="center">
  <img src=".github/assets/banner.svg" alt="EventLoop" width="100%">
</p>

<p align="center">
  <img src="https://img.shields.io/github/v/release/privateMwb/EventLoop?style=for-the-badge&logo=github&color=38BDF8&labelColor=0B1220" alt="Version">
  <img src="https://img.shields.io/badge/License-MIT-F59E0B?style=for-the-badge&labelColor=0B1220" alt="License - MIT">
  <img src="https://img.shields.io/badge/C%2B%2B-23-818CF8?style=for-the-badge&labelColor=0B1220" alt="C++ - 23">
</p>

<p align="center">
  <img src=".github/assets/divider.svg" alt="" width="100%">
</p>

<p align="center"><sub><b>CI / CD</b></sub></p>
<p align="center">
  <a href="https://github.com/privateMwb/EventLoop/actions/workflows/build.yml">
    <img src="https://github.com/privateMwb/EventLoop/actions/workflows/build.yml/badge.svg" alt="Build and Test">
  </a>
  <a href="https://github.com/privateMwb/EventLoop/actions/workflows/benchmark.yml">
    <img src="https://github.com/privateMwb/EventLoop/actions/workflows/benchmark.yml/badge.svg" alt="Benchmarks">
  </a>
  <a href="https://github.com/privateMwb/EventLoop/actions/workflows/packaging.yml">
    <img src="https://github.com/privateMwb/EventLoop/actions/workflows/packaging.yml/badge.svg" alt="Packaging">
  </a>
  <a href="https://github.com/privateMwb/EventLoop/actions/workflows/release.yml">
    <img src="https://github.com/privateMwb/EventLoop/actions/workflows/release.yml/badge.svg" alt="Release">
  </a>
</p>

<p align="center"><sub><b>Code Quality &amp; Safety</b></sub></p>
<p align="center">
  <a href="https://github.com/privateMwb/EventLoop/actions/workflows/coverage.yml">
    <img src="https://github.com/privateMwb/EventLoop/actions/workflows/coverage.yml/badge.svg" alt="Coverage">
  </a>
  <a href="https://github.com/privateMwb/EventLoop/actions/workflows/sanitizers.yml">
    <img src="https://github.com/privateMwb/EventLoop/actions/workflows/sanitizers.yml/badge.svg" alt="Sanitizers">
  </a>
  <a href="https://github.com/privateMwb/EventLoop/actions/workflows/clang-tidy.yml">
    <img src="https://github.com/privateMwb/EventLoop/actions/workflows/clang-tidy.yml/badge.svg" alt="Clang Tidy">
  </a>
  <a href="https://github.com/privateMwb/EventLoop/actions/workflows/clang-format.yml">
    <img src="https://github.com/privateMwb/EventLoop/actions/workflows/clang-format.yml/badge.svg" alt="Clang Format">
  </a>
  <a href="https://github.com/privateMwb/EventLoop/actions/workflows/codeql.yml">
    <img src="https://github.com/privateMwb/EventLoop/actions/workflows/codeql.yml/badge.svg" alt="CodeQL">
  </a>
  <a href="https://github.com/privateMwb/EventLoop/actions/workflows/cflite_pr.yml">
    <img src="https://github.com/privateMwb/EventLoop/actions/workflows/cflite_pr.yml/badge.svg" alt="Fuzzing">
  </a>
</p>

<p align="center"><sub><b>Documentation</b></sub></p>
<p align="center">
  <a href="https://github.com/privateMwb/EventLoop/actions/workflows/docs.yml">
    <img src="https://github.com/privateMwb/EventLoop/actions/workflows/docs.yml/badge.svg" alt="Documentation">
  </a>
</p>

<p align="center">
  <img src=".github/assets/divider.svg" alt="" width="100%">
</p>

<p align="center"><sub><b>Platform &amp; Compiler Support</b></sub></p>
<p align="center">
  <img src="https://img.shields.io/badge/Linux-epoll-FCC624?style=flat&logo=linux&logoColor=black" alt="Linux - epoll">
  <img src="https://img.shields.io/badge/GCC-12%2B-B46F1B?style=flat&logo=gnu" alt="GCC - 12+">
  <img src="https://img.shields.io/badge/Clang-16%2B-045891?style=flat&logo=llvm" alt="Clang - 16+">
</p>

<p align="center">
  <img src=".github/assets/divider.svg" alt="" width="100%">
</p>

<p align="center">EventLoop is an async I/O runtime for C++23 on Linux: an <code>epoll</code> reactor, a lazy coroutine <code>Task&lt;T&gt;</code> with awaitable sockets, timers and cancellation, and one loop per thread. Handler code reads like blocking code &mdash; <code>auto n = co_await socket.read(buffer);</code> &mdash; while a handful of threads hold thousands of connections open. Built on this author's own thread-pool, function and allocator libraries.</p>

<br>

## 📑 Table of Contents

- [Features](#features)
- [Requirements](#requirements)
- [Dependencies](#dependencies)
- [Installation](#installation)
- [Quick Start](#quick-start)
- [Project Structure](#project-structure)
- [Development](#development)
- [Benchmarks](#benchmarks)
- [Fuzzing](#fuzzing)
- [Documentation](#documentation)
- [Contributing](#contributing)
- [Changelog](#changelog)
- [Security](#security)
- [License](#license)

<br>

## <a id="features"></a>✨ Features

- **`epoll` reactor** — `Reactor` wraps register / modify / remove, `runOnce()` / `run()` / `stop()`, and is safe against callbacks that remove their own or other descriptors, and against descriptor-number reuse within a batch.
- **Lazy coroutine tasks** — `Task<T>` is move-only, owns its frame, and uses symmetric transfer. `spawn()` starts a detached task, `syncWait()` runs one to completion from plain code, and `Task::cancel()` destroys a suspended task safely.
- **Awaitable sockets** — `Socket::read`, `write`, `writeAll`, `accept` and `connect`, with numeric IPv4/IPv6 `Endpoint`s. One edge-triggered registration per socket, a fairness budget so a busy socket cannot starve the loop, and `close()` waking pending operations with `ECANCELED`.
- **Timers, timeouts and cancellation** — `Reactor::at` / `after` / `cancelTimer` on an indexed binary heap with a replaceable clock; `sleepFor` / `sleepUntil`; `withTimeout()` and `TimeoutError`; per-operation `.within()` limits on socket reads, writes and accepts. The heap was chosen over a timing wheel by benchmark against a rule fixed in advance; the wheel is kept tested as a candidate.
- **Threads** — a thread-safe `Reactor::post()` and `stop()`, `LoopGroup` (one loop per thread, `SO_REUSEPORT` listeners, setup/teardown hooks, failure propagation), and `offload()` to run blocking work on a `ThreadPoolPro` pool and resume on the loop thread.
- **Stall detection** — `Reactor::setStallHandler()` reports any event, timer, posted or deferred callback that blocks its loop longer than a threshold.
- **Loop-thread checks** — outside `post()` and `stop()`, `Reactor` members are enforced loop-thread-only while the loop runs (`std::logic_error`), and misuse such as re-entering `runOnce()` is rejected instead of corrupting state.
- **Documented lifetimes** — [`docs/Lifetimes.md`](docs/Lifetimes.md) lists the `Task` ownership and misuse rules, and four ASan programs in `tests/misuse/` each perform one deliberate mistake and must be caught.

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="requirements"></a>📋 Requirements

- Linux (or Android/Termux): the reactor is `epoll`-based, and the build fails early on other systems
- GCC 12+ or Clang 16+ with C++23 coroutines
- CMake 3.20+
- Git submodules initialized — EventLoop consumes 3 of this author's libraries (see [Dependencies](#dependencies)) and needs their source present to build from source

GCC only guarantees symmetric transfer at `-O2` and above, so deep `co_await` chains should be built optimized.

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="dependencies"></a>🔗 Dependencies

EventLoop is built entirely on this author's own libraries, vendored as git submodules under `libs/internal/`:

| Library | Provides | Repository |
|---|---|---|
| ThreadPoolPro | `ThreadPool`, the pool that `offload()` runs blocking work on | [privateMwb/ThreadPoolPro](https://github.com/privateMwb/ThreadPoolPro) |
| FunctionPro | `MoveOnlyFunction<>`, carrying every reactor callback | [privateMwb/FunctionPro](https://github.com/privateMwb/FunctionPro) |
| PoolAllocator | `PoolPro::Pool`, the block allocator under the timer pool | [privateMwb/PoolAllocator](https://github.com/privateMwb/PoolAllocator) |

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="installation"></a>📦 Installation

**From source:**

```bash
git clone --recurse-submodules https://github.com/privateMwb/EventLoop.git
cd EventLoop
cmake -B build \
  -DBUILD_TESTS=OFF \
  -DBUILD_BENCHMARKS=OFF \
  -DBUILD_REGRESSION=OFF \
  -DBUILD_EXAMPLES=OFF
cmake --install build
```

Then, in your own `CMakeLists.txt`:

```cmake
find_package(EventLoop CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE EventLoop::EventLoop)
```

> vcpkg and Conan packages are set up (recipe in
> `packaging/recipes/eventloop/`, port in `packaging/vcpkg/ports/eventloop/`),
> but not yet published to the public registries. This section will be
> updated once they are.

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="quick-start"></a>🚀 Quick Start

A coroutine client that connects, writes and reads back with a deadline. The complete runnable versions live under [`examples/suite/`](examples/suite/), starting with [`quickstart/hello_reactor.cpp`](examples/suite/quickstart/hello_reactor.cpp):

```cpp
#include <EventLoop/EventLoop.h>

using namespace EventLoop;
using namespace std::chrono_literals;

Task<void> client(Reactor& reactor, std::uint16_t port) {
    Socket socket = co_await Socket::connect(reactor, Endpoint::loopback(port));

    const std::string_view message = "hello";
    co_await socket.writeAll(std::as_bytes(std::span(message)));

    std::array<std::byte, 64> buffer{};
    // Fails with ETIMEDOUT (std::system_error) if nothing arrives in 200 ms.
    const std::size_t n = co_await socket.read(buffer).within(200ms);
    // n == 0 means the peer closed the connection.
}

int main() {
    Reactor reactor;
    spawn(client(reactor, 7000));   // start it; nobody waits on a spawned task
    reactor.run();                  // the loop drives every suspended coroutine
}
```

A server accepts in a loop and starts one task per connection. To use every core, run one loop per thread:

```cpp
LoopGroup group(4);   // 0 = one loop per hardware thread
group.start([&](Reactor& reactor, std::size_t index) {
    // Runs on each loop's own thread: build this loop's listener here.
    // Listen with ListenOptions{.reusePort = true} so all loops share one port.
});
// ... later
group.stop();
group.join();
```

Blocking work never belongs on a loop. Run it on a pool and resume on the loop thread:

```cpp
auto answer = co_await offload(reactor, pool, [] { return slowComputation(); });
```

Failures from socket operations are thrown as `std::system_error` at the `co_await`; a time limit on a whole task is `co_await withTimeout(reactor, std::move(task), 2s)`, which throws `TimeoutError`.

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="project-structure"></a>🗂️ Project Structure

```
EventLoop/
├── include/
│   └── EventLoop/                  # Public headers (Reactor, Task, Socket, Timeout, ...)
│       └── detail/                 # Timer heap and pool (internal)
├── src/
│   └── EventLoop/                  # Compiled library sources
├── libs/
│   └── internal/                   # Submodules: ThreadPoolPro, FunctionPro, PoolAllocator
├── tests/
│   ├── custom/                     # Custom-framework suites (unit, integration, lifecycle,
│   │   ├── suite/                  #   concurrency, regression) and shared test doubles
│   │   └── support/
│   ├── google/                     # The same suites on GoogleTest
│   └── misuse/                     # Deliberate-misuse programs, caught by AddressSanitizer
├── benchmarks/
│   ├── custom/                     # Custom-framework suites (+ candidates/ the timing wheel)
│   ├── google/                     # The same categories on Google Benchmark
│   ├── baselines/                  # Saved snapshots the regression tool compares against
│   └── results/                    # Output of the latest local run
├── regression/                     # Compares a benchmark run against a baseline
│   ├── custom/
│   └── google/
├── examples/
│   ├── suite/                      # quickstart, patterns, integration, advanced, misuse
│   └── support/                    # Example runner and the echo servers
├── fuzz/                           # ClusterFuzzLite harnesses
├── packaging/                      # vcpkg port and Conan recipe, with smoke tests
├── docs/                           # Design notes, roadmap and the Doxygen configuration
├── cmake/                          # Package config template
├── scripts/                        # Maintenance scripts
└── .github/                        # Workflows, release notes and README assets
```

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="development"></a>🛠️ Development

The from-source install above builds the library only. To work on
EventLoop itself — running tests, benchmarks, or the regression tool —
build with everything enabled (the default):

```bash
cmake -B build
cmake --build build
```

**Run the test suites:**

```bash
ctest --test-dir build
./build/tests                       # custom framework: list, run by category or id
./build/google_tests                # GoogleTest
```

**Run the examples:**

```bash
./build/examples                    # every example; `list`, a category, an id or a name also work
```

**Run the deliberate-misuse programs** (AddressSanitizer must catch each one):

```bash
cmake -B build_misuse -DBUILD_MISUSE_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build_misuse
ctest --test-dir build_misuse -R Misuse
```

**Run benchmarks and check for regressions:**

```bash
./build/benchmarks
./build/regression                  # latest baseline vs. benchmarks/results/benchmark_results.json
./build/regression v1.0.0           # a specific baseline vs. current
./build/regression v1.0.0 v1.1.0    # two baselines against each other
```

`regression` picks the latest baseline by semantic version (`v1.10.0`
correctly outranks `v1.9.0`), not alphabetical filename order, and
auto-names its output (`regression_v1.0.0_vs_current.md`/`.json`, etc.).

See [packaging/README.md](packaging/README.md) for notes on verifying the vcpkg
port and Conan recipe locally, and [FUZZING.md](FUZZING.md) for running the
fuzz harnesses locally.

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="benchmarks"></a>📊 Benchmarks

Two groups of suites, each in the custom framework and in Google Benchmark:

- **Reactor and runtime costs** — a dispatched I/O event, a deferred or posted callback, a due timer, `Task` creation and `co_await` chains, a full `sleepFor` round trip, `Reactor` and socket-pair lifetime, `Endpoint` parsing, and how dispatch scales with the number of registered descriptors. These are absolute measurements: there is no standard-library equivalent to compare against.
- **Timer queue: heap vs. timing wheel** — the comparison that decided the reactor's timer structure, under a decision rule fixed before the first run. The outcome is recorded in [`docs/Timers.md`](docs/Timers.md).

No baseline snapshot is committed yet. Results depend heavily on the machine, so record `benchmarks/baselines/v1.0.0/` on the hardware you care about and compare ratios against it with `./build/regression`. See [`benchmarks/README.md`](benchmarks/README.md).

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="fuzzing"></a>🐛 Fuzzing

Two state machines and a parser are fuzzed via
[ClusterFuzzLite](https://google.github.io/clusterfuzzlite/), under
AddressSanitizer and UndefinedBehaviorSanitizer. A 5-minute pass runs on
every PR touching the library, the libraries under it, or the harnesses.

- `fuzz_endpoint` feeds arbitrary bytes to `Endpoint::ipv4()`, `ipv6()` and `fromSockaddr()` and checks that parsing either throws a documented exception or yields an endpoint that formats and re-parses to the same value.
- `fuzz_timer_queue` drives the timer heap and the timing wheel with the same fuzzer-chosen sequence of inserts, cancels, clock jumps and expiry passes, checks the heap against a simple model after every step, and checks that the wheel never fires a timer early.
- `fuzz_socket_ops` drives two connected sockets on a fake-clock `Reactor` with a fuzzer-chosen sequence of reads, writes, time limits, mid-suspend task destruction, closes and moves, and checks stream integrity, that time limits are neither early nor missed, that only documented errors occur, and that nothing stays registered at the end.

See [FUZZING.md](FUZZING.md) for running the harnesses locally and
reproducing a failing input.

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="documentation"></a>📖 Documentation

Full API reference, generated with Doxygen from `docs/Doxyfile`:

**https://privateMwb.github.io/EventLoop/**

Design notes live next to it: [`Lifetimes`](docs/Lifetimes.md) (`Task` ownership and misuse rules), [`Sockets`](docs/Sockets.md) (socket semantics), [`Timers`](docs/Timers.md) (timers, timeouts, cancellation, the heap-vs-wheel decision), [`Threading`](docs/Threading.md) (the thread model, `offload` and `LoopGroup`), and the [`ROADMAP`](docs/ROADMAP.md).

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="contributing"></a>🤝 Contributing

Issues and pull requests are welcome. Before submitting a PR:

- Run the test suites (`ctest --test-dir build`)
- If you're changing a hot path, run `./build/regression` and mention
  the results in your PR description
- If you're changing timers, `Reactor` or `Socket`, a quick local fuzz or
  sanitizer pass (see [FUZZING.md](FUZZING.md)) before pushing catches most
  lifetime and ordering regressions before CI does

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="changelog"></a>📝 Changelog

See the [Releases](https://github.com/privateMwb/EventLoop/releases)
page for version history and release notes, or
[CHANGELOG.md](CHANGELOG.md) in the repository.

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="security"></a>🔒 Security

Please don't report a suspected vulnerability in a public issue. Use
GitHub's private reporting instead — this repository's **Security** tab,
then **Report a vulnerability** — so it can be fixed before it's disclosed.

<div align="right"><a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a></div>

## <a id="license"></a>📄 License

MIT — see [LICENSE](LICENSE) for details.

<p align="center">
  <sub>Built with C++23</sub>
</p>

<p align="center">
  <a href="#-table-of-contents"><img src=".github/assets/back-to-top.svg" alt="Back to top" height="28"></a>
</p>
