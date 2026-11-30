# Install the native preview without the older Python model or semantic codecs.
install(TARGETS _diptrace_native DESTINATION lib COMPONENT PythonNative)

set(runtime_files
    __init__.py
    component/__init__.py
    pattern/__init__.py
    pcb/__init__.py
    schematic/__init__.py
    native_api.py
    source_syntax.py
    common/__init__.py
    common/asc.py
    common/conversion.py
    common/document_families.py
    common/errors.py
    common/measurements.py
    common/numbers.py
    common/query.py
    common/source_tree.py
    common/syntax_values.py
    common/text/__init__.py
    common/text/windows_1252.py
    common/text/windows_1252.json
    common/xml.py
    common/xml_dialects.py
    common/xml_library_syntax.py
)
foreach(source IN LISTS runtime_files)
    get_filename_component(directory "${source}" DIRECTORY)
    if(directory)
        set(destination "lib/${directory}")
    else()
        set(destination lib)
    endif()
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/../${source}"
        DESTINATION "${destination}" COMPONENT PythonNative)
endforeach()
