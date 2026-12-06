cmake_minimum_required(VERSION 3.20)
project(nr_mac_scheduler LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(NRSIM_TESTS "Build GoogleTest suites" ON)
option(NRSIM_BENCH "Build Google Benchmark scheduler benchmarks" ON)
option(NRSIM_SANITIZE "Build with ASan + UBSan" OFF)

if(NRSIM_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
endif()

add_library(nrsim_core STATIC
  src/config.cpp
  src/tbs.cpp
  src/link_adaptation.cpp
  src/channel.cpp
  src/traffic.cpp
  src/kpi.cpp
  src/sim.cpp
  src/synthetic.cpp
  src/schedulers/common.cpp
  src/schedulers/metric_kernel.cpp
  src/schedulers/rr.cpp
  src/schedulers/maxci.cpp
  src/schedulers/pf.cpp
  src/schedulers/qos_pf.cpp
  src/schedulers/pf_naive.cpp
  src/schedulers/factory.cpp
)
target_include_directories(nrsim_core PUBLIC include tables PRIVATE src)
# -ffp-contract=off: the scalar and AVX2 metric paths must round identically.
target_compile_options(nrsim_core PUBLIC -ffp-contract=off PRIVATE -Wall -Wextra -Wpedantic)
find_package(Threads REQUIRED)
target_link_libraries(nrsim_core PUBLIC Threads::Threads)

add_executable(nrsim src/main.cpp)
target_link_libraries(nrsim PRIVATE nrsim_core)

include(FetchContent)
if(NRSIM_TESTS OR NRSIM_BENCH)
  set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(googletest)
endif()

if(NRSIM_TESTS)
  enable_testing()
  add_executable(nrsim_tests
    tests/test_tbs.cpp
    tests/test_tables.cpp
    tests/test_config.cpp
    tests/test_channel.cpp
    tests/test_harq.cpp
    tests/test_schedulers.cpp
    tests/test_sim.cpp
  )
  target_link_libraries(nrsim_tests PRIVATE nrsim_core GTest::gtest_main)
  target_compile_definitions(nrsim_tests PRIVATE NRSIM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  include(GoogleTest)
  gtest_discover_tests(nrsim_tests DISCOVERY_TIMEOUT 60)
endif()

if(NRSIM_BENCH)
  set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(benchmark
    URL https://github.com/google/benchmark/archive/refs/tags/v1.9.1.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(benchmark)
  add_executable(bench_scheduler bench/bench_scheduler.cpp)
  target_link_libraries(bench_scheduler PRIVATE nrsim_core benchmark::benchmark)
  add_executable(sched_latency bench/sched_latency.cpp)
  target_link_libraries(sched_latency PRIVATE nrsim_core)
endif()
