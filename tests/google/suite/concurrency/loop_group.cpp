// EventLoop::LoopGroup test suite (GoogleTest).
//
// Coverage:
// - One thread per loop; setup and teardown run on that loop's thread
// - Loops run independently
// - Failures in setup and in a running loop stop the group and are reported
// - stop() is safe from any thread, repeatedly; start() only once

#include <gtest/gtest.h>
#include <support/framework.h>

// clang-format off
#include <atomic>    // std::atomic — counters touched by loop threads
#include <mutex>     // std::mutex — guards the id lists
#include <set>       // std::set — distinct thread ids
#include <stdexcept> // std::runtime_error, std::logic_error — expected failures
#include <thread>    // std::thread — thread ids and concurrent stop() callers
#include <vector>    // std::vector — per-loop results
// clang-format on

using namespace EventLoop;
using ms = std::chrono::milliseconds;

// Verifies each loop gets its own thread, and hooks run on that thread.
TEST(LoopGroupTest, HooksRunOnLoopThreads) {
    constexpr std::size_t loops = 4;
    LoopGroup group(loops);
    std::mutex mutex;
    std::vector<std::thread::id> setupIds(loops);
    std::vector<std::thread::id> teardownIds(loops);

    group.start(
        [&](Reactor&, std::size_t index) {
            const std::lock_guard<std::mutex> lock(mutex);
            setupIds[index] = std::this_thread::get_id();
        },
        [&](Reactor&, std::size_t index) {
            const std::lock_guard<std::mutex> lock(mutex);
            teardownIds[index] = std::this_thread::get_id();
        });
    group.stop();
    group.join();

    const std::set<std::thread::id> distinct(setupIds.begin(), setupIds.end());
    EXPECT_EQ(group.size(), loops);
    EXPECT_EQ(distinct.size(), loops);                        // One thread per loop...
    EXPECT_EQ(distinct.count(std::this_thread::get_id()), 0); // ...none of them this one.
    EXPECT_EQ(setupIds, teardownIds); // Teardown on the same thread as setup.
}

// Verifies work posted to a loop runs on that loop's own thread.
TEST(LoopGroupTest, LoopsRunIndependently) {
    constexpr std::size_t loops = 3;
    LoopGroup group(loops);
    std::mutex mutex;
    std::vector<std::thread::id> setupIds(loops);
    std::vector<std::thread::id> ranOn(loops);
    std::atomic<int> ran{0};
    group.start([&](Reactor&, std::size_t index) {
        const std::lock_guard<std::mutex> lock(mutex);
        setupIds[index] = std::this_thread::get_id();
    });

    for (std::size_t i = 0; i < loops; ++i) {
        group.loop(i).post([&, i] {
            const std::lock_guard<std::mutex> lock(mutex);
            ranOn[i] = std::this_thread::get_id();
            ++ran;
        });
    }
    EXPECT_TRUE(waitFor([&] { return ran.load() == static_cast<int>(loops); }));
    group.stop();
    group.join();

    EXPECT_EQ(ranOn, setupIds);
}

// Verifies a failing setup stops the whole group and start() reports it.
TEST(LoopGroupTest, SetupFailureIsReported) {
    LoopGroup group(4);
    std::atomic<int> teardowns{0};

    bool threw = false;
    try {
        group.start(
            [](Reactor&, std::size_t index) {
                if (index == 2) {
                    throw std::runtime_error("setup failed");
                }
            },
            [&](Reactor&, std::size_t) { ++teardowns; });
    } catch (const std::runtime_error& error) {
        threw = std::string(error.what()) == "setup failed";
    }

    EXPECT_TRUE(threw);
    EXPECT_EQ(teardowns.load(), 4); // Every loop still tore down on its own thread.
}

// Verifies an exception escaping a running loop stops the group and join() reports it.
TEST(LoopGroupTest, LoopFailureStopsGroup) {
    LoopGroup group(3);
    std::atomic<int> teardowns{0};
    group.start({}, [&](Reactor&, std::size_t) { ++teardowns; });

    group.loop(1).post([] { throw std::runtime_error("handler failed"); });

    bool threw = false;
    try {
        group.join(); // The failed loop stops the others, so this returns without stop().
    } catch (const std::runtime_error& error) {
        threw = std::string(error.what()) == "handler failed";
    }

    EXPECT_TRUE(threw);
    EXPECT_EQ(teardowns.load(), 3);
}

// Verifies stop() is safe from many threads at once and repeatedly.
TEST(LoopGroupTest, StopIsIdempotent) {
    LoopGroup group(3);
    group.start();

    std::vector<std::thread> stoppers;
    for (int i = 0; i < 6; ++i) {
        stoppers.emplace_back([&] {
            for (int j = 0; j < 20; ++j) {
                group.stop();
            }
        });
    }
    for (std::thread& stopper : stoppers) {
        stopper.join();
    }
    group.join();
    group.stop(); // After join: still harmless.

    EXPECT_TRUE(true);
}

// Verifies start() can only be called once.
TEST(LoopGroupTest, StartTwiceIsRefused) {
    LoopGroup group(2);
    group.start();

    EXPECT_THROW((void)(group.start()), std::logic_error);

    group.stop();
    group.join();
}

// Verifies a group that is never started destroys cleanly, and the default size is usable.
TEST(LoopGroupTest, UnstartedGroupIsFine) {
    {
        LoopGroup group(2);
        EXPECT_EQ(group.size(), 2);
    }
    LoopGroup automatic;
    EXPECT_TRUE(automatic.size() >= 1);
}

// Verifies destroying a running group stops and joins it.
TEST(LoopGroupTest, DestructorStopsRunningGroup) {
    std::atomic<int> teardowns{0};
    {
        LoopGroup group(3);
        group.start({}, [&](Reactor&, std::size_t) { ++teardowns; });
    } // Destroyed while running.

    EXPECT_EQ(teardowns.load(), 3);
}
