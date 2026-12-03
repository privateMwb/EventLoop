# Fuzzing

EventLoop is fuzzed via [ClusterFuzzLite](https://google.github.io/clusterfuzzlite/),
running on every pull request that touches the library or the libraries
under it, plus a longer scheduled batch run every night.

## What's covered

EventLoop has two places where hostile or unexpected input reaches
correctness-critical code: the text and raw socket addresses `Endpoint`
parses, and the timer queues the `Reactor` depends on for every timeout.
There are two harnesses, one for each.

**`fuzz_endpoint.cpp`** feeds `Endpoint` arbitrary bytes. The fuzzer
picks one of `Endpoint::ipv4()`, `Endpoint::ipv6()` or
`Endpoint::fromSockaddr()` and supplies the address text, or a raw
`sockaddr` buffer with an arbitrary claimed length (including too short
and too long). Each call must either throw `std::invalid_argument`, the
documented rejection, or return an `Endpoint`; anything else is a bug. For
every `Endpoint` returned it also checks that:

- `family()` is `AF_INET` or `AF_INET6` and matches the entry point used.
- `toString()` is non-empty.
- `address()` and `port()` re-parse, through `ipv4()` or `ipv6()`, into an
  `Endpoint` with the same address, port and `toString()`.

**`fuzz_timer_queue.cpp`** fuzzes the timer queues. The fuzzer's bytes become
a stream of operations (arm a timer at some distance, cancel a pending one,
or advance the clock and run one pass) applied identically to the
`TimerHeap` the library uses and to the `TimerWheel` kept as a tested
candidate. A `std::map` is the model of what should be pending, and the
invariants are checked after every single operation, so a failing input
localizes to the exact call that broke one:

- `size()` equals the number of timers the model says are pending.
- `cancel()` of a pending timer succeeds, and cancelling the same handle
  again (a stale handle) fails.
- A pass fires exactly the timers that are due, and no others: never early,
  never missed.
- Timers due in one pass fire in deadline order, ties in insertion order
  (checked for the heap; the wheel is checked for the set that fires).
- `nextDeadline()` has a value exactly when something is pending, and is
  never later than the earliest pending deadline.

Arm distances span every level of the wheel and go well past the top one;
clock jumps range from one tick to far beyond any pending deadline.

Both run under AddressSanitizer and UndefinedBehaviorSanitizer, which
additionally catch out-of-range reads on a short `sockaddr`, use-after-free
in the timer pool, and arithmetic overflow in deadline math.

## What's deliberately NOT covered yet

- **The `Reactor`, `Socket` and `Task` themselves.** They need file
  descriptors, threads and coroutine frames, and their races are covered by
  the randomized timeout/I-O/cancellation test in `tests/` and by the
  sanitizer CI jobs (ASan, UBSan and TSan), not by byte-driven fuzzing.
- **Real clocks.** Time in the timer harness is only what the harness says
  it is.
- **Name resolution.** `Endpoint` accepts numeric addresses only.
- **Network input.** EventLoop moves bytes; it does not parse them, so
  protocol parsers built on top of it (an HTTP server, say) are the place to
  fuzz that.

## Running locally

```bash
git clone --recursive https://github.com/google/oss-fuzz.git
cd oss-fuzz
python infra/helper.py build_fuzzers --sanitizer address EventLoop /path/to/EventLoop
python infra/helper.py run_fuzzer EventLoop fuzz_timer_queue
```

Or, without OSS-Fuzz's tooling, directly with clang (EventLoop isn't
header-only, so every source file under `src/EventLoop/` is compiled in):

```bash
clang++ -std=c++23 -fsanitize=fuzzer,address \
  -Iinclude -Ibenchmarks/custom $(find libs -type d -name include -printf '-I%p ') \
  $(find src/EventLoop -name '*.cpp') \
  fuzz/fuzz_timer_queue.cpp \
  -o fuzz_timer_queue

./fuzz_timer_queue
```

Add `-fsanitize=fuzzer,undefined` instead to run under UBSan, and swap in
`fuzz/fuzz_endpoint.cpp` for the other harness. Initialize the submodules
first (`git submodule update --init`), or the `libs/` include directories
will be empty.

## Reproducing a crash

ClusterFuzzLite uploads the failing input as a workflow artifact when
a run fails. Download it, then:

```bash
./fuzz_timer_queue path/to/crash-<hash>
```

This replays that exact byte sequence through
`LLVMFuzzerTestOneInput()` once, deterministically; no sanitizer flags
needed beyond however the binary was already built. An invariant
violation shows up as an `abort()`; the stack trace points at the check
that failed, and bisecting the input (or running with `-minimize_crash=1`)
narrows it to the shortest sequence that does it.

## Adding a new harness

1. Add `fuzz/fuzz_<target>.cpp` with an `extern "C" int
   LLVMFuzzerTestOneInput(const uint8_t*, size_t)` entry point.
2. That's it: `.clusterfuzzlite/build.sh` links every `fuzz/fuzz_*.cpp`
   against the library objects, and `cflite_pr.yml`/`cflite_batch.yml`
   build and run every binary it produces in `$OUT`.
