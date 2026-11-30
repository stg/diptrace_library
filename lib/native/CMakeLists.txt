# All sources in this directory, including tests, use UTF8. Keep this build
# setting local rather than imposing a source encoding on library consumers.
if(MSVC)
    add_compile_options(/utf-8)
endif()

# Prefer a current installed parser; otherwise build one pinned upstream
# release. FetchContent sources/build products stay in the caller's build tree.
set(diptrace_bundled_expat OFF)
set(diptrace_installed_expat EXPAT::EXPAT)
find_package(ZLIB REQUIRED)
find_package(EXPAT 2.10 QUIET)
if(NOT EXPAT_FOUND)
    enable_language(C)
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    set(EXPAT_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    set(EXPAT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(EXPAT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(EXPAT_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(EXPAT_BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
    set(EXPAT_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(EXPAT_CHAR_TYPE char CACHE STRING "" FORCE)
    set(EXPAT_MSVC_STATIC_CRT OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(expat
        URL https://github.com/libexpat/libexpat/releases/download/R_2_10_0/expat-2.10.0.tar.gz
        URL_HASH SHA256=5466a341f9c692ef7a958a6881311be597f8e1ce345984cf78414f54793dea4c)
    FetchContent_MakeAvailable(expat)
    set_target_properties(expat PROPERTIES POSITION_INDEPENDENT_CODE ON)
    add_library(EXPAT::EXPAT ALIAS expat)
    set(diptrace_bundled_expat ON)
    set(diptrace_installed_expat expat::expat)
endif()

add_library(diptrace_core STATIC
    src/wire.cpp src/numeric.cpp src/library_output.cpp src/record_pool.cpp src/model.cpp src/value.cpp src/asc.cpp src/xml.cpp src/xml_input.cpp src/xml_fields.cpp src/library_xml_input.cpp src/xml_footprint_input.cpp src/unicode.cpp src/units.cpp
    src/catalogue_codec.cpp src/library_selections.cpp src/library_import.cpp src/geometry.cpp src/design_geometry.cpp src/refdes.cpp src/formats.cpp src/io.cpp src/query.cpp src/unit_view.cpp src/path_variables.cpp
    src/footprint_model.cpp src/text.cpp src/text_model.cpp src/dimension_model.cpp src/pattern.cpp src/schematic.cpp
    src/generated/schematic_library.cpp src/generated/schematic_layout.cpp src/generated/schematic_simulation.cpp
    src/generated/schematic_design.cpp src/generated/schematic_defaults.cpp src/schematic_dch_input.cpp
    src/binary_grid_input.cpp src/binary_grid_output.cpp src/binary_dimension_input.cpp
    src/pcb.cpp src/pcb_dip_input.cpp src/pcb_dip_placements.cpp src/pcb_dip_electrical.cpp src/pcb_dip_layout.cpp
    src/pcb_asc_input.cpp src/pcb_asc_output.cpp src/pcb_asc_placement_input.cpp src/pcb_asc_placement_output.cpp
    src/pcb_asc_routes.cpp src/pcb_asc_pairs.cpp src/pcb_asc_graphics.cpp src/pcb_asc_cache.cpp
    src/pcb_asc_cache_footprint.cpp src/pcb_asc_cache_output.cpp
    src/pcb_xml_input.cpp src/pcb_xml_settings.cpp src/pcb_xml_rules.cpp src/pcb_xml_graphics.cpp src/pcb_xml_fills.cpp src/pcb_xml_library.cpp
    src/pcb_xml_placement.cpp src/pcb_xml_placement_links.cpp src/pcb_xml_pad_options.cpp src/pcb_xml_electrical.cpp src/pcb_xml_routes.cpp src/pcb_xml_pairs.cpp
    src/pcb_xml_connections.cpp src/pcb_xml_checks.cpp src/pcb_xml_dimensions.cpp src/pcb_xml_tables.cpp src/pcb_xml_output.cpp
    src/pcb_xml_output_graphics.cpp src/pcb_xml_output_resources.cpp src/pcb_xml_output_routing.cpp
    src/pcb_xml_output_placement.cpp
    src/pcb_import_routes.cpp src/pcb_import_pairs.cpp src/pcb_import_placement.cpp src/pcb_import_frame.cpp
    src/pad_defaults.cpp src/pcb_static_via.cpp
    src/pcb_dip_copper.cpp src/pcb_dip_dimensions.cpp src/pcb_dip_checks.cpp src/pcb_dip_settings.cpp
    src/pcb_dip_metadata.cpp src/pcb_dip_cache.cpp src/pcb_dip_pairs.cpp
    src/pcb_dip_length.cpp src/pcb_dip_modern_geometry.cpp src/pcb_dip_frames.cpp src/pcb_dip_legacy_markings.cpp src/pcb_dip_output.cpp
    src/pcb_dip_output_routing.cpp
    src/pcb_dip_output_placement.cpp src/pcb_dip_placement_frame.cpp src/pcb_dip_caption_output.cpp
    src/pcb_dip_output_board.cpp src/pcb_dip_output_settings.cpp
    src/pcb_dip_output_cache.cpp src/pcb_dip_output_project.cpp
    src/schematic_asc_read.cpp src/schematic_asc_topology.cpp src/schematic_asc_symbols.cpp src/schematic_asc_footprint.cpp
    src/schematic_asc_cache.cpp src/schematic_asc_simulation.cpp
    src/schematic_asc_output.cpp src/schematic_asc_output_topology.cpp src/schematic_asc_output_drawings.cpp
    src/schematic_asc_output_symbols.cpp src/schematic_marking_layout.cpp src/schematic_label_output.cpp
    src/schematic_asc_output_footprints.cpp src/schematic_footprint_projection.cpp
    src/schematic_asc_output_cache.cpp
    src/schematic_xml_input.cpp src/xml_grid_input.cpp src/schematic_xml_topology.cpp src/schematic_xml_drawings.cpp
    src/schematic_xml_library.cpp
    src/schematic_xml_placement.cpp
    src/schematic_xml_output.cpp src/schematic_xml_output_layout.cpp src/xml_grid_output.cpp src/schematic_xml_output_topology.cpp
    src/schematic_xml_output_drawings.cpp src/schematic_xml_output_library.cpp src/xml_catalog_output.cpp
    src/xml_cached_symbol.cpp
    src/xml_symbol_input.cpp
    src/xml_symbol_output.cpp
    src/schematic_saved_routes.cpp src/schematic_simulation_output.cpp src/schematic_visibility.cpp
    src/schematic_dch_output.cpp src/schematic_output_keys.cpp src/schematic_output_records.cpp
    src/schematic_dch_output_topology.cpp src/schematic_dch_output_layout.cpp src/schematic_dch_output_cache.cpp
    src/schematic_dch_output_drawings.cpp src/schematic_dch_output_project.cpp
    src/schematic_dch_footprint.cpp src/schematic_dch_sheet.cpp src/schematic_dch_topology.cpp src/schematic_routes.cpp src/schematic_route_import.cpp src/schematic_short_junctions.cpp
    src/schematic_dch_layout.cpp src/schematic_dch_cache.cpp src/schematic_dch_drawings.cpp src/schematic_dch_project.cpp
    src/schematic_dch_simulation.cpp src/schematic_dch_recent.cpp src/schematic_dch_labels.cpp
    src/schematic_dch_geometry.cpp src/schematic_symbol_text.cpp src/schematic_hierarchy.cpp
    src/component.cpp src/component_input.cpp src/component_xml_resources.cpp src/component_elixml_read.cpp src/component_elixml_write.cpp src/component_asc_read.cpp src/component_asc_write.cpp
    src/component_eli_read.cpp src/component_eli_write.cpp src/symbol_model.cpp
    src/binary_footprint_input.cpp src/binary_footprint_output.cpp src/asc_footprint_input.cpp src/asc_field_output.cpp src/asc_footprint_output.cpp
    src/pattern_revision.cpp src/pattern_lib_write.cpp src/pattern_lib_read.cpp src/pattern_asc_write.cpp src/pattern_asc_read.cpp src/xml_footprint_output.cpp src/pattern_libxml_write.cpp src/pattern_libxml_read.cpp src/asc_pad.cpp)
add_library(diptrace::core ALIAS diptrace_core)
target_compile_features(diptrace_core PUBLIC cxx_std_20)
target_link_libraries(diptrace_core PRIVATE
    ZLIB::ZLIB
    $<BUILD_INTERFACE:EXPAT::EXPAT>
    $<INSTALL_INTERFACE:${diptrace_installed_expat}>)
set_target_properties(diptrace_core PROPERTIES
    EXPORT_NAME core
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON)
target_include_directories(diptrace_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

if(MSVC)
    target_compile_options(diptrace_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(diptrace_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

option(DIPTRACE_BUILD_EXAMPLES "Build experimental C++ editing examples" OFF)
if(DIPTRACE_BUILD_EXAMPLES)
    add_executable(diptrace_native_pattern_edit ../../examples/pattern/native_edit.cpp)
    target_link_libraries(diptrace_native_pattern_edit PRIVATE diptrace::core)
    add_executable(diptrace_native_component_edit ../../examples/component/native_edit.cpp)
    target_link_libraries(diptrace_native_component_edit PRIVATE diptrace::core)
    add_executable(diptrace_native_schematic_edit ../../examples/schematic/native_edit.cpp)
    target_link_libraries(diptrace_native_schematic_edit PRIVATE diptrace::core)
    add_executable(diptrace_native_pcb_edit ../../examples/pcb/native_edit.cpp)
    target_link_libraries(diptrace_native_pcb_edit PRIVATE diptrace::core)
    if(BUILD_TESTING)
        add_test(NAME diptrace_native_pattern_edit COMMAND diptrace_native_pattern_edit)
        add_test(NAME diptrace_native_component_edit COMMAND diptrace_native_component_edit)
        add_test(NAME diptrace_native_schematic_edit COMMAND diptrace_native_schematic_edit)
        add_test(NAME diptrace_native_pcb_edit COMMAND diptrace_native_pcb_edit)
    endif()
endif()

option(DIPTRACE_SYSTEM_FONTS "Build the portable FreeType/HarfBuzz measurement provider" OFF)
if(DIPTRACE_SYSTEM_FONTS)
    set(THREADS_PREFER_PTHREAD_FLAG ON)
    find_package(Threads REQUIRED)
    find_package(Freetype 2.11 REQUIRED)
    find_package(harfbuzz CONFIG REQUIRED)
    add_library(diptrace_fonts STATIC src/font_service.cpp)
    add_library(diptrace::fonts ALIAS diptrace_fonts)
    target_link_libraries(diptrace_fonts PUBLIC diptrace::core PRIVATE Freetype::Freetype harfbuzz::harfbuzz Threads::Threads)
    target_compile_features(diptrace_fonts PUBLIC cxx_std_20)
    set_target_properties(diptrace_fonts PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
    set_target_properties(diptrace_fonts PROPERTIES EXPORT_NAME fonts)
    if(MSVC)
        target_compile_options(diptrace_fonts PRIVATE /W4 /permissive-)
    else()
        target_compile_options(diptrace_fonts PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(BUILD_TESTING)
        add_executable(diptrace_font_service_tests tests/font_service_tests.cpp)
        target_link_libraries(diptrace_font_service_tests PRIVATE diptrace::fonts)
        add_test(NAME diptrace_font_service COMMAND diptrace_font_service_tests)
    endif()
endif()

if(DIPTRACE_INSTALL_CPP)
    include(cmake/install.cmake)
endif()

if(BUILD_TESTING)
    add_executable(diptrace_schematic_model_tests tests/schematic_model_tests.cpp)
    target_link_libraries(diptrace_schematic_model_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_schematic_model COMMAND diptrace_schematic_model_tests)
    add_executable(diptrace_schematic_xml_tests tests/schematic_xml_tests.cpp)
    target_link_libraries(diptrace_schematic_xml_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_schematic_xml COMMAND diptrace_schematic_xml_tests)
    add_executable(diptrace_pcb_dip_tests tests/pcb_dip_tests.cpp)
    target_link_libraries(diptrace_pcb_dip_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_pcb_dip_preamble COMMAND diptrace_pcb_dip_tests)
    add_executable(diptrace_pcb_xml_tests tests/pcb_xml_tests.cpp)
    target_link_libraries(diptrace_pcb_xml_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_pcb_xml_board COMMAND diptrace_pcb_xml_tests)
    add_executable(diptrace_pcb_asc_tests tests/pcb_asc_tests.cpp)
    target_link_libraries(diptrace_pcb_asc_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_pcb_asc_board COMMAND diptrace_pcb_asc_tests)
    add_executable(diptrace_formats_tests tests/formats_tests.cpp)
    target_link_libraries(diptrace_formats_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_formats COMMAND diptrace_formats_tests)
    add_executable(diptrace_query_tests tests/query_tests.cpp)
    target_link_libraries(diptrace_query_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_query COMMAND diptrace_query_tests)
    add_executable(diptrace_unit_view_tests tests/unit_view_tests.cpp)
    target_link_libraries(diptrace_unit_view_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_unit_views COMMAND diptrace_unit_view_tests)
    add_executable(diptrace_refdes_tests tests/refdes_tests.cpp)
    target_link_libraries(diptrace_refdes_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_refdes COMMAND diptrace_refdes_tests)
    add_executable(diptrace_component_xml_footprint_tests tests/component_xml_footprint_tests.cpp)
    target_link_libraries(diptrace_component_xml_footprint_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_component_xml_footprints COMMAND diptrace_component_xml_footprint_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/../component/tests/fixtures")
    add_executable(diptrace_component_asc_tests tests/component_asc_tests.cpp)
    target_link_libraries(diptrace_component_asc_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_component_asc COMMAND diptrace_component_asc_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/../component/tests/fixtures")
    add_executable(diptrace_component_eli_tests tests/component_eli_tests.cpp)
    target_link_libraries(diptrace_component_eli_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_component_eli COMMAND diptrace_component_eli_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/../component/tests/fixtures")
    add_executable(diptrace_component_model_tests tests/component_model_tests.cpp)
    target_link_libraries(diptrace_component_model_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_component_model COMMAND diptrace_component_model_tests)
    add_executable(diptrace_indexed_choice_tests tests/indexed_choice_tests.cpp)
    target_link_libraries(diptrace_indexed_choice_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_indexed_choices COMMAND diptrace_indexed_choice_tests)
    add_executable(diptrace_ancestor_property_tests tests/ancestor_property_tests.cpp)
    target_link_libraries(diptrace_ancestor_property_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_ancestor_properties COMMAND diptrace_ancestor_property_tests)
    add_executable(diptrace_pattern_xml_read_tests tests/pattern_xml_read_tests.cpp)
    target_link_libraries(diptrace_pattern_xml_read_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_pattern_xml_read COMMAND diptrace_pattern_xml_read_tests)
    add_executable(diptrace_library_xml_input_tests tests/library_xml_input_tests.cpp)
    target_link_libraries(diptrace_library_xml_input_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_library_xml_input COMMAND diptrace_library_xml_input_tests)
    add_executable(diptrace_xml_input_tests tests/xml_input_tests.cpp)
    target_link_libraries(diptrace_xml_input_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_xml_input COMMAND diptrace_xml_input_tests)
    add_executable(diptrace_pattern_xml_tests tests/pattern_xml_tests.cpp)
    target_link_libraries(diptrace_pattern_xml_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_pattern_xml COMMAND diptrace_pattern_xml_tests)
    add_executable(diptrace_xml_tests tests/xml_tests.cpp)
    target_link_libraries(diptrace_xml_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_xml COMMAND diptrace_xml_tests)
    add_executable(diptrace_wire_tests tests/wire_tests.cpp)
    target_link_libraries(diptrace_wire_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_wire COMMAND diptrace_wire_tests)
    add_executable(diptrace_record_pool_tests tests/record_pool_tests.cpp)
    target_link_libraries(diptrace_record_pool_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_record_pool COMMAND diptrace_record_pool_tests)
    add_executable(diptrace_record_pool_failure_tests tests/record_pool_failure_tests.cpp)
    target_link_libraries(diptrace_record_pool_failure_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_record_pool_failures COMMAND diptrace_record_pool_failure_tests)
    add_executable(diptrace_model_tests tests/model_tests.cpp)
    target_link_libraries(diptrace_model_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_model COMMAND diptrace_model_tests)
    add_executable(diptrace_reference_tests tests/reference_tests.cpp)
    target_link_libraries(diptrace_reference_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_references COMMAND diptrace_reference_tests)
    add_executable(diptrace_tuple_tests tests/tuple_tests.cpp)
    target_link_libraries(diptrace_tuple_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_tuples COMMAND diptrace_tuple_tests)
    add_executable(diptrace_asc_tests tests/asc_tests.cpp)
    target_link_libraries(diptrace_asc_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_asc COMMAND diptrace_asc_tests)
    add_executable(diptrace_assembly_tests tests/assembly_tests.cpp)
    target_link_libraries(diptrace_assembly_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_assembly COMMAND diptrace_assembly_tests)
    add_executable(diptrace_catalogue_tests tests/catalogue_codec_tests.cpp)
    target_link_libraries(diptrace_catalogue_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_catalogue COMMAND diptrace_catalogue_tests)
    add_executable(diptrace_selection_tests tests/selection_tests.cpp)
    target_link_libraries(diptrace_selection_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_selections COMMAND diptrace_selection_tests)
    add_executable(diptrace_geometry_tests tests/geometry_tests.cpp)
    target_link_libraries(diptrace_geometry_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_geometry COMMAND diptrace_geometry_tests)
    add_executable(diptrace_domain_tests tests/domain_tests.cpp)
    target_link_libraries(diptrace_domain_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_domains COMMAND diptrace_domain_tests)
    add_executable(diptrace_footprint_model_tests tests/footprint_model_tests.cpp)
    target_link_libraries(diptrace_footprint_model_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_footprint_model COMMAND diptrace_footprint_model_tests)
    add_executable(diptrace_text_tests tests/text_tests.cpp)
    target_link_libraries(diptrace_text_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_text COMMAND diptrace_text_tests)
    add_executable(diptrace_dimension_model_tests tests/dimension_model_tests.cpp)
    target_link_libraries(diptrace_dimension_model_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_dimension_model COMMAND diptrace_dimension_model_tests)
    add_executable(diptrace_pattern_model_tests tests/pattern_model_tests.cpp)
    target_link_libraries(diptrace_pattern_model_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_pattern_model COMMAND diptrace_pattern_model_tests)
    add_executable(diptrace_pattern_lib_tests tests/pattern_lib_tests.cpp)
    target_link_libraries(diptrace_pattern_lib_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_pattern_lib COMMAND diptrace_pattern_lib_tests)
    add_executable(diptrace_legacy_pattern_lib_tests tests/legacy_pattern_lib_tests.cpp)
    target_link_libraries(diptrace_legacy_pattern_lib_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_legacy_pattern_lib COMMAND diptrace_legacy_pattern_lib_tests)
    add_executable(diptrace_pattern_asc_tests tests/pattern_asc_tests.cpp)
    target_link_libraries(diptrace_pattern_asc_tests PRIVATE diptrace::core)
    add_test(NAME diptrace_pattern_asc COMMAND diptrace_pattern_asc_tests)
endif()
