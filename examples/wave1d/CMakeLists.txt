# Copyright (c) 2026 Dr. Christian Klukas
# SPDX-License-Identifier: MIT
add_executable(cksim_wave1d main.cpp)
target_link_libraries(cksim_wave1d PRIVATE cksim::cksim cksim_private_flags)
