// EventLoop::UniqueFd and setNonBlocking test suite (GoogleTest).
//
// Coverage:
// - Ownership and closing on destruction
// - Move, release and reset semantics
// - setNonBlocking success and failure

// clang-format off
#include <gtest/gtest.h>
#include <support/framework.h>

#include <cerrno>     // errno, EBADF — confirming a descriptor was closed
#include <fcntl.h>    // fcntl, F_GETFL, F_GETFD, O_NONBLOCK — inspecting descriptors
#include <system_error> // std::system_error — expected from setNonBlocking
// clang-format on

using namespace EventLoop;

/// True if `fd` no longer refers to an open descriptor.
static bool isClosed(int fd) {
    return ::fcntl(fd, F_GETFD) < 0 && errno == EBADF;
}

// Verifies a default-constructed wrapper holds nothing.
TEST(UniqueFdTest, DefaultIsEmpty) {
    UniqueFd fd;
    EXPECT_TRUE(!fd.valid());
    EXPECT_EQ(fd.get(), -1);
}

// Verifies the descriptor is closed when the wrapper dies.
TEST(UniqueFdTest, DestructorClosesDescriptor) {
    int raw = -1;
    {
        Pipe pipe = makePipe();
        raw = pipe.readEnd.get();
        EXPECT_TRUE(!isClosed(raw));
    }
    EXPECT_TRUE(isClosed(raw));
}

// Verifies moving transfers ownership without closing.
TEST(UniqueFdTest, MoveTransfersOwnership) {
    Pipe pipe = makePipe();
    const int raw = pipe.readEnd.get();

    UniqueFd moved(std::move(pipe.readEnd));

    EXPECT_EQ(moved.get(), raw);
    EXPECT_TRUE(!pipe.readEnd.valid());
    EXPECT_TRUE(!isClosed(raw));
}

// Verifies release() hands back the descriptor still open.
TEST(UniqueFdTest, ReleaseKeepsDescriptorOpen) {
    Pipe pipe = makePipe();
    const int raw = pipe.readEnd.release();

    EXPECT_TRUE(!pipe.readEnd.valid());
    EXPECT_TRUE(!isClosed(raw));
    UniqueFd adopt(raw); // Re-own it so the test does not leak.
}

// Verifies reset() closes the old descriptor and adopts the new one.
TEST(UniqueFdTest, ResetReplacesDescriptor) {
    Pipe a = makePipe();
    Pipe b = makePipe();
    const int oldFd = a.readEnd.get();
    const int newFd = b.readEnd.release();

    a.readEnd.reset(newFd);

    EXPECT_TRUE(isClosed(oldFd));
    EXPECT_EQ(a.readEnd.get(), newFd);
}

// Verifies setNonBlocking sets O_NONBLOCK on a descriptor.
TEST(UniqueFdTest, SetNonblockingSetsFlag) {
    int fds[2];
    EXPECT_EQ(::pipe(fds), 0);
    UniqueFd readEnd(fds[0]);
    UniqueFd writeEnd(fds[1]);
    EXPECT_EQ((::fcntl(readEnd.get(), F_GETFL) & O_NONBLOCK), 0);

    setNonBlocking(readEnd.get());

    EXPECT_NE((::fcntl(readEnd.get(), F_GETFL) & O_NONBLOCK), 0);
}

// Verifies setNonBlocking reports failure for a bad descriptor.
TEST(UniqueFdTest, SetNonblockingRejectsBadFd) {
    EXPECT_THROW((void)(setNonBlocking(-1)), std::system_error);
}
