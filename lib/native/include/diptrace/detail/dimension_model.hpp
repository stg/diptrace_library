#pragma once

#include <diptrace/validation.hpp>

namespace diptrace::detail {

// Each side uses AttachmentN, AttachmentContainerN and nullable AnchorN.
// Valid attachments own one target identity: pad/hole/drawing/terminal/vertex.
// AnchorN is an independent fixed anchor code only for non-vertex targets.
// An unavailable child can retain its known container identity and selectors
// without retaining a second position for a resolved relationship.
// Connected/Object/SubObject/Point are calculated serialization-facing views.
void declare_dimension_endpoints(RecordDefinition& row, std::string_view pad_type,
    std::string_view hole_type, std::string_view drawing_type, std::int64_t position_offset,
    std::string_view pattern_type = "Pattern");
void validate_dimension(const ValidationView& view, const Record& source);
void validate_dimension_attachment_1(const ValidationView& view, const Record& source, const Record& target);
void validate_dimension_attachment_2(const ValidationView& view, const Record& source, const Record& target);
void validate_dimension_container_1(const ValidationView& view, const Record& source, const Record& target);
void validate_dimension_container_2(const ValidationView& view, const Record& source, const Record& target);
Value dimension_selection(const Record& source, const ComputedField& field);

} // namespace diptrace::detail
