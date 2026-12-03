// Descriptor Scaling Benchmark Suite
// Measures how one dispatched event scales with the number of idle
// descriptors registered alongside it. epoll readiness lists are
// proportional to ready descriptors, not registered ones, so the cost
// should stay flat; the registration table is a hash map, so should
// lookups.
//
// Covers:
// - one readable pipe among 1, 10 and 100 registered pipes

#include <support/framework.h>

// clang-format off
#include <vector>  // std::vector — the idle pipes
// clang-format on

using namespace EventLoop;
using namespace EventLoopBench;

namespace {

// A Reactor with `idle` registered-but-quiet pipes and one active pipe.
struct Rig {
    explicit Rig(std::size_t idle) {
        for (std::size_t i = 0; i < idle; ++i) {
            idlePipes.push_back(makePipe());
            reactor.add(idlePipes.back().readEnd.get(), Event::Readable, [](int, Event) {});
        }
        reactor.add(active.readEnd.get(), Event::Readable, [](int fd, Event) { drain(fd); });
    }

    Reactor reactor;
    Pipe active = makePipe();
    std::vector<Pipe> idlePipes;
};

} // namespace

// Measures one event with 1 registered descriptor.
static void bench_dispatch_1() {
    Rig rig(0);

    auto expr = [&] {
        writeByte(rig.active.writeEnd.get());
        doNotOptimize(rig.reactor.runOnce(0));
    };
    BENCH_SOLO("dispatch 1 fd", expr);
}

// Measures one event among 10 registered descriptors.
static void bench_dispatch_10() {
    Rig rig(9);

    auto expr = [&] {
        writeByte(rig.active.writeEnd.get());
        doNotOptimize(rig.reactor.runOnce(0));
    };
    BENCH_SOLO("dispatch 10 fds", expr);
}

// Measures one event among 100 registered descriptors.
static void bench_dispatch_100() {
    Rig rig(99);

    auto expr = [&] {
        writeByte(rig.active.writeEnd.get());
        doNotOptimize(rig.reactor.runOnce(0));
    };
    BENCH_SOLO("dispatch 100 fds", expr);
}

// Executes all fd scaling benchmark cases.
static void run_benchmarks() {
    bench_dispatch_1();
    bench_dispatch_10();
    bench_dispatch_100();
}

REGISTER_BENCH_SUITE();
