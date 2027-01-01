#pragma once

#include <diptrace/detail/xml_fields.hpp>
#include <diptrace/units.hpp>
#include <diptrace/value.hpp>

namespace diptrace::detail {

struct XmlPadSegmentLength {
    const char* attribute;
    std::string_view field;
    double default_length;
};

inline constexpr XmlPadSegmentLength xml_pad_segment_lengths[]{
    {"Segment_EdgeGap", "PadMask_EdgeGap", .9},
    {"Segment_Gap", "PadMask_SegmentGap", .6},
    {"Segment_Side", "PadMask_SegmentSide", 3.},
};

// Standalone styles use full defaults and are scaled with their catalogue.
// Placed pads overlay only supplied fields, except the two custom adjustments.
std::vector<NamedValue> read_xml_pad_mask(XMLFields&, std::optional<LengthScale> placement_units = {});

} // namespace diptrace::detail
