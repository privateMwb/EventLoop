#pragma once

// Single include that pulls in the entire test framework — suite
// files include only this to get the library under test and the
// shared test doubles.

// clang-format off
#include <EventLoop/EventLoop.h>       // EventLoop::version — library under test
#include <FunctionPro/Function.h>      // FunctionPro::Function — submodule link check
#include <PoolPro/Pool.h>              // PoolPro::Pool — submodule link check
#include <ThreadPoolPro/ThreadPool.h>  // ThreadPoolPro::ThreadPool — submodule link check

#include "reference.h"                 // Pipe, Gate, ManualClock, LoopThread — shared test doubles
// clang-format on
