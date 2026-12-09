# Custom Benchmark Suite

Benchmarks the library using the project's own lightweight framework
(`BENCH`, `BENCH_SOLO`, `BENCH_CUSTOM`) instead of a third-party
library. Most suites time one EventLoop operation on its own
(`BENCH_SOLO`); the three timer-queue suites compare the timing wheel
in `candidates/` against the binary heap the reactor uses (`BENCH`),
under the decision rule recorded in `docs/Timers.md`. Organized into
categories under `suite/` (see `suite/README.md`) — every suite
registers itself automatically at startup via `REGISTER_BENCH_SUITE()`,
no manual wiring needed when a new suite file is added.

Each case runs at 10K, 100K and 1M iterations.

## Building

Configure with benchmarks enabled and build:

```
cmake -S . -B build_benchmarks -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_BENCHMARKS=ON -DBUILD_REGRESSION=OFF
cmake --build build_benchmarks
```

This produces a `benchmarks` executable under `build_benchmarks/`.

## Usage

Run every registered suite, print each table, then export the results:

```
./build_benchmarks/benchmarks
```

List all suites, grouped by category as a tree — useful when you
don't remember a suite's id or exact file name:

```
./build_benchmarks/benchmarks list
```

```
Available bench suites

Access (1)
└─ [A1]  Reactor Access

Core (3)
├─ [C1]  Reactor Dispatch
├─ [C2]  Task Ops
└─ [C3]  Timer Next

Lifecycle (1)
└─ [L1]  Reactor Lifetime

Scaling (3)
├─ [S1]  Fd Scaling
├─ [S2]  Timer Churn
└─ [S3]  Timer Rolling

Utility (2)
├─ [U1]  Endpoint Parse
└─ [U2]  Sleep Resume

┌───────────────┐
│ Suites     10 │
│ Categories  5 │
└───────────────┘
```

Run every suite in one category, e.g. everything under `scaling`:

```
./build_benchmarks/benchmarks scaling
```

Run a single suite by its id, e.g. the first Scaling suite:

```
./build_benchmarks/benchmarks S1
```

Run a single suite by its file name instead of its id:

```
./build_benchmarks/benchmarks fd_scaling
```

Show the full command reference:

```
./build_benchmarks/benchmarks -h
./build_benchmarks/benchmarks --help
```

```
Usage:
  benchmarks               run every suite, print tables, export results
  benchmarks list          list all suites, grouped by category
  benchmarks <category>    run every suite in a category, e.g. scaling
  benchmarks <id>          run a single suite by id, e.g. S1
  benchmarks <name>        run a single suite by file name, e.g. fd_scaling
  benchmarks -h | --help   show this help message

Matching is case-insensitive.
```

Matching is case-insensitive. Category and file-name arguments are
matched against the same `list` output, so run `./build_benchmarks/benchmarks
list` first if you're not sure what's available.

Every run except `list` writes `benchmark_results.json` and
`benchmark_results.md` to `benchmarks/results/`, overwriting any
previous report. The regression tool reads the JSON to compare against
saved baselines.

Results depend heavily on the machine; compare ratios, and re-run on the
target hardware before drawing conclusions.
