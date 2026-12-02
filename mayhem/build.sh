#!/usr/bin/env bash
#
# mayhem/build.sh — build KISS-Matcher's core library (kiss_matcher_core) with upstream's CMake,
# the four libFuzzer harnesses in mayhem/harnesses/ (+ -standalone reproducers), and the
# known-answer self-test (mayhem/km_selftest.cc) that mayhem/test.sh runs.
#
# Dependencies resolve offline: Eigen/flann/TBB/libomp from apt, ROBIN (+pmc, xenium) from the
# static prefix the Dockerfile installed under /opt/toolchains/deps/robin-1.2.7.
#
# OpenMP: the core library is configured with OpenMP_CXX_FLAGS=-fopenmp-simd. Upstream's
# GncSolver.cpp has `#pragma omp parallel for default(none) shared(N, v, vtilde, map)`, which clang
# rejects ("variable 'Dynamic' must have explicitly specified data sharing attributes"; GCC accepts
# it). -fopenmp-simd keeps only `omp simd` semantics, so the parallel-for pragmas are ignored and
# the solver runs single-threaded (also deterministic under fuzzing) without editing upstream.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
KM="$SRC/cpp/kiss_matcher"
ROBIN=/opt/toolchains/deps/robin-1.2.7
OMP_LIB=/usr/lib/llvm-19/lib/libomp.so
[ -f "$OMP_LIB" ] || { echo "libomp not found at $OMP_LIB" >&2; exit 1; }

# Build dirs live under cpp/kiss_matcher/build-* (gitignored upstream: cpp/kiss_matcher/build*/).
configure_core() {  # <build dir> <cxx flags>
  cmake -S "$KM" -B "$1" \
    -DCMAKE_BUILD_TYPE=Release \
    -DUSE_CCACHE=OFF -DUSE_SYSTEM_EIGEN3=ON -DUSE_SYSTEM_TBB=ON -DUSE_SYSTEM_ROBIN=ON \
    -Drobin_DIR="$ROBIN/lib/cmake/robin" \
    -DOpenMP_CXX_FLAGS=-fopenmp-simd -DOpenMP_CXX_LIB_NAMES=omp -DOpenMP_omp_LIBRARY="$OMP_LIB" \
    -DCMAKE_CXX_FLAGS="$2"
  cmake --build "$1" -j"$MAYHEM_JOBS" --target kiss_matcher_core
}

INCS=(-I"$KM/core" -I/usr/include/eigen3 -I"$ROBIN/include")
LIBS=("$ROBIN/lib/librobin.a" "$ROBIN/lib/libpmc.a" -lflann_cpp -llz4 -ltbb -fopenmp -lpthread -lm)

# 1) Sanitized + coverage-instrumented core library (the fuzzed code).
FUZZ_BUILD="$KM/build-fuzz"
configure_core "$FUZZ_BUILD" "$SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS"

# 2) Harnesses: libFuzzer binary + standalone reproducer each, both with the LSan-off hook.
OBJ="$FUZZ_BUILD/mayhem-obj"
mkdir -p "$OBJ"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OBJ/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"
for h in fuzz_estimate fuzz_prune_and_solve fuzz_solve fuzz_faster_pfh; do
  $CXX -std=c++17 $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link "${INCS[@]}" \
    -c "$SRC/mayhem/harnesses/$h.cc" -o "$OBJ/$h.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OBJ/$h.o" "$OBJ/lsan_off.o" \
    "$FUZZ_BUILD/libkiss_matcher_core.a" "${LIBS[@]}" -o "$SRC/$h"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OBJ/standalone_main.o" "$OBJ/$h.o" "$OBJ/lsan_off.o" \
    "$FUZZ_BUILD/libkiss_matcher_core.a" "${LIBS[@]}" -o "$SRC/$h-standalone"
done

# 3) Self-test with the project's normal (Release) flags, no sanitizers.
TEST_BUILD="$KM/build-tests"
configure_core "$TEST_BUILD" "$COVERAGE_FLAGS"
$CXX -std=c++17 -O2 $COVERAGE_FLAGS "${INCS[@]}" "$SRC/mayhem/km_selftest.cc" \
  "$TEST_BUILD/libkiss_matcher_core.a" "${LIBS[@]}" -o "$TEST_BUILD/km_selftest"
echo "build.sh: done"
