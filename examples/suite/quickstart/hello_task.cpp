// Hello, Task.
//
// Demonstrates:
// - Task<T>, a lazy coroutine: creating one runs nothing
// - starting a task by hand with start(), and reading result()
// - co_await between tasks to compose them
// - syncWait(), the way to run a task to completion from plain code

#include <support/framework.h>

using namespace EventLoop;

static Task<int> add(int a, int b) {
    std::cout << "add(" << a << ", " << b << ") is running\n";
    co_return a + b;
}

static Task<int> addThenDouble(int a, int b) {
    // co_await runs the child to completion and hands back its result.
    const int sum = co_await add(a, b);
    co_return sum * 2;
}

static void run_examples() {
    // Calling a coroutine that returns Task builds the frame but does not run
    // the body: tasks are lazy, so nothing happens until someone starts them.
    setTitle("Tasks Are Lazy");

    Task<int> task = add(2, 3);
    std::cout << "created  : started=" << task.started() << " done=" << task.done() << "\n";

    task.start(); // Runs the body now (it never suspends, so it finishes here).
    std::cout << "started  : started=" << task.started() << " done=" << task.done() << "\n";
    std::cout << "result   : " << task.result() << "\n\n";

    // A task can await another. The child runs inside the parent's co_await.
    setTitle("Compose Tasks");

    // syncWait() starts a task and blocks the calling thread until it ends --
    // fine for tasks that never wait on a Reactor, such as this one.
    const int doubled = syncWait(addThenDouble(4, 6));
    std::cout << "result   : " << doubled << "\n";
}

REGISTER_EXAMPLE_SUITE();
