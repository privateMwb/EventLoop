// Reactor Lifetime Benchmark Suite
// Measures building and tearing down the things a server creates per
// loop or per connection: the Reactor itself (epoll instance plus an
// eventfd), a registered socket pair, and a timer that is armed and
// then cancelled.
//
// Covers:
// - Reactor construct + destroy
// - socket pair: adopt both ends, then destroy
// - timer arm + cancel on a live reactor

#include <support/framework.h>

using namespace EventLoop;
using namespace EventLoopBench;

// Measures Reactor construction and destruction (epoll_create1, eventfd, close).
static void bench_construct_destroy() {
    auto expr = [&] {
        Reactor reactor;
        doNotOptimize(reactor.size());
    };
    BENCH_SOLO("construct destroy", expr);
}

// Measures adopting both ends of a socket pair into a reactor and destroying them.
static void bench_socket_pair() {
    Reactor reactor;

    auto expr = [&] {
        SocketPair pair = makeSocketPair(reactor);
        doNotOptimize(pair.a.fd());
    };
    BENCH_SOLO("socket pair", expr);
}

// Measures arming a far-future timer and cancelling it, as a read timeout does.
static void bench_timer_arm_cancel() {
    Reactor reactor;

    auto expr = [&] {
        const Reactor::TimerId id = reactor.after(std::chrono::seconds(30), [] {});
        doNotOptimize(reactor.cancelTimer(id));
    };
    BENCH_SOLO("timer arm cancel", expr);
}

// Executes all reactor lifetime benchmark cases.
static void run_benchmarks() {
    bench_construct_destroy();
    bench_socket_pair();
    bench_timer_arm_cancel();
}

REGISTER_BENCH_SUITE();
