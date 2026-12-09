// ============================================================
// fuzz/fuzz_timer_queue.cpp
//
// Operation-sequence fuzzer for the timer queues under the Reactor.
//
// The fuzzer's bytes become a stream of operations applied, identically,
// to a TimerHeap (the queue the library uses) and a TimerWheel (the
// benchmarked candidate that is kept tested): arm a timer at some
// distance from "now", cancel a pending one, or move the clock forward
// and run one pass. A plain std::map is the model of what ought to be
// pending, and the invariants are checked after every single operation
// so a failure localizes to the call that broke it:
//
//   - size() equals the number of timers the model says are pending
//   - cancel() of a pending timer succeeds, and of the same handle a
//     second time (a stale handle) fails
//   - a pass fires exactly the timers the model says are due, and no
//     others -- never early, never missed
//   - timers due in one pass fire in deadline order, ties in insertion
//     order (checked for the heap only; the wheel is checked for the set)
//   - nextDeadline() has a value exactly when something is pending, and
//     is never later than the earliest pending deadline
//
// Distances span every wheel level, up to well past the top one, and
// clock jumps range from one tick to far beyond any pending deadline.
//
// Deliberately NOT covered here: the Reactor's use of the queue (see
// tests/), and wall-clock behaviour: time here is only what the harness
// says it is.
// ============================================================

#include <EventLoop/detail/TimerHeap.h> // TimerHeap — the queue the library uses

#include <candidates/TimerWheel.h> // TimerWheel — the candidate kept under test

// clang-format off
#include <algorithm>   // std::sort — comparing fired sets
#include <cstddef>     // std::size_t — input sizes
#include <cstdint>     // std::uint8_t, std::int64_t — fuzzer input and times
#include <cstdlib>     // std::abort — reporting a broken invariant
#include <iterator>    // std::advance — picking a random pending timer
#include <map>         // std::map — the model of pending timers
#include <utility>     // std::pair — model keys
#include <vector>      // std::vector — fired tags
// clang-format on

namespace {

using namespace EventLoop::detail;
using ms = std::chrono::milliseconds;

// Reports a violated invariant. abort() makes the fuzzer save the input.
void require(bool condition) {
    if (!condition) {
        std::abort();
    }
}

// Reads the fuzzer's bytes as a stream of small integers; reads past the
// end yield zeros so every input is a valid (if short) program.
class Reader {
  public:
    Reader(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}

    [[nodiscard]] bool empty() const noexcept {
        return pos_ >= size_;
    }

    std::uint8_t byte() noexcept {
        return pos_ < size_ ? data_[pos_++] : std::uint8_t{0};
    }

    std::uint64_t value(unsigned bytes) noexcept {
        std::uint64_t result = 0;
        for (unsigned i = 0; i < bytes; ++i) {
            result = (result << 8) | byte();
        }
        return result;
    }

  private:
    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t pos_ = 0;
};

// Runs one operation stream against one queue, checking it against the
// model throughout.
template <typename Queue>
void run(Queue queue, bool strictOrder, const std::uint8_t* data, std::size_t size) {
    Reader in(data, size);
    const TimerClock::time_point base{std::chrono::hours(1000)};

    // (deadline ms, tag) -> handle; tags number insertions, so the key order is the
    // required firing order.
    std::map<std::pair<std::int64_t, int>, TimerId> pending;
    std::vector<int> fired;
    std::int64_t nowMs = 0;
    int nextTag = 0;

    while (!in.empty()) {
        const std::uint8_t op = in.byte() % 8;

        if (op < 4) { // Arm a timer.
            static const std::int64_t spans[] = {64, 4096, 262144, 16777216, std::int64_t{1} << 38};
            const std::int64_t span = spans[in.byte() % 5];
            const std::int64_t deadline =
                nowMs + static_cast<std::int64_t>(in.value(4) % static_cast<std::uint64_t>(span));
            const int tag = nextTag++;
            const TimerId id = queue.insert(
                base + ms(deadline), [&fired, tag] { fired.push_back(tag); }, base + ms(nowMs));
            pending[{deadline, tag}] = id;
        } else if (op < 6) { // Cancel a pending timer, then try the stale handle.
            if (!pending.empty()) {
                auto it = pending.begin();
                std::advance(it, static_cast<std::ptrdiff_t>(in.byte() % pending.size()));
                const TimerId id = it->second;
                require(queue.cancel(id));
                require(!queue.cancel(id));
                pending.erase(it);
            }
        } else { // Move the clock forward and run one pass.
            static const std::int64_t jumps[] = {1, 3, 70, 5000, 300000, 20000000};
            nowMs += static_cast<std::int64_t>(in.value(3) %
                                               static_cast<std::uint64_t>(jumps[in.byte() % 6])) +
                     1;

            std::vector<int> expected;
            for (const auto& [key, id] : pending) {
                if (key.first <= nowMs) {
                    expected.push_back(key.second);
                }
            }

            fired.clear();
            const std::uint64_t limit = queue.sequence();
            while (auto callback = queue.popExpired(base + ms(nowMs), limit)) {
                (*callback)();
            }

            std::vector<int> sortedFired = fired;
            std::sort(sortedFired.begin(), sortedFired.end());
            std::vector<int> sortedExpected = expected;
            std::sort(sortedExpected.begin(), sortedExpected.end());
            require(sortedFired == sortedExpected); // Exactly the due set.
            if (strictOrder) {
                require(fired == expected); // Deadline order, ties by insertion.
            }
            for (int tag : fired) {
                for (auto it = pending.begin(); it != pending.end(); ++it) {
                    if (it->first.second == tag) {
                        pending.erase(it);
                        break;
                    }
                }
            }
        }

        require(queue.size() == pending.size());
        const auto next = queue.nextDeadline();
        require(next.has_value() == !pending.empty());
        if (next.has_value()) {
            require(*next <= base + ms(pending.begin()->first.first));
        }
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const TimerClock::time_point base{std::chrono::hours(1000)};
    // The heap orders ties by insertion; the wheel only promises the due set.
    run(TimerHeap(), true, data, size);
    run(TimerWheel(base), false, data, size);
    return 0;
}
