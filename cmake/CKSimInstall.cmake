# Copyright (c) 2026 Dr. Christian Klukas
# SPDX-License-Identifier: MIT
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# Relative directories keep the package relocatable.
foreach(_dir IN ITEMS CMAKE_INSTALL_INCLUDEDIR CMAKE_INSTALL_LIBDIR)
    if(IS_ABSOLUTE "${${_dir}}" OR "${${_dir}}" MATCHES "(^|/)\\.\\.(/|$)")
        message(FATAL_ERROR "${_dir} must stay relative to the cksim installation prefix")
    endif()
endforeach()
unset(_dir)

set(_cksim_package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/cksim")
install(TARGETS cksim EXPORT cksimTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(DIRECTORY "${PROJECT_SOURCE_DIR}/include/cksim" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    FILES_MATCHING PATTERN "*.hpp")
# The license asks for its text to stay with every copy.
install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/cksim")
install(EXPORT cksimTargets NAMESPACE cksim:: DESTINATION "${_cksim_package_dir}")
configure_package_config_file(
    "${PROJECT_SOURCE_DIR}/cmake/cksimConfig.cmake.in"
    "${PROJECT_BINARY_DIR}/cksimConfig.cmake"
    INSTALL_DESTINATION "${_cksim_package_dir}")
# A development package promises nothing across versions.
write_basic_package_version_file("${PROJECT_BINARY_DIR}/cksimConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}" COMPATIBILITY ExactVersion)
install(FILES
    "${PROJECT_BINARY_DIR}/cksimConfig.cmake"
    "${PROJECT_BINARY_DIR}/cksimConfigVersion.cmake"
    DESTINATION "${_cksim_package_dir}")
unset(_cksim_package_dir)
