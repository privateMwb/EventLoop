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

#include <support/framework.h>

using namespace EventLoop;
using namespace EventLoopBench;

// Measures a pass with nothing ready: the epoll_wait syscall plus loop bookkeeping.
static void bench_run_once_idle() {
    Reactor reactor;

    auto expr = [&] { doNotOptimize(reactor.runOnce(0)); };
    BENCH_SOLO("run once idle", expr);
}

// Measures one readiness event: write a byte, then one pass that runs the callback.
static void bench_dispatch_event() {
    Reactor reactor;
    Pipe pipe = makePipe();
    reactor.add(pipe.readEnd.get(), Event::Readable, [](int fd, Event) { drain(fd); });

    auto expr = [&] {
        writeByte(pipe.writeEnd.get());
        doNotOptimize(reactor.runOnce(0));
    };
    BENCH_SOLO("dispatch event", expr);
}

// Measures defer() plus the pass that runs the deferred callback.
static void bench_dispatch_defer() {
    Reactor reactor;

    auto expr = [&] {
        reactor.defer([] {});
        doNotOptimize(reactor.runOnce(0));
    };
    BENCH_SOLO("dispatch defer", expr);
}

// Measures post() (mutex, queue, wakeup flag) plus the pass that runs it.
static void bench_dispatch_post() {
    Reactor reactor;

    auto expr = [&] {
        reactor.post([] {});
        doNotOptimize(reactor.runOnce(0));
    };
    BENCH_SOLO("dispatch post", expr);
}

// Measures arming a 1 ms timer and firing it by advancing a fake clock.
static void bench_dispatch_timer() {
    FakeClock clock;
    Reactor reactor(clock.source());

    auto expr = [&] {
        reactor.after(std::chrono::milliseconds(1), [] {});
        clock.advance(std::chrono::milliseconds(1));
        doNotOptimize(reactor.runOnce(0));
    };
    BENCH_SOLO("dispatch timer", expr);
}

// Executes all reactor dispatch benchmark cases.
static void run_benchmarks() {
    bench_run_once_idle();
    bench_dispatch_event();
    bench_dispatch_defer();
    bench_dispatch_post();
    bench_dispatch_timer();
}

REGISTER_BENCH_SUITE();
