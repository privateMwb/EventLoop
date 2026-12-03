// Reactor Access Benchmark Suite
// Measures the Reactor's read-only observers: the calls a handler makes
// to inspect the loop without changing it. All are expected to cost a
// few nanoseconds; a regression here would mean an observer picked up a
// lock or a syscall.
//
// Covers:
// - size() and timerCount() with nothing registered
// - contains() on a registered descriptor
// - now() through the default (steady) clock and through a fake clock
// - onLoopThread() (an atomic thread-id comparison)

#include <benchmark/benchmark.h>

#include <support/framework.h>

using namespace EventLoop;
using namespace EventLoopBench;

// Measures Reactor::size() on an empty reactor.
static void reactor_access_size(benchmark::State& state) {
    Reactor reactor;

    for (auto _ : state) {
        benchmark::DoNotOptimize(reactor.size());
    }
}
BENCHMARK(reactor_access_size);

// Measures Reactor::timerCount() with no timers armed.
static void reactor_access_timer_count(benchmark::State& state) {
    Reactor reactor;

    for (auto _ : state) {
        benchmark::DoNotOptimize(reactor.timerCount());
    }
}
BENCHMARK(reactor_access_timer_count);

// Measures Reactor::contains() on a registered descriptor.
static void reactor_access_contains(benchmark::State& state) {
    Reactor reactor;
    Pipe pipe = makePipe();
    reactor.add(pipe.readEnd.get(), Event::Readable, [](int, Event) {});

    for (auto _ : state) {
        benchmark::DoNotOptimize(reactor.contains(pipe.readEnd.get()));
    }
}
BENCHMARK(reactor_access_contains);

// Measures Reactor::now() through the default steady clock.
static void reactor_access_now_steady(benchmark::State& state) {
    Reactor reactor;

    for (auto _ : state) {
        benchmark::DoNotOptimize(reactor.now());
    }
}
BENCHMARK(reactor_access_now_steady);

// Measures Reactor::now() through a replaced clock.
static void reactor_access_now_fake(benchmark::State& state) {
    FakeClock clock;
    Reactor reactor(clock.source());

    for (auto _ : state) {
        benchmark::DoNotOptimize(reactor.now());
    }
}
BENCHMARK(reactor_access_now_fake);

// Measures Reactor::onLoopThread() outside a running loop.
static void reactor_access_on_loop_thread(benchmark::State& state) {
    Reactor reactor;

    for (auto _ : state) {
        benchmark::DoNotOptimize(reactor.onLoopThread());
    }
}
BENCHMARK(reactor_access_on_loop_thread);
