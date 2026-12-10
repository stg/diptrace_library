install(TARGETS _diptrace_native DESTINATION diptracelib COMPONENT PythonNative)

install(DIRECTORY ../python/diptracelib/ DESTINATION diptracelib COMPONENT PythonNative
    FILES_MATCHING PATTERN "*.py" PATTERN "*.json"
    PATTERN "__pycache__" EXCLUDE PATTERN "tests" EXCLUDE)
install(FILES ../../apps/__init__.py DESTINATION diptracelib/apps COMPONENT PythonNative)
install(FILES ../../apps/common/__init__.py ../../apps/common/cli.py
    DESTINATION diptracelib/apps/common COMPONENT PythonNative)
install(DIRECTORY ../../apps/diptrace_git/ DESTINATION diptracelib/apps/diptrace_git
    COMPONENT PythonNative
    FILES_MATCHING PATTERN "*.py"
    PATTERN "__pycache__" EXCLUDE PATTERN "tests" EXCLUDE)

set(diptrace_git_manual_dir "${CMAKE_CURRENT_BINARY_DIR}/git-manual")
set(diptrace_git_html "${diptrace_git_manual_dir}/git-diptrace.html")
set(diptrace_git_man "${diptrace_git_manual_dir}/git-diptrace.1")
add_custom_command(
    OUTPUT "${diptrace_git_html}" "${diptrace_git_man}"
    COMMAND "${Python_EXECUTABLE}" -m apps.diptrace_git.manual "${diptrace_git_manual_dir}"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    DEPENDS ../../apps/diptrace_git/manual.py ../../apps/diptrace_git/arguments.py ../../apps/common/cli.py
    VERBATIM)
add_custom_target(diptrace_git_manual DEPENDS "${diptrace_git_html}" "${diptrace_git_man}")
add_dependencies(_diptrace_native diptrace_git_manual)
install(FILES "${diptrace_git_html}" DESTINATION diptracelib/apps/diptrace_git COMPONENT PythonNative)
set(diptrace_man_dir share/man/man1)
if(SKBUILD_DATA_DIR)
    set(diptrace_man_dir "${SKBUILD_DATA_DIR}/${diptrace_man_dir}")
endif()
install(FILES "${diptrace_git_man}" DESTINATION "${diptrace_man_dir}" COMPONENT PythonNative)
