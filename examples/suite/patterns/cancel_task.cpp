// Cancel a running task.
//
// Demonstrates:
// - Task::cancel(): destroys a suspended task on the spot
// - locals inside the task are destroyed, in the usual order
// - the task's pending timer is cancelled with it
// - the task body never resumes

#include <support/framework.h>

using namespace EventLoop;
using namespace std::chrono_literals;

// Announces its destruction, so cancellation is visible.
struct Noisy {
    const char* name;
    ~Noisy() {
        std::cout << "  " << name << " destroyed\n";
    }
};

static Task<void> worker(Reactor& reactor) {
    Noisy local{"worker's local"};
    co_await sleepFor(reactor, 10s);
    std::cout << "never printed\n";
}

static void run_examples() {
    Reactor reactor;

    setTitle("Start A Long Sleep");

    Task<void> task = worker(reactor);
    task.start(); // Runs until the sleep suspends it.

    std::cout << "started=" << task.started() << " done=" << task.done()
              << " pending timers=" << reactor.timerCount() << "\n\n";

    // The task is suspended inside sleepFor(); cancel() destroys its frame.
    // The sleep's destructor cancels the timer, and `local` is destroyed.
    setTitle("Cancel It");

    task.cancel();

    std::cout << "valid=" << task.valid() << " pending timers=" << reactor.timerCount() << "\n";
}

REGISTER_EXAMPLE_SUITE();
