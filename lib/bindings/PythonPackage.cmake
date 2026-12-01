install(TARGETS _diptrace_native DESTINATION diptracelib COMPONENT PythonNative)

install(DIRECTORY ../python/diptracelib/ DESTINATION diptracelib COMPONENT PythonNative
    FILES_MATCHING PATTERN "*.py" PATTERN "*.json"
    PATTERN "__pycache__" EXCLUDE PATTERN "tests" EXCLUDE)
install(DIRECTORY ../../apps/ DESTINATION diptracelib/apps COMPONENT PythonNative
    FILES_MATCHING PATTERN "*.py"
    PATTERN "__pycache__" EXCLUDE PATTERN "tests" EXCLUDE)
