// EventLoop::spawn and Task::start test suite (GoogleTest).
//
// Coverage:
// - spawn() runs eagerly up to the first suspension
// - Detached tasks finish when whatever they wait on fires
// - Bad arguments are rejected
// - Task::start() keeps ownership and exposes the result

#include <gtest/gtest.h>
#include <support/framework.h>

// clang-format off
#include <memory>    // std::unique_ptr, std::make_unique — one gate per task
#include <stdexcept> // std::logic_error — expected failures
#include <vector>    // std::vector — many gates
// clang-format on

using namespace EventLoop;

static Task<void> markAfterGate(Gate& gate, int& stage) {
    stage = 1;
    co_await gate;
    stage = 2;
}

static Task<int> valueAfterGate(Gate& gate) {
    co_await gate;
    co_return 11;
}

// Verifies spawn runs the body up to its first suspension immediately.
TEST(StartTest, SpawnRunsEagerly) {
    Gate gate;
    int stage = 0;

    spawn(markAfterGate(gate, stage));

    EXPECT_EQ(stage, 1);
    EXPECT_TRUE(gate.hasWaiter());

    gate.open();

    EXPECT_EQ(stage, 2);
    EXPECT_TRUE(!gate.hasWaiter());
}

// Verifies a spawned task that never suspends finishes during spawn.
TEST(StartTest, SpawnFinishesWithoutSuspend) {
    Gate gate;
    gate.open();
    int stage = 0;

    spawn(markAfterGate(gate, stage));

    EXPECT_EQ(stage, 2);
}

// Verifies many detached tasks each complete when released.
TEST(StartTest, SpawnManyTasksComplete) {
    constexpr int count = 1000;
    std::vector<std::unique_ptr<Gate>> gates;
    std::vector<int> stages(count, 0);

    for (int i = 0; i < count; ++i) {
        gates.push_back(std::make_unique<Gate>());
        spawn(markAfterGate(*gates.back(), stages[static_cast<std::size_t>(i)]));
    }
    int suspended = 0;
    for (int stage : stages) {
        suspended += (stage == 1) ? 1 : 0;
    }
    EXPECT_EQ(suspended, count);

    for (auto& gate : gates) {
        gate->open();
    }
    int finished = 0;
    for (int stage : stages) {
        finished += (stage == 2) ? 1 : 0;
    }
    EXPECT_EQ(finished, count);
}

// Verifies spawn rejects empty and already-started tasks.
TEST(StartTest, SpawnRejectsBadTasks) {
    EXPECT_THROW((void)(spawn(Task<void>{})), std::logic_error);

    Gate gate;
    int stage = 0;
    Task<void> started = markAfterGate(gate, stage);
    started.start();
    EXPECT_THROW((void)(spawn(std::move(started))), std::logic_error);
}

// Verifies start() runs to the first suspension and keeps ownership.
TEST(StartTest, StartKeepsOwnership) {
    Gate gate;
    Task<int> task = valueAfterGate(gate);

    task.start();
    EXPECT_TRUE(task.started());
    EXPECT_TRUE(!task.done());
    EXPECT_THROW((void)(task.result()), std::logic_error); // Not finished yet.

    gate.open();

    EXPECT_TRUE(task.done());
    EXPECT_EQ(task.result(), 11);
}

// Verifies start() cannot be repeated and awaiting a started task is refused.
TEST(StartTest, StartRejectsSecondUse) {
    Gate gate;
    Task<int> task = valueAfterGate(gate);
    task.start();

    EXPECT_THROW((void)(task.start()), std::logic_error);
    EXPECT_THROW((void)(syncWait(std::move(task))), std::logic_error);
}
