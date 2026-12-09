// EventLoop Timer Rolling Benchmark Suite
// The other half of a timer queue's life: timers that do fire. Each
// iteration arms one timer with a fixed horizon, advances the clock by one
// millisecond, and runs everything that came due, so the live count
// settles at about the horizon in milliseconds and every timer is
// eventually popped. Measures insert + expiry together.
//
// Part of the wheel-vs-heap decision (rule in timer_churn.cpp).
//
// Covers:
// - Insert + advance + expire at ~1K, ~10K and ~100K live timers

#include <benchmark/benchmark.h>

#include <support/framework.h>

// clang-format off
#include <random>   // std::mt19937_64 — jitter on deadlines
// clang-format on

using namespace EventLoop::detail;

namespace {

using ms = std::chrono::milliseconds;

/// Arms one timer per simulated millisecond and runs whatever is due.
template <typename Queue> class Rolling {
  public:
    Rolling(Queue queue, TimerClock::time_point start, std::int64_t horizonMs)
        : queue_(std::move(queue)), start_(start), horizonMs_(horizonMs), random_(7) {
        // Reach steady state before anything is measured.
        for (std::int64_t i = 0; i < 2 * horizonMs_; ++i) {
            step();
        }
    }

    void step() {
        const std::int64_t jitter =
            static_cast<std::int64_t>(random_() % static_cast<std::uint64_t>(horizonMs_ / 5 + 1));
        const auto now = start_ + ms(nowMs_);
        (void)queue_.insert(now + ms(horizonMs_ + jitter), [this] { ++fired_; }, now);

        ++nowMs_;
        const auto later = start_ + ms(nowMs_);
        const std::uint64_t limit = queue_.sequence();
        while (auto callback = queue_.popExpired(later, limit)) {
            (*callback)();
        }
    }

    [[nodiscard]] std::uint64_t fired() const noexcept {
        return fired_;
    }

  private:
    Queue queue_;
    TimerClock::time_point start_;
    std::int64_t horizonMs_;
    std::int64_t nowMs_ = 0;
    std::uint64_t fired_ = 0;
    std::mt19937_64 random_;
};

} // namespace

// Measures insert + expiry on the wheel with ~1000 live timers.
static void timer_rolling_wheel_1000(benchmark::State& state) {
    const auto base = TimerClock::now();
    Rolling<TimerWheel> subject(TimerWheel(base), base, 1000);

    for (auto _ : state) {
        subject.step();
    }
}
BENCHMARK(timer_rolling_wheel_1000);

// Measures insert + expiry on the wheel with ~10000 live timers.
static void timer_rolling_wheel_10000(benchmark::State& state) {
    const auto base = TimerClock::now();
    Rolling<TimerWheel> subject(TimerWheel(base), base, 10000);

    for (auto _ : state) {
        subject.step();
    }
}
BENCHMARK(timer_rolling_wheel_10000);

// Measures insert + expiry on the wheel with ~100000 live timers.
static void timer_rolling_wheel_100000(benchmark::State& state) {
    const auto base = TimerClock::now();
    Rolling<TimerWheel> subject(TimerWheel(base), base, 100000);

    for (auto _ : state) {
        subject.step();
    }
}
BENCHMARK(timer_rolling_wheel_100000);

// Measures insert + expiry on the heap with ~1000 live timers.
static void timer_rolling_heap_1000(benchmark::State& state) {
    const auto base = TimerClock::now();
    Rolling<TimerHeap> subject(TimerHeap(), base, 1000);

    for (auto _ : state) {
        subject.step();
    }
}
BENCHMARK(timer_rolling_heap_1000);

// Measures insert + expiry on the heap with ~10000 live timers.
static void timer_rolling_heap_10000(benchmark::State& state) {
    const auto base = TimerClock::now();
    Rolling<TimerHeap> subject(TimerHeap(), base, 10000);

    for (auto _ : state) {
        subject.step();
    }
}
BENCHMARK(timer_rolling_heap_10000);

// Measures insert + expiry on the heap with ~100000 live timers.
static void timer_rolling_heap_100000(benchmark::State& state) {
    const auto base = TimerClock::now();
    Rolling<TimerHeap> subject(TimerHeap(), base, 100000);

    for (auto _ : state) {
        subject.step();
    }
}
BENCHMARK(timer_rolling_heap_100000);
