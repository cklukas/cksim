# Copyright (c) 2026 Dr. Christian Klukas. All rights reserved.
add_executable(cksim_benchmark main.cpp)
target_link_libraries(cksim_benchmark PRIVATE cksim::cksim cksim_private_flags)
target_include_directories(cksim_benchmark PRIVATE "${PROJECT_SOURCE_DIR}/examples/wave1d")
