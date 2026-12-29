cmake_minimum_required(VERSION 3.28)
project(sortbench VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SORTBENCH_ENABLE_PMU          "Enable Linux perf_event_open counters" ON)
option(SORTBENCH_BUILD_TESTS         "Build unit tests" ON)
option(SORTBENCH_MINGW_STATIC_RUNTIME "Statically link MinGW C/C++ runtime libraries" ON)

find_package(CLI11 CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

set(SORTBENCH_WARNING_FLAGS "")
set(SORTBENCH_RELEASE_FLAGS "")
if(MSVC)
    set(SORTBENCH_WARNING_FLAGS /W4 /utf-8 /permissive- /Zc:__cplusplus)
    set(SORTBENCH_RELEASE_FLAGS /O2 /Oy-)
else()
    set(SORTBENCH_WARNING_FLAGS -Wall -Wextra -Wpedantic)
    set(SORTBENCH_RELEASE_FLAGS -O2 -march=native -fno-omit-frame-pointer)
endif()

set(SORTBENCH_EFFECTIVE_FLAGS "${CMAKE_CXX_FLAGS}")
if(NOT SORTBENCH_EFFECTIVE_FLAGS)
    if(CMAKE_BUILD_TYPE STREQUAL "Release")
        string(JOIN " " SORTBENCH_EFFECTIVE_FLAGS ${SORTBENCH_RELEASE_FLAGS})
    elseif(CMAKE_BUILD_TYPE)
        set(SORTBENCH_EFFECTIVE_FLAGS "${CMAKE_BUILD_TYPE}")
    else()
        # Multi-config generators (e.g. Visual Studio): resolved at compile time via generator expr.
        string(JOIN " " SORTBENCH_RELEASE_FLAGS_STR ${SORTBENCH_RELEASE_FLAGS})
        set(SORTBENCH_EFFECTIVE_FLAGS "$<IF:$<CONFIG:Release>,${SORTBENCH_RELEASE_FLAGS_STR},$<CONFIG>>")
    endif()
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
target_compile_options(sortbench_core PRIVATE
    ${SORTBENCH_WARNING_FLAGS}
    $<$<CONFIG:Release>:${SORTBENCH_RELEASE_FLAGS}>
)
target_compile_definitions(sortbench_core PRIVATE
    SORTBENCH_BUILD_FLAGS="${SORTBENCH_EFFECTIVE_FLAGS}"
)
if(WIN32)
    target_compile_definitions(sortbench_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

if(SORTBENCH_ENABLE_PMU AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(sortbench_core PUBLIC SORTBENCH_HAS_PMU=1)
endif()

add_executable(sortbench src/engine/main.cpp)
target_link_libraries(sortbench PRIVATE sortbench_core CLI11::CLI11)
target_compile_options(sortbench PRIVATE
    ${SORTBENCH_WARNING_FLAGS}
    $<$<CONFIG:Release>:${SORTBENCH_RELEASE_FLAGS}>
)

if(MINGW)
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_FLAGS "-std=c++23")
    check_cxx_source_compiles("
        #include <print>
        int main() { std::println(\"ok\"); return 0; }
    " SORTBENCH_HAS_NATIVE_STD_PRINT)
    if(NOT SORTBENCH_HAS_NATIVE_STD_PRINT)
        set(CMAKE_REQUIRED_LIBRARIES "stdc++exp")
        check_cxx_source_compiles("
            #include <print>
            int main() { std::println(\"ok\"); return 0; }
        " SORTBENCH_NEEDS_STDCPPEXP)
        unset(CMAKE_REQUIRED_LIBRARIES)
        if(SORTBENCH_NEEDS_STDCPPEXP)
            target_link_libraries(sortbench PRIVATE stdc++exp)
        endif()
    endif()
    unset(CMAKE_REQUIRED_FLAGS)

    if(SORTBENCH_MINGW_STATIC_RUNTIME)
        target_link_options(sortbench PRIVATE -static-libgcc -static-libstdc++)
        find_library(SORTBENCH_WINPTHREAD_STATIC NAMES libwinpthread.a)
        if(SORTBENCH_WINPTHREAD_STATIC)
            target_link_libraries(sortbench PRIVATE ${SORTBENCH_WINPTHREAD_STATIC})
        endif()
    endif()
endif()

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
    if(MINGW AND SORTBENCH_MINGW_STATIC_RUNTIME)
        target_link_options(sortbench_tests PRIVATE -static-libgcc -static-libstdc++)
        if(SORTBENCH_WINPTHREAD_STATIC)
            target_link_libraries(sortbench_tests PRIVATE ${SORTBENCH_WINPTHREAD_STATIC})
        endif()
    endif()
    target_compile_options(sortbench_tests PRIVATE
        ${SORTBENCH_WARNING_FLAGS}
        $<$<CONFIG:Release>:${SORTBENCH_RELEASE_FLAGS}>
    )
    target_compile_definitions(sortbench_tests PRIVATE
      SORTBENCH_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    include(GoogleTest)
    gtest_discover_tests(sortbench_tests DISCOVERY_TIMEOUT 30)
endif()
