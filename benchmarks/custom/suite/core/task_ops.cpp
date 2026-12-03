// Task Operations Benchmark Suite
// Measures the coroutine Task itself: creating, starting and reading a
// result, and awaiting a child. Tasks allocate a coroutine frame, so
// this is mostly the cost of that allocation and the symmetric
// transfer between frames.
//
// Covers:
// - a task that returns immediately: create, start, read result
// - a parent awaiting a child that returns immediately
// - a three-deep await chain

#include <support/framework.h>

using namespace EventLoop;
using namespace EventLoopBench;

namespace {

Task<int> leaf() {
    co_return 1;
}

Task<int> middle() {
    co_return co_await leaf() + 1;
}

Task<int> top() {
    co_return co_await middle() + 1;
}

Task<int> parent() {
    co_return co_await leaf();
}

} // namespace

// Measures create + start + result for a task that never suspends.
static void bench_create_start() {
    auto expr = [&] {
        Task<int> task = leaf();
        task.start();
        doNotOptimize(task.result());
    };
    BENCH_SOLO("create start", expr);
}

// Measures a parent awaiting one immediate child.
static void bench_await_child() {
    auto expr = [&] {
        Task<int> task = parent();
        task.start();
        doNotOptimize(task.result());
    };
    BENCH_SOLO("await child", expr);
}

// Measures a three-deep await chain: three frames, two transfers.
static void bench_await_chain() {
    auto expr = [&] {
        Task<int> task = top();
        task.start();
        doNotOptimize(task.result());
    };
    BENCH_SOLO("await chain", expr);
}

// Executes all task ops benchmark cases.
static void run_benchmarks() {
    bench_create_start();
    bench_await_child();
    bench_await_chain();
}

REGISTER_BENCH_SUITE();
