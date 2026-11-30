cmake_minimum_required(VERSION 3.20)
project(diptrace_core VERSION 0.1.0 LANGUAGES CXX)

# The native core has no Python or operating-system dependency. Python bindings
# are a separate target as the model and adapters migrate to this backend.
include(CTest)
set(_diptrace_install_default OFF)
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(_diptrace_install_default ON)
endif()
option(DIPTRACE_INSTALL_CPP "Install the native C++ library and public headers" ${_diptrace_install_default})
add_subdirectory(lib/native)

option(DIPTRACE_BUILD_PYTHON "Build the experimental Python bindings" OFF)
if(DIPTRACE_BUILD_PYTHON)
    add_subdirectory(lib/bindings)
endif()
