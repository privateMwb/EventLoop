# Benchmark Suite

The Google Benchmark suite under `benchmarks/google/suite/` has the same categories and files as `benchmarks/custom/suite/` (see `../../custom/suite/README.md`). Each custom `BENCH_SOLO` is one `BENCHMARK()` here. The timer-queue comparisons become two benchmarks per case, `*_wheel_<n>` and `*_heap_<n>`, at 1K / 10K / 100K timers.

| Category | Focus |
|---|---|
| [Access](#access) | Read-only observers on the `Reactor`: the calls a handler makes to inspect the loop without changing it. |
| [Core](#core) | The hot paths: dispatching an event, a deferred or posted callback and a due timer; creating and awaiting tasks; and the timer queue's `nextDeadline()`. |
| [Lifecycle](#lifecycle) | Construction and teardown of `Reactor`, socket pairs and armed timers. |
| [Scaling](#scaling) | Per-operation cost as the number of live timers or registered descriptors grows. |
| [Utility](#utility) | `Endpoint` parsing and formatting, and the end-to-end `sleepFor` path. |

Two kinds of benchmark live here. Most are **absolute measurements** of one `EventLoop` operation: there is no standard-library equivalent to pair them with, so each is timed alone (`BENCH_SOLO`). The three timer-queue suites (`timer_next`, `timer_churn`, `timer_rolling`) are **comparisons** of the timing wheel (the candidate, in `benchmarks/custom/candidates/`) against the binary heap the reactor uses; the decision rule and outcome are in `docs/Timers.md`.

Everything runs against local descriptors (pipes and socket pairs) and a fake clock: no real network and no sleeping, so each number is EventLoop's own cost. See [Conventions](#conventions).

---

## Access

Read-only observers on the `Reactor`: the calls a handler makes to inspect the loop without changing it.

### Benchmarks

| File | What it covers |
|---|---|
| `reactor_access.cpp` | Reactor Access Benchmark Suite — size() and timerCount() with nothing registered; contains() on a registered descriptor; now() through the default (steady) clock and through a fake clock; and 1 more |

---

## Core

The hot paths: dispatching an event, a deferred or posted callback and a due timer; creating and awaiting tasks; and the timer queue's `nextDeadline()`.

### Benchmarks

| File | What it covers |
|---|---|
| `reactor_dispatch.cpp` | Reactor Dispatch Benchmark Suite — idle pass: nothing ready (one epoll_wait with a zero timeout); event pass: a pipe becomes readable and its callback drains it; deferred pass: defer() then dispatch; and 2 more |
| `task_ops.cpp` | Task Operations Benchmark Suite — a task that returns immediately: create, start, read result; a parent awaiting a child that returns immediately; a three-deep await chain |
| `timer_next.cpp` | EventLoop Timer Next-Deadline Benchmark Suite — nextDeadline() with 10K and 100K timers pending |

---

## Lifecycle

Construction and teardown of `Reactor`, socket pairs and armed timers.

### Benchmarks

| File | What it covers |
|---|---|
| `reactor_lifetime.cpp` | Reactor Lifetime Benchmark Suite — Reactor construct + destroy; socket pair: adopt both ends, then destroy; timer arm + cancel on a live reactor |

---

## Scaling

Per-operation cost as the number of live timers or registered descriptors grows.

### Benchmarks

| File | What it covers |
|---|---|
| `fd_scaling.cpp` | Descriptor Scaling Benchmark Suite — one readable pipe among 1, 10 and 100 registered pipes |
| `timer_churn.cpp` | EventLoop Timer Churn Benchmark Suite — Insert + cancel at 1K, 10K and 100K live timers |
| `timer_rolling.cpp` | EventLoop Timer Rolling Benchmark Suite — Insert + advance + expire at ~1K, ~10K and ~100K live timers |

---

## Utility

`Endpoint` parsing and formatting, and the end-to-end `sleepFor` path.

### Benchmarks

| File | What it covers |
|---|---|
| `endpoint_parse.cpp` | Endpoint Benchmark Suite — ipv4() and ipv6() parsing; loopback() construction; toString() formatting |
| `sleep_resume.cpp` | Sleep Resume Benchmark Suite — sleepFor(1 ms): suspend, advance, resume; sleepUntil() a deadline that has already passed (never suspends) |

---

## Conventions

- **Fixtures** are in `support/reference.h`: `FakeClock` (time moves only when the benchmark advances it), `Pipe` / `makePipe()`, and `SocketPair` / `makeSocketPair()`.
- **Results depend on the machine.** Compare ratios, and re-run on the target hardware before drawing conclusions.
- **Syscall-bound benchmarks** (`run_once_idle`, `dispatch_event`, the lifetime suites) are dominated by the kernel, not by EventLoop, and vary most between machines.
- **Reading the table.** The custom framework prints the same column for solo and comparison benchmarks; for a solo benchmark it is the measurement itself, not a comparison against a reference.
