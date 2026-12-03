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

#include <benchmark/benchmark.h>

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
static void task_ops_create_start(benchmark::State& state) {
    for (auto _ : state) {
        Task<int> task = leaf();
        task.start();
        benchmark::DoNotOptimize(task.result());
    }
}
BENCHMARK(task_ops_create_start);

// Measures a parent awaiting one immediate child.
static void task_ops_await_child(benchmark::State& state) {
    for (auto _ : state) {
        Task<int> task = parent();
        task.start();
        benchmark::DoNotOptimize(task.result());
    }
}
BENCHMARK(task_ops_await_child);

// Measures a three-deep await chain: three frames, two transfers.
static void task_ops_await_chain(benchmark::State& state) {
    for (auto _ : state) {
        Task<int> task = top();
        task.start();
        benchmark::DoNotOptimize(task.result());
    }
}
BENCHMARK(task_ops_await_chain);
