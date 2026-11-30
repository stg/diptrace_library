#pragma once

#include <diptrace/detail/xml_fields.hpp>
#include <diptrace/units.hpp>
#include <diptrace/value.hpp>

namespace diptrace::detail {

// Standalone styles use full defaults and are scaled with their catalogue.
// Placed pads overlay only supplied fields, except the two custom adjustments.
std::vector<NamedValue> read_xml_pad_mask(XMLFields&, std::optional<LengthScale> placement_units = {});

} // namespace diptrace::detail
