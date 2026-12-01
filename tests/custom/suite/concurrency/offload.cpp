// EventLoop::offload test suite.
//
// Coverage:
// - Work runs on a pool thread and the coroutine resumes on its loop thread
// - Values, void, exceptions and move-only results
// - The loop keeps serving other work while a job blocks
// - Cancelling the awaiting coroutine drops the result without touching dead memory
// - withTimeout over blocking work, many concurrent jobs, a refusing pool, wrong-thread use

#include <support/framework.h>

// clang-format off
#include <atomic>    // std::atomic — flags shared with pool threads
#include <chrono>    // std::chrono::steady_clock — loop responsiveness
#include <memory>    // std::unique_ptr, std::make_unique, std::shared_ptr — move-only results, owned job state
#include <stdexcept> // std::logic_error, std::runtime_error — expected failures
#include <thread>    // std::this_thread — thread identity and blocking
#include <vector>    // std::vector — many tasks
// clang-format on

using namespace EventLoop;
using ms = std::chrono::milliseconds;

/// Runs the reactor on this thread until `done()` or the limit passes.
template <typename Predicate>
static bool pump(Reactor& reactor, Predicate done, ms limit = ms(5000)) {
    const auto deadline = std::chrono::steady_clock::now() + limit;
    while (!done() && std::chrono::steady_clock::now() < deadline) {
        reactor.runOnce(50);
    }
    return done();
}

struct Threads {
    std::thread::id loop;
    std::thread::id worker;
    std::thread::id resumed;
};

static Task<void> recordThreads(Reactor& reactor, ThreadPoolPro::ThreadPool& pool, Threads& out) {
    out.loop = std::this_thread::get_id();
    out.worker = co_await offload(reactor, pool, [] { return std::this_thread::get_id(); });
    out.resumed = std::this_thread::get_id();
}

static Task<int> squareOffloaded(Reactor& reactor, ThreadPoolPro::ThreadPool& pool, int value) {
    co_return co_await offload(reactor, pool, [value] { return value * value; });
}

static Task<void> offloadVoid(Reactor& reactor, ThreadPoolPro::ThreadPool& pool,
                              std::atomic<int>& ran) {
    co_await offload(reactor, pool, [&ran] { ++ran; });
}

static Task<int> offloadThrows(Reactor& reactor, ThreadPoolPro::ThreadPool& pool) {
    co_return co_await offload(reactor, pool,
                               []() -> int { throw std::runtime_error("job failed"); });
}

static Task<int> offloadMoveOnly(Reactor& reactor, ThreadPoolPro::ThreadPool& pool) {
    auto owned = co_await offload(reactor, pool, [] { return std::make_unique<int>(41); });
    co_return *owned + 1;
}

// Verifies the work runs off the loop thread and the coroutine resumes on it.
static void work_leaves_and_returns() {
    Reactor reactor;
    ThreadPoolPro::ThreadPool pool(2);
    Threads threads;
    Task<void> task = recordThreads(reactor, pool, threads);
    task.start();

    CHK(pump(reactor, [&] { return task.done(); }));

    CHK(threads.worker != threads.loop);  // Ran on a pool thread.
    CHK(threads.resumed == threads.loop); // Came back to the loop thread.
}

// Verifies results, void jobs, failures and move-only results all come back.
static void results_come_back() {
    Reactor reactor;
    ThreadPoolPro::ThreadPool pool(2);
    std::atomic<int> ran{0};
    Task<int> square = squareOffloaded(reactor, pool, 12);
    Task<void> voidJob = offloadVoid(reactor, pool, ran);
    Task<int> failing = offloadThrows(reactor, pool);
    Task<int> owned = offloadMoveOnly(reactor, pool);
    square.start();
    voidJob.start();
    failing.start();
    owned.start();

    CHK(pump(reactor,
             [&] { return square.done() && voidJob.done() && failing.done() && owned.done(); }));

    CHK(square.result() == 144);
    CHK(ran.load() == 1);
    CHK_THROWS(failing.result(), std::runtime_error);
    CHK(owned.result() == 42);
}

static Task<void> tickWhile(Reactor& reactor, std::atomic<bool>& stop, int& ticks) {
    while (!stop.load()) {
        co_await sleepFor(reactor, ms(10));
        ++ticks;
    }
}

static Task<void> blockingJob(Reactor& reactor, ThreadPoolPro::ThreadPool& pool,
                              std::atomic<bool>& finished) {
    co_await offload(reactor, pool, [] { std::this_thread::sleep_for(ms(150)); });
    finished = true;
}

// Verifies the loop keeps serving other work while a job blocks a pool thread.
static void loop_stays_responsive() {
    Reactor reactor;
    ThreadPoolPro::ThreadPool pool(2);
    std::atomic<bool> finished{false};
    int ticks = 0;
    Task<void> ticker = tickWhile(reactor, finished, ticks);
    Task<void> job = blockingJob(reactor, pool, finished);
    ticker.start();
    job.start();

    CHK(pump(reactor, [&] { return finished.load(); }));

    CHK(ticks >= 5); // About 15 ticks fit in 150 ms; blocking inline would give none.
    pump(reactor, [&] { return ticker.done(); }, ms(500));
}

