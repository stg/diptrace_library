#pragma once

#include <diptrace/detail/text_model.hpp>
#include <diptrace/formats.hpp>
#include <diptrace/model.hpp>

namespace diptrace::detail {

struct GeneratedPcbMarking {
    std::string component;
    std::int64_t layer, mode;
    std::u16string text, font_family;
    CaptionAnchor anchor;
    geometry::Point shift;
    double font_size, font_width, font_scale;
    bool vector_font, monospaced;
};

struct ComparisonProjection {
    // Build an independent comparison view of reported disabled omissions.
    static Document without_disabled(const Document& source, std::span<const std::string> paths);
    // Measure the markings generated in the selected PCB output frame.
    static std::vector<GeneratedPcbMarking> pcb_markings(const Document&, std::span<const std::string> paths,
                                                         const text::Layout* layout, Format format = Format::dip,
                                                         int dip_version = 0);
    static std::vector<std::pair<std::string, geometry::Point>> pcb_dip_marking_positions(
        const Document&, std::span<const std::string> paths, const text::Layout* layout, int version);
};

} // namespace diptrace::detail
