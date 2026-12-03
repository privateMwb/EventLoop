// Reactor Dispatch Benchmark Suite
// Measures one pass of the loop (runOnce) for each kind of work it
// dispatches: an I/O readiness event, a deferred callback, a posted
// callback and a due timer. This is the per-event cost every server
// built on the Reactor pays.
//
// Covers:
// - idle pass: nothing ready (one epoll_wait with a zero timeout)
// - event pass: a pipe becomes readable and its callback drains it
// - deferred pass: defer() then dispatch
// - posted pass: post() then dispatch
// - timer pass: arm a 1 ms timer, advance a fake clock, fire it

#include <benchmark/benchmark.h>

#include <support/framework.h>

using namespace EventLoop;
using namespace EventLoopBench;

// Measures a pass with nothing ready: the epoll_wait syscall plus loop bookkeeping.
static void reactor_dispatch_run_once_idle(benchmark::State& state) {
    Reactor reactor;

    for (auto _ : state) {
        benchmark::DoNotOptimize(reactor.runOnce(0));
    }
}
BENCHMARK(reactor_dispatch_run_once_idle);

// Measures one readiness event: write a byte, then one pass that runs the callback.
static void reactor_dispatch_dispatch_event(benchmark::State& state) {
    Reactor reactor;
    Pipe pipe = makePipe();
    reactor.add(pipe.readEnd.get(), Event::Readable, [](int fd, Event) { drain(fd); });

    for (auto _ : state) {
        writeByte(pipe.writeEnd.get());
        benchmark::DoNotOptimize(reactor.runOnce(0));
    }
}
BENCHMARK(reactor_dispatch_dispatch_event);

// Measures defer() plus the pass that runs the deferred callback.
static void reactor_dispatch_dispatch_defer(benchmark::State& state) {
    Reactor reactor;

    for (auto _ : state) {
        reactor.defer([] {});
        benchmark::DoNotOptimize(reactor.runOnce(0));
    }
}
BENCHMARK(reactor_dispatch_dispatch_defer);

// Measures post() (mutex, queue, wakeup flag) plus the pass that runs it.
static void reactor_dispatch_dispatch_post(benchmark::State& state) {
    Reactor reactor;

    for (auto _ : state) {
        reactor.post([] {});
        benchmark::DoNotOptimize(reactor.runOnce(0));
    }
}
BENCHMARK(reactor_dispatch_dispatch_post);

// Measures arming a 1 ms timer and firing it by advancing a fake clock.
static void reactor_dispatch_dispatch_timer(benchmark::State& state) {
    FakeClock clock;
    Reactor reactor(clock.source());

    for (auto _ : state) {
        reactor.after(std::chrono::milliseconds(1), [] {});
        clock.advance(std::chrono::milliseconds(1));
        benchmark::DoNotOptimize(reactor.runOnce(0));
    }
}
BENCHMARK(reactor_dispatch_dispatch_timer);
