# Copyright (c) 2026 Dr. Christian Klukas
# SPDX-License-Identifier: MIT
foreach(_name IN ITEMS grid parallel step stagger checkpoint sites random vector_ops points)
    add_executable(cksim_test_${_name} test_${_name}.cpp)
    target_link_libraries(cksim_test_${_name} PRIVATE cksim::cksim cksim_private_flags)
    target_include_directories(cksim_test_${_name} PRIVATE "${PROJECT_SOURCE_DIR}/examples/wave1d")
    # The tests check debug assertions too, whatever the build type.
    target_compile_options(cksim_test_${_name} PRIVATE -UNDEBUG)
    add_test(NAME ${_name} COMMAND cksim_test_${_name})
    set_tests_properties(${_name} PROPERTIES TIMEOUT 300)
endforeach()

# The code shown in docs/guide, which includes it by region.
if(TARGET cksim_guide)
    add_test(NAME guide COMMAND cksim_guide)
    set_tests_properties(guide PROPERTIES TIMEOUT 300)
endif()

# License lines in every source file, and one version number in CMakeLists.txt and CITATION.cff.
add_test(NAME metadata COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${PROJECT_SOURCE_DIR}" "-DVERSION=${PROJECT_VERSION}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/check_metadata.cmake")

# Installs, moves the prefix, then configures, builds and runs examples/consumer against it.
if(CKSIM_INSTALL AND NOT CKSIM_SANITIZE AND NOT CKSIM_SANITIZE_THREAD)
    add_test(NAME installed_consumer COMMAND "${CMAKE_COMMAND}"
        "-DBUILD=${PROJECT_BINARY_DIR}" "-DSOURCE=${PROJECT_SOURCE_DIR}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/install check"
        "-DCONFIG=$<CONFIG>" "-DGENERATOR=${CMAKE_GENERATOR}" "-DCXX=${CMAKE_CXX_COMPILER}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/install/check_install.cmake")
    set_tests_properties(installed_consumer PROPERTIES TIMEOUT 600)
endif()
