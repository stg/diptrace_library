#pragma once

#include "schematic_label_output.hpp"

#include <diptrace/record.hpp>
#include <diptrace/text.hpp>

#include <array>
#include <optional>
#include <unordered_map>

namespace diptrace::detail {

std::optional<std::u16string> schematic_marking_family(const Record& design);

[[nodiscard]] inline text::Style marking_metrics(const schematic::MarkingStyle& style) {
    return {style.font_size, style.font_width, style.font_scale, style.monospaced, style.vector, style.font_name};
}

struct SchematicCaption {
    std::size_t slot;
    std::int64_t kind;
    std::u16string text;
    schematic::MarkingStyle style;
    geometry::Point anchor;
    double angle;
    std::int64_t horizontal, vertical;
    bool show_part, new_decoration;
};

struct SchematicCaptionPlan {
    std::vector<SchematicCaption> captions;
    std::vector<std::size_t> hidden;
};

struct SchematicMarkingPrecision {
    double (*length)(double) = nullptr;
    double (*font_size)(double) = nullptr;
    bool monospaced = true;
};

// The plan holds only export edits for one symbol. Its stored drawings and
// field references remain owned by the design.
class SchematicMarkingLayout {
public:
    SchematicMarkingLayout(const Record& design, const schematic::MarkingStyle& style,
                           bool explicit_family, const text::Layout& layout, std::span<const SchematicUserFieldRow> users);
    [[nodiscard]] SchematicCaptionPlan project(const Record& part, std::span<const Record> shapes,
                                               SchematicMarkingPrecision precision = {}) const;
    [[nodiscard]] const std::u16string* family_override() const;

private:
    struct Choice { std::int64_t state, suffix, position; };
    schematic::MarkingStyle style_;
    bool explicit_family_;
    bool override_family_;
    const text::Layout& layout_;
    std::array<Choice, 5> choices_;
    std::unordered_map<std::u16string, Choice> user_choices_;
};

} // namespace diptrace::detail
