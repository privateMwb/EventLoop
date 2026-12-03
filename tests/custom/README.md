# Custom Test Suite

Tests the library using the project's own lightweight framework
(`RUN`, `CHK`, `CHK_THROWS`) instead of a third-party library.
Organized into categories under `suite/` (see `suite/README.md` for
what each category covers). Every suite registers itself automatically
at startup via `REGISTER_TEST_SUITE()` -- no manual wiring needed when
a new suite file is added.

## Building

Configure with tests enabled and build:

```
cmake -S . -B build_tests -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON -DBUILD_EXAMPLES=OFF -DBUILD_BENCHMARKS=OFF -DBUILD_REGRESSION=OFF
cmake --build build_tests
```

This produces a `tests` executable under `build_tests/`.

## Usage

Run every registered suite, then print the overall stats:

```
./build_tests/tests
```

List all suites, grouped by category as a tree -- useful when you
don't remember a suite's id or exact file name:

```
./build_tests/tests list
```

```
Available test suites

Concurrency (5)
├─ [C1 ]  Cross Thread
├─ [C2 ]  Loop Group
├─ [C3 ]  Offload
├─ [C4 ]  Reactor Post
└─ [C5 ]  Socket Threads

Integration (3)
├─ [I1 ]  Coro Echo Server
├─ [I2 ]  Echo Server
└─ [I3 ]  Sharded Echo

Lifecycle (2)
├─ [L1 ]  Socket Lifetime
└─ [L2 ]  Task Lifetime

Regression (2)
├─ [R1 ]  Stale Events
└─ [R2 ]  Timeout Races

Unit (15)
├─ [U1 ]  Build
├─ [U2 ]  Endpoint
├─ [U3 ]  Reactor
├─ [U4 ]  Reactor Affinity
├─ [U5 ]  Reactor Defer
├─ [U6 ]  Reactor Timers
├─ [U7 ]  Sleep
├─ [U8 ]  Socket
├─ [U9 ]  Socket Timeouts
├─ [U10]  Stall
├─ [U11]  Start
├─ [U12]  Task
├─ [U13]  Timeout
├─ [U14]  Timer Queues
└─ [U15]  Unique Fd

┌──────────────────┐
│  Suites:     27  │
│  Categories:  5  │
└──────────────────┘
```

Run every suite in one category, e.g. everything under `unit`:

```
./build_tests/tests unit
```

Run a single suite by its id, e.g. the first Unit suite:

```
./build_tests/tests U1
```

Run a single suite by its file name instead of its id:

```
./build_tests/tests reactor_timers
```

Show the full command reference:

```
./build_tests/tests -h
./build_tests/tests --help
```

```
Usage:
  tests               run every suite and print stats
  tests list          list all suites, grouped by category
  tests <category>    run every suite in a category, e.g. unit
  tests <id>          run a single suite by id, e.g. U1
  tests <name>        run a single suite by file name, e.g. basic_behavior
  tests -h | --help   show this help message

Matching is case-insensitive.
```

The build also registers a `ctest` target, so `ctest --test-dir
build_tests` runs the same executable and reports pass/fail through
CTest instead.

## Misuse programs

Deliberate-misuse programs live in `tests/misuse/` and are built with
`-DBUILD_MISUSE_TESTS=ON`; each must be caught by AddressSanitizer (see
`docs/Lifetimes.md`).

## Naming gotcha

`CHK`, `RUN` and friends update file-scope counters named `pass`, `fail`
and `total` at the point of use, so a local variable with one of those
names is silently clobbered by the next `CHK`. (This once made a correct
comparison fail on every run.) Name locals `acceptedTotal`, `passed`,
and so on.
