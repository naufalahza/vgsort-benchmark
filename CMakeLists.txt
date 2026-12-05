cmake_minimum_required(VERSION 3.28)
project(sortbench VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SORTBENCH_ENABLE_PMU   "Enable Linux perf_event_open counters" ON)
option(SORTBENCH_BUILD_TESTS  "Build unit tests" ON)

find_package(CLI11 CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

set(SORTBENCH_EFFECTIVE_FLAGS "${CMAKE_CXX_FLAGS}")
if(NOT SORTBENCH_EFFECTIVE_FLAGS)
    set(SORTBENCH_EFFECTIVE_FLAGS "${CMAKE_BUILD_TYPE}")
endif()
string(STRIP "${SORTBENCH_EFFECTIVE_FLAGS}" SORTBENCH_EFFECTIVE_FLAGS)

add_library(sortbench_core STATIC
    src/engine/core/csv_loader.cpp
    src/engine/core/scenario.cpp
    src/engine/algorithms/insertion_sort.cpp
    src/engine/algorithms/merge_sort.cpp
    src/engine/profiler/benchmark.cpp
    src/engine/profiler/perf_counters.cpp
    src/engine/report/json_reporter.cpp
)
target_include_directories(sortbench_core PUBLIC src/engine/include)
target_link_libraries(sortbench_core PUBLIC nlohmann_json::nlohmann_json)
target_compile_options(sortbench_core PRIVATE -Wall -Wextra -Wpedantic)
target_compile_definitions(sortbench_core PRIVATE
    SORTBENCH_BUILD_FLAGS="${SORTBENCH_EFFECTIVE_FLAGS}"
)

if(SORTBENCH_ENABLE_PMU AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(sortbench_core PUBLIC SORTBENCH_HAS_PMU=1)
endif()

add_executable(sortbench src/engine/main.cpp)
target_link_libraries(sortbench PRIVATE sortbench_core CLI11::CLI11)
target_compile_options(sortbench PRIVATE -Wall -Wextra -Wpedantic)

if(SORTBENCH_BUILD_TESTS)
    enable_testing()
    find_package(GTest CONFIG REQUIRED)
    add_executable(sortbench_tests
        src/engine/tests/test_sorts.cpp
        src/engine/tests/test_scenario.cpp
        src/engine/tests/test_profiler.cpp
        src/engine/tests/test_reporter.cpp
    )
    target_link_libraries(sortbench_tests PRIVATE
      sortbench_core GTest::gtest_main)
    target_compile_options(sortbench_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_definitions(sortbench_tests PRIVATE
      SORTBENCH_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    include(GoogleTest)
    gtest_discover_tests(sortbench_tests)
endif()
