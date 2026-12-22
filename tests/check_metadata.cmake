# Copyright (c) 2026 Dr. Christian Klukas
# SPDX-License-Identifier: MIT
# cmake -DSOURCE=... -DVERSION=... -P check_metadata.cmake
file(STRINGS "${SOURCE}/CITATION.cff" cited REGEX "^version: ")
if(NOT cited STREQUAL "version: ${VERSION}")
    message(FATAL_ERROR "CITATION.cff has '${cited}', CMakeLists.txt has ${VERSION}")
endif()

set(files "${SOURCE}/CMakeLists.txt" "${SOURCE}/CITATION.cff" "${SOURCE}/ckdocs.yml" "${SOURCE}/.ckgit/ci.yml"
    "${SOURCE}/.github/workflows/ci.yml" "${SOURCE}/.github/workflows/macos.yml" "${SOURCE}/.github/workflows/pages.yml")
foreach(dir IN ITEMS benchmarks cmake examples include src tests)
    file(GLOB_RECURSE found "${SOURCE}/${dir}/*.hpp" "${SOURCE}/${dir}/*.cpp" "${SOURCE}/${dir}/*.txt"
        "${SOURCE}/${dir}/*.cmake" "${SOURCE}/${dir}/*.cmake.in")
    list(APPEND files ${found})
endforeach()
list(LENGTH files count)
if(count LESS 40)
    message(FATAL_ERROR "only ${count} source files found")
endif()
foreach(f IN LISTS files)
    file(STRINGS "${f}" head LIMIT_COUNT 2)
    if(NOT head MATCHES "^(#|//) Copyright \\(c\\) [0-9]+ [^;]+;(#|//) SPDX-License-Identifier: MIT$")
        message(FATAL_ERROR "${f} does not start with the copyright and license lines")
    endif()
endforeach()
message(STATUS "${count} files carry the license lines, version ${VERSION}")
