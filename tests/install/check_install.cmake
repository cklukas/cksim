# Copyright (c) 2026 Dr. Christian Klukas
# SPDX-License-Identifier: MIT
# cmake -DBUILD=... -DSOURCE=... -DWORK=... -DCONFIG=... -DGENERATOR=... -DCXX=... -P check_install.cmake
function(run)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "${ARGN}\nexit ${code}\n${out}\n${err}")
    endif()
    set(run_output "${out}" PARENT_SCOPE)
endfunction()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
run("${CMAKE_COMMAND}" --install "${BUILD}" --config "${CONFIG}" --prefix "${WORK}/first prefix")
file(RENAME "${WORK}/first prefix" "${WORK}/moved prefix")   # the path contains a space on purpose

file(GLOB_RECURSE installed "${WORK}/moved prefix/*/licenses/cksim/LICENSE")
if(NOT installed)
    message(FATAL_ERROR "the license was not installed")
endif()

# No absolute path of this machine may be left in the package.
file(GLOB_RECURSE package "${WORK}/moved prefix/*.cmake")
if(NOT package)
    message(FATAL_ERROR "no CMake package was installed")
endif()
foreach(f IN LISTS package)
    file(READ "${f}" text)
    foreach(place IN ITEMS "${SOURCE}" "${BUILD}" "${WORK}")
        string(FIND "${text}" "${place}" at)
        if(NOT at EQUAL -1)
            message(FATAL_ERROR "${f} contains ${place}")
        endif()
    endforeach()
endforeach()

file(COPY "${SOURCE}/examples/consumer" DESTINATION "${WORK}")
run("${CMAKE_COMMAND}" -S "${WORK}/consumer" -B "${WORK}/consumer build" -G "${GENERATOR}"
    "-DCMAKE_CXX_COMPILER=${CXX}" "-DCMAKE_BUILD_TYPE=${CONFIG}" "-DCMAKE_PREFIX_PATH=${WORK}/moved prefix"
    -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF)
file(STRINGS "${WORK}/consumer build/CMakeCache.txt" found REGEX "^cksim_DIR:")
string(FIND "${found}" "${WORK}/moved prefix" at)
if(at EQUAL -1)
    message(FATAL_ERROR "another cksim was found: ${found}")
endif()
run("${CMAKE_COMMAND}" --build "${WORK}/consumer build" --config "${CONFIG}")
find_program(consumer NAMES consumer PATHS "${WORK}/consumer build" "${WORK}/consumer build/${CONFIG}" NO_DEFAULT_PATH REQUIRED)
execute_process(COMMAND "${consumer}" WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE code OUTPUT_VARIABLE out)
message(STATUS "${out}")
if(NOT code EQUAL 0)
    message(FATAL_ERROR "the consumer failed")
endif()
file(REMOVE_RECURSE "${WORK}")
