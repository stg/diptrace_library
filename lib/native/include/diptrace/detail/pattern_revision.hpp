#pragma once

#include <diptrace/conversion.hpp>
#include <span>
#include <array>

namespace diptrace::detail {
struct LibraryRevision {
    int version;
    bool categories, physical_geometry, mask_states, keep_pins, suppliers,
         variable_filename, drawing_pad_links, extended_fonts;
};
const LibraryRevision& pattern_lib_revision(int version, bool writing);
int pattern_asc_version(std::optional<int> version, bool writing = true);
struct LibraryApplication { std::string_view version; bool current_fields, drawing_pad_links, physical_font_width; };
const LibraryApplication& pattern_application(std::optional<std::string_view> version, std::string_view format = "asc");
struct XMLApplication {
    std::array<std::string, 4> parts;
    [[nodiscard]] int compare(const std::array<int, 4>& threshold) const;
};
struct LibraryXMLProfile { bool physical_font_width; bool catalogue_by_name; };
XMLApplication xml_application(std::string_view declaration, std::span<const std::array<int, 2>> families,
    const std::array<int, 4>& defaults, std::string_view family, std::string_view format);
LibraryXMLProfile pattern_xml_profile(std::string_view declaration);
LibraryXMLProfile library_xml_profile(std::string_view declaration, std::span<const std::array<int, 2>> families,
    const std::array<int, 4>& defaults, const std::array<int, 4>& physical_width_since,
    std::string_view family, std::string_view format);
bool library_xml_physical_width(std::string_view declaration, std::span<const std::array<int, 2>> families,
    const std::array<int, 4>& defaults, const std::array<int, 4>& since, std::string_view family, std::string_view format);
} // namespace diptrace::detail
