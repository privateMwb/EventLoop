#!/bin/bash -eu
# ============================================================
# .clusterfuzzlite/build.sh
#
# EventLoop isn't header-only, so unlike a harness that compiles
# straight against headers, this first compiles every library
# translation unit under src/EventLoop/ (and the compiled sources of the
# submodules under libs/) once, with the sanitizer flags ClusterFuzzLite
# passes in $CXXFLAGS, then links each fuzz/fuzz_*.cpp harness against
# those objects.
#
# Harnesses are discovered by glob: drop a new fuzz/fuzz_<target>.cpp
# in place and it becomes its own $OUT binary with no edit here.
#
# EventLoop's own libraries (FunctionPro, ThreadPoolPro, PoolAllocator)
# live under libs/ -- every directory named `include` below it is
# added to the include path. benchmarks/custom is added too, so the
# timer-queue harness can reach <candidates/TimerWheel.h>.
# ============================================================

cd "${SRC}/EventLoop"

INCLUDES=(-I"${SRC}/EventLoop/include" -I"${SRC}/EventLoop/benchmarks/custom")
while IFS= read -r dir; do
  INCLUDES+=(-I"${dir}")
done < <(find libs -type d -name include 2>/dev/null)

# Library sources, compiled once and shared by every harness: this
# library's own src/EventLoop/ plus each submodule's top-level src/,
# the same set CMakeLists.txt builds. (Not every `src/` under libs/:
# the submodules' packaging/ trees hold smoke-test programs with their
# own main(), and `-path '*/src/*'` never matched src/EventLoop/ itself.)
OBJECTS=()
index=0
while IFS= read -r source; do
  object="${WORK}/eventloop_${index}.o"
  $CXX $CXXFLAGS -std=c++23 "${INCLUDES[@]}" -c "${source}" -o "${object}"
  OBJECTS+=("${object}")
  index=$((index + 1))
done < <(find src/EventLoop libs/internal/*/src -name '*.cpp' ! -name 'main.cpp')

# One binary per harness.
for harness in fuzz/fuzz_*.cpp; do
  name="$(basename "${harness}" .cpp)"
  $CXX $CXXFLAGS -std=c++23 "${INCLUDES[@]}" \
    "${harness}" \
    "${OBJECTS[@]}" \
    $LIB_FUZZING_ENGINE \
    -pthread \
    -o "${OUT}/${name}"

  # Inputs kept in fuzz/corpus/<harness>/ seed every run (and replay as regressions):
  # each is a former failure, or an input that reaches something hard to find.
  if compgen -G "fuzz/corpus/${name}/*" > /dev/null; then
    zip -q -j "${OUT}/${name}_seed_corpus.zip" fuzz/corpus/"${name}"/*
  fi
done
