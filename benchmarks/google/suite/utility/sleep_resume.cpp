// Sleep Resume Benchmark Suite
// Measures the awaitable timer path end to end: a task suspends in
// sleepFor(), a fake clock passes the deadline, and the loop resumes
// it. This is the cost under every timeout and retry delay.
//
// Covers:
// - sleepFor(1 ms): suspend, advance, resume
// - sleepUntil() a deadline that has already passed (never suspends)

#include <benchmark/benchmark.h>

#include <support/framework.h>

using namespace EventLoop;
using namespace EventLoopBench;

namespace {

Task<void> nap(Reactor& reactor) {
    co_await sleepFor(reactor, std::chrono::milliseconds(1));
}

Task<void> overdue(Reactor& reactor) {
    co_await sleepUntil(reactor, reactor.now() - std::chrono::milliseconds(1));
}

} // namespace

// Measures one full sleep: suspend, arm timer, advance the clock, fire, resume.
static void sleep_resume_sleep_resume(benchmark::State& state) {
    FakeClock clock;
    Reactor reactor(clock.source());

    for (auto _ : state) {
        Task<void> task = nap(reactor);
        task.start();
        clock.advance(std::chrono::milliseconds(1));
        reactor.runOnce(0);
        benchmark::DoNotOptimize(task.done());
    }
}
BENCHMARK(sleep_resume_sleep_resume);

// Measures sleepUntil() on a deadline in the past: no suspension, no timer.
static void sleep_resume_sleep_overdue(benchmark::State& state) {
    FakeClock clock;
    Reactor reactor(clock.source());

    for (auto _ : state) {
        Task<void> task = overdue(reactor);
        task.start();
        benchmark::DoNotOptimize(task.done());
    }
}
BENCHMARK(sleep_resume_sleep_overdue);
