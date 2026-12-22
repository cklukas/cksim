# Copyright (c) 2026 Dr. Christian Klukas. All rights reserved.
add_executable(cksim_guide main.cpp)
target_link_libraries(cksim_guide PRIVATE cksim::cksim cksim_private_flags)
target_include_directories(cksim_guide PRIVATE "${PROJECT_SOURCE_DIR}/examples/wave1d")
