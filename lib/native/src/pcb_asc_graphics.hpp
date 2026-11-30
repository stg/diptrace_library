#pragma once

#include "pcb_asc_values.hpp"

#include <unordered_map>

namespace diptrace::detail::pcb_asc {

struct DrawingField {
    std::string_view model;
    std::u16string_view saved;
};

inline constexpr DrawingField drawing_picture_fields[]{
    {"PictureRaster", u"Picture_Raster"}, {"PictureTransparent", u"Picture_Transparent"},
    {"PictureWidth", u"Picture_Width"}, {"PictureHeight", u"Picture_Height"},
    {"PictureProportions", u"Picture_Proportions"}, {"PictureFlipped", u"Picture_Flipped"},
};

using GraphicKeys = std::unordered_map<std::int64_t, Node>;
struct GraphicReferences {
    std::span<const Node> layers, non_signals;
    const GraphicKeys& groups;
    const GraphicKeys& nets;
};

GraphicKeys read_board_drawings(LibraryImport&, Node board, std::optional<Reader>, const GraphicReferences&,
    const Diagnostics&);
GraphicKeys read_board_pours(LibraryImport&, Node board, std::optional<Reader>, const GraphicReferences&,
    const Diagnostics&);

} // namespace diptrace::detail::pcb_asc
