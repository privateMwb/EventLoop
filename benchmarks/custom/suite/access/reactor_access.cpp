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

#include <support/framework.h>

using namespace EventLoop;
using namespace EventLoopBench;

// Measures Reactor::size() on an empty reactor.
static void bench_size() {
    Reactor reactor;

    auto expr = [&] { doNotOptimize(reactor.size()); };
    BENCH_SOLO("size", expr);
}

// Measures Reactor::timerCount() with no timers armed.
static void bench_timer_count() {
    Reactor reactor;

    auto expr = [&] { doNotOptimize(reactor.timerCount()); };
    BENCH_SOLO("timer count", expr);
}

// Measures Reactor::contains() on a registered descriptor.
static void bench_contains() {
    Reactor reactor;
    Pipe pipe = makePipe();
    reactor.add(pipe.readEnd.get(), Event::Readable, [](int, Event) {});

    auto expr = [&] { doNotOptimize(reactor.contains(pipe.readEnd.get())); };
    BENCH_SOLO("contains", expr);
}

// Measures Reactor::now() through the default steady clock.
static void bench_now_steady() {
    Reactor reactor;

    auto expr = [&] { doNotOptimize(reactor.now()); };
    BENCH_SOLO("now steady", expr);
}

// Measures Reactor::now() through a replaced clock.
static void bench_now_fake() {
    FakeClock clock;
    Reactor reactor(clock.source());

    auto expr = [&] { doNotOptimize(reactor.now()); };
    BENCH_SOLO("now fake", expr);
}

// Measures Reactor::onLoopThread() outside a running loop.
static void bench_on_loop_thread() {
    Reactor reactor;

    auto expr = [&] { doNotOptimize(reactor.onLoopThread()); };
    BENCH_SOLO("on loop thread", expr);
}

// Executes all reactor access benchmark cases.
static void run_benchmarks() {
    bench_size();
    bench_timer_count();
    bench_contains();
    bench_now_steady();
    bench_now_fake();
    bench_on_loop_thread();
}

REGISTER_BENCH_SUITE();
