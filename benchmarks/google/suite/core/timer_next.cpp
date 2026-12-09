// EventLoop Timer Next-Deadline Benchmark Suite
// The reactor asks the timer queue for its next deadline before every wait,
// so this call is on the hot path of every loop iteration. The heap answers
// from its root; the wheel scans occupancy bitmasks. Checks the wheel's
// answer stays cheap enough not to matter.
//
// Part of the wheel-vs-heap decision (rule in timer_churn.cpp).
//
// Covers:
// - nextDeadline() with 10K and 100K timers pending

#include <benchmark/benchmark.h>

#include <support/framework.h>

// clang-format off
#include <cstdint>  // std::uint64_t — sink for results
#include <random>   // std::mt19937_64 — deadlines
// clang-format on

using namespace EventLoop::detail;

namespace {

using ms = std::chrono::milliseconds;

volatile std::int64_t gSink = 0; ///< Keeps results alive so the call is not optimised away.

/// Fills a queue with `count` timers up to 30 s out.
template <typename Queue> void fill(Queue& queue, TimerClock::time_point now, std::size_t count) {
    std::mt19937_64 random(3);
    for (std::size_t i = 0; i < count; ++i) {
        (void)queue.insert(
            now + ms(1000 + static_cast<std::int64_t>(random() % 29000)), [] {}, now);
    }
}

} // namespace

// Measures nextDeadline() on the wheel with 10000 timers pending.
static void timer_next_wheel_10000(benchmark::State& state) {
    const auto base = TimerClock::now();
    TimerWheel wheel(base);
    fill(wheel, base, 10000);

    for (auto _ : state) {
        gSink = wheel.nextDeadline()->time_since_epoch().count();
    }
}
BENCHMARK(timer_next_wheel_10000);

// Measures nextDeadline() on the wheel with 100000 timers pending.
static void timer_next_wheel_100000(benchmark::State& state) {
    const auto base = TimerClock::now();
    TimerWheel wheel(base);
    fill(wheel, base, 100000);

    for (auto _ : state) {
        gSink = wheel.nextDeadline()->time_since_epoch().count();
    }
}
BENCHMARK(timer_next_wheel_100000);

// Measures nextDeadline() on the heap with 10000 timers pending.
static void timer_next_heap_10000(benchmark::State& state) {
    const auto base = TimerClock::now();
    TimerHeap heap;
    fill(heap, base, 10000);

    for (auto _ : state) {
        gSink = heap.nextDeadline()->time_since_epoch().count();
    }
}
BENCHMARK(timer_next_heap_10000);

// Measures nextDeadline() on the heap with 100000 timers pending.
static void timer_next_heap_100000(benchmark::State& state) {
    const auto base = TimerClock::now();
    TimerHeap heap;
    fill(heap, base, 100000);

    for (auto _ : state) {
        gSink = heap.nextDeadline()->time_since_epoch().count();
    }
}
BENCHMARK(timer_next_heap_100000);
