# Test Suite

Custom framework: `CHK()` assertions, `RUN()` per case, `REGISTER_TEST_SUITE()` at file end. Suites live under `suite/<category>/`.

| Category | Focus |
|---|---|
| Unit | Individual functions or components in isolation (reactor, sockets, timers, timeouts, timer queues) |
| Integration | Echo servers on real sockets; one shared scenario set (`common/echoHarness.h`) holds the callback and coroutine servers to identical behaviour |
| Lifecycle | Ownership and destruction of Tasks and Sockets, including mid-suspend |
| Concurrency | Real threads: tasks resumed across threads, `post()`/`stop()`, `offload`, `LoopGroup`, cross-thread socket use (all run under ThreadSanitizer in CI) |
| Regression | Bugs that must stay fixed, and the randomized timeout/I-O/cancellation race test that checks every outcome against a model |

`unit/build.cpp` proves the library and its submodules compile and link.

Deliberate-misuse programs live in `tests/misuse/` and are built with `-DBUILD_MISUSE_TESTS=ON`; each must be caught by AddressSanitizer (see `docs/Lifetimes.md`).

**Naming gotcha.** `CHK`, `RUN` and friends update file-scope counters named `pass`, `fail`
and `total` at the point of use, so a local variable with one of those names is silently
clobbered by the next `CHK`. (This once made a correct comparison fail on every run.) Name
locals `acceptedTotal`, `passed`, and so on.
