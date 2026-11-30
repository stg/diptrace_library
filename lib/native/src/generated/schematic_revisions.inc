// Generated from the schematic format revision declarations.
#pragma once

#include <array>
#include <string_view>

namespace diptrace::detail {
inline constexpr int dch_input_versions[] = {29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52};
inline constexpr int dch_output_versions[] = {46, 47, 48, 49, 50, 51, 52};
inline constexpr int dch_default_output_version = 46;
inline constexpr int schematic_asc_input_versions[] = {46};
inline constexpr int schematic_asc_output_versions[] = {46};
inline constexpr int schematic_asc_default_output_version = 46;
inline constexpr std::array<int, 2> schematic_xml_input_families[] = {{4, 3}, {4, 9}, {5, 2}, {5, 3}};
inline constexpr std::array<int, 4> schematic_xml_default_input = {4, 3, 0, 5};
inline constexpr std::array<int, 4> schematic_xml_physical_width_since = {5, 3, 5, 0};
struct SchematicXmlRevision { int schema; std::string_view declaration; };
inline constexpr SchematicXmlRevision schematic_xml_output_versions[] = {{46, "4.3.0.5"}, {47, "4.9.5.0"}, {48, "4.9.5.0"}, {49, "5.2.0.1"}, {50, "5.2.0.1"}, {51, "5.2.0.1"}, {52, "5.3.5.1"}};
inline constexpr int schematic_xml_default_output_version = 46;
} // namespace diptrace::detail
