include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(diptrace_cmake_dir "${CMAKE_INSTALL_LIBDIR}/cmake/diptrace")
target_include_directories(diptrace_core PUBLIC $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
install(TARGETS diptrace_core EXPORT diptraceCoreTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(EXPORT diptraceCoreTargets NAMESPACE diptrace:: DESTINATION "${diptrace_cmake_dir}")
install(DIRECTORY include/diptrace DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    FILES_MATCHING PATTERN "*.hpp" PATTERN "detail" EXCLUDE)

if(TARGET diptrace_fonts)
    install(TARGETS diptrace_fonts EXPORT diptraceFontTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
    install(EXPORT diptraceFontTargets NAMESPACE diptrace:: DESTINATION "${diptrace_cmake_dir}")
endif()

install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" "${PROJECT_SOURCE_DIR}/licenses/Unicode.txt"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/diptrace")
if(diptrace_bundled_expat)
    install(FILES "${expat_SOURCE_DIR}/COPYING" DESTINATION "${CMAKE_INSTALL_DATADIR}/diptrace" RENAME Expat.txt)
endif()

configure_package_config_file(cmake/diptraceConfig.cmake.in "${CMAKE_CURRENT_BINARY_DIR}/diptraceConfig.cmake"
    INSTALL_DESTINATION "${diptrace_cmake_dir}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/diptraceConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}" COMPATIBILITY SameMinorVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/diptraceConfig.cmake" "${CMAKE_CURRENT_BINARY_DIR}/diptraceConfigVersion.cmake"
    DESTINATION "${diptrace_cmake_dir}")