static Task<void> awaitSlowJob(Reactor& reactor, ThreadPoolPro::ThreadPool& pool,
                               std::shared_ptr<std::atomic<bool>> jobRan, bool& resumed) {
    co_await offload(reactor, pool, [jobRan] {
        std::this_thread::sleep_for(ms(60));
        *jobRan = true;
    });
    resumed = true;
}

// Verifies cancelling the awaiter lets the job finish and drops its result safely.
static void cancelled_awaiter_drops_result() {
    Reactor reactor;
    ThreadPoolPro::ThreadPool pool(1);
    auto jobRan = std::make_shared<std::atomic<bool>>(false);
    bool resumed = false;
    {
        Task<void> task = awaitSlowJob(reactor, pool, jobRan, resumed);
        task.start();
    } // Cancelled while the job is still running.

    CHK(pump(reactor, [&] { return jobRan->load(); })); // The job still ran to the end...
    pump(reactor, [] { return false; }, ms(100));       // ...and its completion reached the loop.

    CHK(!resumed); // ...but nothing was resumed.
}

static Task<int> timedOffload(Reactor& reactor, ThreadPoolPro::ThreadPool& pool,
                              std::shared_ptr<std::atomic<bool>> jobRan) {
    co_return co_await withTimeout(
        reactor,
        [](Reactor& r, ThreadPoolPro::ThreadPool& p,
           std::shared_ptr<std::atomic<bool>> flag) -> Task<int> {
            co_return co_await offload(r, p, [flag] {
                std::this_thread::sleep_for(ms(120));
                *flag = true;
                return 7;
            });
        }(reactor, pool, jobRan),
        ms(20));
}

// Verifies a time limit over blocking work returns on time while the job runs on.
static void timeout_over_blocking_job() {
    Reactor reactor;
    ThreadPoolPro::ThreadPool pool(1);
    auto jobRan = std::make_shared<std::atomic<bool>>(false);
    Task<int> task = timedOffload(reactor, pool, jobRan);
    const auto start = std::chrono::steady_clock::now();
    task.start();

    CHK(pump(reactor, [&] { return task.done(); }));
    const auto elapsed = std::chrono::steady_clock::now() - start;

    CHK(elapsed < ms(100)); // Timed out at about 20 ms, not after the job.
    CHK_THROWS(task.result(), TimeoutError);
    CHK(!jobRan->load()); // The job was still running at that point...
    CHK(waitFor(
        [&] { return jobRan->load(); })); // ...and it does finish; it cannot be interrupted.
}

// Verifies many concurrent jobs all deliver the right result.
static void many_jobs_deliver() {
    constexpr int count = 300;
    Reactor reactor;
    ThreadPoolPro::ThreadPool pool(4);
    std::vector<Task<int>> tasks;
    for (int i = 0; i < count; ++i) {
        tasks.push_back(squareOffloaded(reactor, pool, i));
    }
    for (Task<int>& task : tasks) {
        task.start();
    }

    CHK(pump(reactor, [&] {
        for (const Task<int>& task : tasks) {
            if (!task.done()) {
                return false;
            }
        }
        return true;
    }));

    int wrong = 0;
    for (int i = 0; i < count; ++i) {
        if (tasks[static_cast<std::size_t>(i)].result() != i * i) {
            ++wrong;
        }
    }
    CHK(wrong == 0);
}

// Verifies a pool that refuses work fails the co_await instead of hanging.
static void refusing_pool_fails() {
    Reactor reactor;
    ThreadPoolPro::ThreadPool pool(1);
    pool.shutdown();
    Task<int> task = squareOffloaded(reactor, pool, 3);
    task.start();

    CHK(task.done()); // Failed at the co_await; nothing was left pending.
    CHK_THROWS(task.result(), std::runtime_error);
}

// Verifies awaiting an offload from a thread that does not own the loop is refused.
static void wrong_thread_is_refused() {
    Reactor reactor;
    ThreadPoolPro::ThreadPool pool(1);
    LoopThread loop(reactor);

    // This thread is not the one running `reactor`, so resuming the coroutine
    // on the loop would silently move it between threads.
    CHK_THROWS(syncWait(squareOffloaded(reactor, pool, 2)), std::logic_error);
}

static void run_tests() {
    RUN(work_leaves_and_returns);
    RUN(results_come_back);
    RUN(loop_stays_responsive);
    RUN(cancelled_awaiter_drops_result);
    RUN(timeout_over_blocking_job);
    RUN(many_jobs_deliver);
    RUN(refusing_pool_fails);
    RUN(wrong_thread_is_refused);
}

REGISTER_TEST_SUITE();
