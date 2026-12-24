# Copyright (c) 2026 Dr. Christian Klukas
# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.21)

include(CheckCXXSourceCompiles)

project(cksim
    VERSION 0.2.0
    DESCRIPTION "Grids, fields, time stepping and restart records for grid-based simulations"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Bitwise comparisons and restarts rely on IEC 60559 binary64 without excess precision.
check_cxx_source_compiles([=[
#include <cfloat>
#include <limits>
static_assert(std::numeric_limits<double>::is_iec559);
static_assert(std::numeric_limits<double>::digits == 53);
#if FLT_EVAL_METHOD != 0
#error cksim requires FLT_EVAL_METHOD == 0
#endif
int main() { return 0; }
]=] CKSIM_HAS_IEC559_BINARY64)
if(NOT CKSIM_HAS_IEC559_BINARY64)
    message(FATAL_ERROR "cksim requires IEC 60559 binary64 doubles with FLT_EVAL_METHOD == 0")
endif()

if(PROJECT_IS_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

option(CKSIM_BUILD_TESTS "Build the test suite" ${PROJECT_IS_TOP_LEVEL})
option(CKSIM_BUILD_EXAMPLES "Build the examples" ${PROJECT_IS_TOP_LEVEL})
option(CKSIM_BUILD_BENCHMARKS "Build the benchmarks" OFF)
option(CKSIM_INSTALL "Generate install rules" ${PROJECT_IS_TOP_LEVEL})
option(CKSIM_WERROR "Treat warnings as errors in cksim's own sources" OFF)
option(CKSIM_SANITIZE "Address and undefined-behavior sanitizers" OFF)
option(CKSIM_SANITIZE_THREAD "Thread sanitizer" OFF)
set(CKSIM_SOURCE_REVISION "" CACHE STRING "Source revision reported by cksim::source_revision()")
if(CKSIM_SANITIZE AND CKSIM_SANITIZE_THREAD)
    message(FATAL_ERROR "Choose either CKSIM_SANITIZE or CKSIM_SANITIZE_THREAD")
endif()

find_package(Threads REQUIRED)

add_library(cksim STATIC
    src/checkpoint.cpp
    src/hash.cpp
    src/identity.cpp
    src/parallel.cpp
    src/random.cpp
    src/resources.cpp
    src/version.cpp)
add_library(cksim::cksim ALIAS cksim)
target_compile_features(cksim PUBLIC cxx_std_20)
target_link_libraries(cksim PUBLIC Threads::Threads)
target_include_directories(cksim PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:include>")
target_compile_definitions(cksim PRIVATE
    CKSIM_VERSION="${PROJECT_VERSION}"
    CKSIM_REVISION="${CKSIM_SOURCE_REVISION}")
# Header templates are compiled by the consumer. They must round there as they do here.
target_compile_options(cksim PUBLIC
    "$<$<COMPILE_LANGUAGE:CXX>:-ffp-contract=off>"
    "$<$<COMPILE_LANGUAGE:CXX>:-fno-fast-math>")

# Warnings and sanitizers for everything built here, never exported.
add_library(cksim_private_flags INTERFACE)
target_compile_options(cksim_private_flags INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
# GCC 12 reports an overlap inside its own std::string operator+ that does not exist.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
    target_compile_options(cksim_private_flags INTERFACE -Wno-restrict)
endif()
if(CKSIM_WERROR)
    target_compile_options(cksim_private_flags INTERFACE -Werror)
endif()
if(CKSIM_SANITIZE)
    set(_cksim_sanitize -fsanitize=address,undefined -fno-sanitize-recover=all)
elseif(CKSIM_SANITIZE_THREAD)
    set(_cksim_sanitize -fsanitize=thread)
endif()
if(_cksim_sanitize)
    target_compile_options(cksim_private_flags INTERFACE ${_cksim_sanitize} -fno-omit-frame-pointer -g)
    target_link_options(cksim_private_flags INTERFACE ${_cksim_sanitize})
endif()
target_link_libraries(cksim PRIVATE $<BUILD_INTERFACE:cksim_private_flags>)

if(CKSIM_INSTALL)
    include(cmake/CKSimInstall.cmake)
endif()
if(CKSIM_BUILD_EXAMPLES)
    add_subdirectory(examples/wave1d)
    add_subdirectory(examples/guide)
endif()
if(CKSIM_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
if(CKSIM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
