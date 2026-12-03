# Google Test Suite

The same categories as `../custom/suite/` (see `../custom/suite/README.md`
for what each one covers), reimplemented with GoogleTest instead of the
custom framework. GoogleTest supplies its own registration (`TEST()`),
assertions (`EXPECT_*`/`ASSERT_*`) and runner; `support/` only holds the
shared test doubles (`Pipe`, `Gate`, `ManualClock`, `LoopThread`, the echo
scenarios).

## Building

```
cmake -S . -B build_tests -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON -DBUILD_EXAMPLES=OFF -DBUILD_BENCHMARKS=OFF -DBUILD_REGRESSION=OFF
cmake --build build_tests
```

This produces a `google_tests` executable under `build_tests/`, and
registers each `TEST()` as its own entry with CTest via
`gtest_discover_tests()`.

## Usage

Run every test in the executable:

```
./build_tests/google_tests
```

List all tests without running them — useful when you don't remember
a test's exact name:

```
./build_tests/google_tests --gtest_list_tests
```

Run every test in one suite by filtering on the `Suite.` prefix, e.g.
everything in `reactor_timers.cpp`:

```
./build_tests/google_tests --gtest_filter=ReactorTimersTest.*
```

Run a single test by its full `Suite.TestName`:

```
./build_tests/google_tests --gtest_filter=TimeoutTest.TieGoesToTask
```

The same suite filter also works through ctest, since each `TEST()`
is registered as its own entry via `gtest_discover_tests()`:

```
ctest --test-dir build_tests -R ReactorTimersTest --output-on-failure
```
