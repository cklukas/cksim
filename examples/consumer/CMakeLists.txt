# Copyright (c) 2026 Dr. Christian Klukas
# SPDX-License-Identifier: MIT
# A program outside the cksim source tree. Configure with -DCMAKE_PREFIX_PATH=<cksim install prefix>.
cmake_minimum_required(VERSION 3.21)
project(cksim_consumer LANGUAGES CXX)
find_package(cksim CONFIG REQUIRED)
add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE cksim::cksim)
