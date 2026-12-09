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

#include <benchmark/benchmark.h>

#include <support/framework.h>

using namespace EventLoop;
using namespace EventLoopBench;

// Measures Reactor construction and destruction (epoll_create1, eventfd, close).
static void reactor_lifetime_construct_destroy(benchmark::State& state) {
    for (auto _ : state) {
        Reactor reactor;
        benchmark::DoNotOptimize(reactor.size());
    }
}
BENCHMARK(reactor_lifetime_construct_destroy);

// Measures adopting both ends of a socket pair into a reactor and destroying them.
static void reactor_lifetime_socket_pair(benchmark::State& state) {
    Reactor reactor;

    for (auto _ : state) {
        SocketPair pair = makeSocketPair(reactor);
        benchmark::DoNotOptimize(pair.a.fd());
    }
}
BENCHMARK(reactor_lifetime_socket_pair);

// Measures arming a far-future timer and cancelling it, as a read timeout does.
static void reactor_lifetime_timer_arm_cancel(benchmark::State& state) {
    Reactor reactor;

    for (auto _ : state) {
        const Reactor::TimerId id = reactor.after(std::chrono::seconds(30), [] {});
        benchmark::DoNotOptimize(reactor.cancelTimer(id));
    }
}
BENCHMARK(reactor_lifetime_timer_arm_cancel);
