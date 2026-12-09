// EventLoop::Task test suite (GoogleTest).
//
// Coverage:
// - Lazy start, results, void tasks and move-only results
// - Exception propagation through awaits
// - Misuse that must fail loudly rather than corrupt state
// - Symmetric transfer on a very deep await chain

#include <gtest/gtest.h>
#include <support/framework.h>

// clang-format off
#include <memory>    // std::unique_ptr — move-only result type
#include <stdexcept> // std::logic_error, std::runtime_error — expected failures
// clang-format on

using namespace EventLoop;

static int gBodyRuns = 0;

static Task<int> constantTask(int value) {
    ++gBodyRuns;
    co_return value;
}

static Task<void> voidTask(int& out) {
    out = 7;
    co_return;
}

static Task<int> addTask(int a, int b) {
    const int left = co_await constantTask(a);
    const int right = co_await constantTask(b);
    co_return left + right;
}

static Task<int> throwingTask() {
    throw std::runtime_error("boom");
    co_return 0;
}

static Task<int> forwardingTask() {
    co_return co_await throwingTask();
}

static Task<std::unique_ptr<int>> moveOnlyTask() {
    co_return std::make_unique<int>(99);
}

static Task<int> countDown(int depth) {
    if (depth == 0) {
        co_return 0;
    }
    co_return 1 + co_await countDown(depth - 1);
}

static Task<void> awaitTwice(Task<int> task) {
    (void)co_await std::move(task);
    (void)co_await std::move(task);
}

// Verifies the body does not run until the Task is driven.
TEST(TaskTest, TaskIsLazy) {
    gBodyRuns = 0;
    {
        Task<int> task = constantTask(5);
        EXPECT_EQ(gBodyRuns, 0);
        EXPECT_TRUE(task.valid());
        EXPECT_TRUE(!task.started());
    }
    EXPECT_EQ(gBodyRuns, 0); // Destroyed without ever running.

    EXPECT_EQ(syncWait(constantTask(5)), 5);
    EXPECT_EQ(gBodyRuns, 1);
}

// Verifies a value result is returned through syncWait.
TEST(TaskTest, SyncWaitReturnsValue) {
    EXPECT_EQ(syncWait(constantTask(42)), 42);
}

// Verifies a void task runs its body.
TEST(TaskTest, VoidTaskRunsBody) {
    int out = 0;
    syncWait(voidTask(out));
    EXPECT_EQ(out, 7);
}

// Verifies a task can await child tasks and combine results.
TEST(TaskTest, NestedAwaitsCombineResults) {
    EXPECT_EQ(syncWait(addTask(20, 22)), 42);
}

// Verifies move-only results are transferred, not copied.
TEST(TaskTest, MoveOnlyResultWorks) {
    const std::unique_ptr<int> value = syncWait(moveOnlyTask());
    EXPECT_NE(value, nullptr);
    EXPECT_EQ(*value, 99);
}

// Verifies moving a Task transfers ownership of the frame.
TEST(TaskTest, MoveTransfersOwnership) {
    Task<int> original = constantTask(1);
    Task<int> moved = std::move(original);

    EXPECT_TRUE(!original.valid());
    EXPECT_TRUE(moved.valid());
    EXPECT_EQ(syncWait(std::move(moved)), 1);
}

// Verifies an exception in the body surfaces at the await.
TEST(TaskTest, ExceptionReachesAwaiter) {
    EXPECT_THROW((void)(syncWait(throwingTask())), std::runtime_error);
}

// Verifies an exception travels through an intermediate await.
TEST(TaskTest, ExceptionCrossesAwaitChain) {
    EXPECT_THROW((void)(syncWait(forwardingTask())), std::runtime_error);
}

// Verifies awaiting an empty Task throws instead of crashing.
TEST(TaskTest, EmptyTaskAwaitThrows) {
    EXPECT_THROW((void)(syncWait(Task<int>{})), std::logic_error);
}

// Verifies the result cannot be consumed twice.
TEST(TaskTest, ResultConsumedOnce) {
    EXPECT_THROW((void)(syncWait(awaitTwice(constantTask(3)))), std::logic_error);
}

// Verifies a moderately deep await chain completes, in any build type.
TEST(TaskTest, DeepChainCompletes) {
    EXPECT_EQ(syncWait(countDown(10000)), 10000);
}

#ifdef NDEBUG
// Verifies a very deep await chain does not grow the stack. Only meaningful
// when the compiler honours symmetric transfer, which GCC does only when
// optimising (-O2 and up), so this runs in release-style builds only.
TEST(TaskTest, DeepChainStaysFlat) {
    EXPECT_EQ(syncWait(countDown(200000)), 200000);
}
#endif
