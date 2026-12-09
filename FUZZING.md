# Fuzzing

EventLoop is fuzzed via [ClusterFuzzLite](https://google.github.io/clusterfuzzlite/),
running on every pull request that touches the library or the libraries
under it, plus a longer scheduled batch run every night.

## What's covered

EventLoop has three places where hostile or unexpected input reaches
correctness-critical code: the text and raw socket addresses `Endpoint`
parses, the timer queues the `Reactor` depends on for every timeout, and
the socket layer's handling of operations that complete, time out, are
cancelled or are abandoned in every order. There are three harnesses, one
for each.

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

**`fuzz_socket_ops.cpp`** fuzzes the socket layer. The fuzzer's bytes become
a stream of operations on two connected sockets (a `socketpair`) sharing one
`Reactor` that runs on a fake clock: start a read, a few partial writes or a
large `writeAll` (some with a time limit, `.within()`), destroy a task while
it is suspended, close or half-close either socket, move a socket with
operations pending on it, advance the clock, run the loop. A second waiter in
one direction is started on purpose. After every operation it checks that:

- Every byte a reader receives equals the byte at that position in the
  stream: nothing lost, duplicated, reordered or corrupted. (Not checked
  once a writer was cancelled mid-write, or two writers overlapped, because
  the stream's byte positions are then no longer known; the count of bytes
  received is still bounded by what was ever offered.)
- A time limit never fires early: an operation that failed with `ETIMEDOUT`
  had been suspended for at least its limit on the fake clock.
- A time limit is never missed: no operation is still pending after its
  limit has passed and the loop has run a pass.
- The only failures are the documented ones: `ETIMEDOUT`, `ECANCELED`,
  `EPIPE`/`ECONNRESET`, `EBADF` (the socket was already closed), and
  `std::logic_error` for rejected misuse.
- Once every task is destroyed and both sockets are closed, the `Reactor`
  holds no registrations and no timers: every awaitable deregistered itself.

When an invariant fails, the harness prints which one, the operation involved
(for a missed time limit: read or write, which socket, the limit and how long
it had been pending) and the **whole input as hex**. CI logs do not keep the
crash file, so the log line is enough to reproduce it:

```sh
echo '<the hex from the log>' | xxd -r -p > crash.bin
./fuzz_socket_ops crash.bin
```

The batch and PR fuzzing workflows also upload `out/artifacts` as a
`fuzz-crashes-<sanitizer>` artifact when the run fails.

Inputs under `fuzz/corpus/<harness>/` are zipped into each harness's seed
corpus by `.clusterfuzzlite/build.sh`, so every run starts from them and they
act as regression tests. `fuzz/corpus/fuzz_socket_ops/multichunk-write-limit.bin`
is the input from the first real CI failure of this harness, which turned out
to be a harness mistake (a multi-chunk write's later chunks have their own
time limits, so the limit must be counted from each chunk's start).

As with the other harnesses, it was checked that the harness can fail: with
`Reactor::cancelTimer()` temporarily turned into a no-op, it aborts within
seconds.

All three run under AddressSanitizer and UndefinedBehaviorSanitizer, which
additionally catch out-of-range reads on a short `sockaddr`, use-after-free
in the timer pool, and arithmetic overflow in deadline math.

## What's deliberately NOT covered yet

- **Threads.** `fuzz_socket_ops` is single-threaded, so it exercises the
  lifetime and ordering rules but not races. Cross-thread behaviour
  (`post()`, `offload()`, `LoopGroup`, closing a socket from another thread)
  is covered by the randomized timeout/I-O/cancellation test in `tests/` and
  by the sanitizer CI jobs (ASan, UBSan and TSan), not by byte-driven
  fuzzing.
- **`connect()`, `accept()` and TCP.** The harness uses a `socketpair`, so
  there is no handshake, no listening socket and no network.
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
`fuzz/fuzz_endpoint.cpp` or `fuzz/fuzz_socket_ops.cpp` for the other
harnesses. Initialize the submodules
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
