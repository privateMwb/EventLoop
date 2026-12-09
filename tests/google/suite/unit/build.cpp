// EventLoop build smoke test suite (GoogleTest).
//
// Coverage:
// - Library version string is reported
// - ThreadPoolPro, FunctionPro and PoolPro (PoolAllocator) headers
//   compile and link into the EventLoop target

#include <gtest/gtest.h>
#include <support/framework.h>

using namespace EventLoop;

// Verifies the library reports its version.
TEST(BuildTest, VersionIsReported) {
    EXPECT_EQ(version(), "1.0.0");
}

// Verifies a ThreadPoolPro task runs and returns its result.
TEST(BuildTest, ThreadPoolRunsTask) {
    ThreadPoolPro::ThreadPool pool(2);
    auto result = pool.enqueue([] { return 42; });
    EXPECT_EQ(result.get(), 42);
}

// Verifies a FunctionPro callable can be bound and invoked.
TEST(BuildTest, FunctionProInvokesCallable) {
    FunctionPro::Function<int()> f = [] { return 7; };
    EXPECT_EQ(f(), 7);
}

// Verifies a PoolPro block can be allocated and returned.
TEST(BuildTest, PoolAllocatesBlock) {
    PoolPro::Pool<> pool(64, 4);
    void* block = pool.allocate();
    EXPECT_NE(block, nullptr);
    pool.deallocate(block);
}
