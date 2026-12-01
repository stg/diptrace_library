find_package(Python 3.12 REQUIRED COMPONENTS Interpreter Development.Module)
find_package(nanobind CONFIG QUIET)
if(NOT nanobind_FOUND)
    # A custom dependency prefix can omit the selected interpreter's packages.
    execute_process(COMMAND "${Python_EXECUTABLE}" -m nanobind --cmake_dir
        OUTPUT_VARIABLE _diptrace_nanobind_dir OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    find_package(nanobind CONFIG REQUIRED HINTS "${_diptrace_nanobind_dir}")
endif()

nanobind_add_module(_diptrace_native module.cpp)
target_compile_features(_diptrace_native PRIVATE cxx_std_20)
target_link_libraries(_diptrace_native PRIVATE diptrace::core)
if(TARGET diptrace::fonts)
    target_link_libraries(_diptrace_native PRIVATE diptrace::fonts)
    target_compile_definitions(_diptrace_native PRIVATE DIPTRACE_BINDING_FONTS)
endif()
set_target_properties(_diptrace_native PROPERTIES CXX_EXTENSIONS OFF)
install(TARGETS _diptrace_native DESTINATION diptracelib COMPONENT Python)
include(PythonPackage.cmake)

if(BUILD_TESTING)
    add_test(NAME diptrace_python_editing COMMAND "${Python_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/editing.py" "$<TARGET_FILE_DIR:_diptrace_native>"
        "${CMAKE_CXX_COMPILER}")
    add_test(NAME diptrace_python_facade COMMAND "${Python_EXECUTABLE}" -I -B
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/facade.py" "${CMAKE_COMMAND}" "${PROJECT_BINARY_DIR}" "$<CONFIG>"
        "$<TARGET_FILE_DIR:_diptrace_native>" "${CMAKE_CXX_COMPILER}"
        WORKING_DIRECTORY "${PROJECT_BINARY_DIR}")
endif()
