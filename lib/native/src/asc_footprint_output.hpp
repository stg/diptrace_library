#pragma once

#include "asc_field_output.hpp"
#include <diptrace/model.hpp>

namespace diptrace::detail {

// Shared ASC output for the two library families. The adapter owns each
// outer record and writes its fields in the receiving family's order.
class AscFootprintOutput : protected AscFieldOutput {
protected:
    AscFootprintOutput(const asc::OutputContext& options, bool current, bool attached, std::ostream* stream);

    const bool current_fields;
    const bool attached_;
    text::Layout layout;
    struct FootprintFrame {
        FootprintFrame() = default;
        explicit FootprintFrame(const Record& pattern);
        [[nodiscard]] geometry::Point point(double x, double y) const;
        [[nodiscard]] std::optional<geometry::Bounds> bounds(const Record& object) const;
        double width = .0001, height = .0001;

    private:
        geometry::Point origin_{0, 0}, center_{0, 0};
    } frame;

    static double number(const Record& owner, std::string_view name, double fallback);
    static std::int64_t integer(const Record& owner, std::string_view name, std::int64_t fallback);
    static bool boolean(const Record& owner, std::string_view name, bool fallback);
    std::vector<geometry::Point> points(const Record& record, std::string_view kind, bool shifted = false) const;
    void point_rows(std::string_view name, std::span<const geometry::Point> data, bool counted = false, bool normalized = false);
    void point_rows(const Record& record, std::string_view kind, bool counted = false);
    void default_pad(const Record& pattern);
    void pads(const Record& pattern, const LibraryFootprintSlots& slots = {});
    void drawings(const Record& pattern, const LibraryFootprintSlots& slots);
    void holes(const Record& pattern, const LibraryFootprintSlots& slots);
    std::vector<std::u16string> text_lines(const Record& shape) const;
    geometry::Bounds text_bounds(const Record& shape, std::span<const geometry::Point> points, bool legacy,
                                 text::DrawingKind kind = text::DrawingKind::footprint) const;
    void dimensions(const Record& pattern, const LibraryFootprintSlots& slots = {});
    void model(const Record& pattern);
    void groups(const Record& pattern);
    void layers(const Record& pattern, const LibraryFootprintSlots& slots = {});
    void user_fields(const Record& owner, bool include = true);
    void classifications(const Record& owner, std::string_view name, std::string_view row_tag, bool include = true);
    void possible_names(const Record& owner);
    void verification(const Record& owner);
    void suppliers(const Record& owner, bool include);
    const Record& empty_footprint() const { return empty_footprint_; }

private:
    const std::function<double(std::int64_t)>& line_width_;
    Document defaults_;
    Record empty_footprint_, pad_boundary_, drawing_boundary_;

    void masks(const Record& owner);
    void pad(const Record& pad, std::int64_t index, bool active);
    void drawing(const Record& shape);
    geometry::Point group_position(const Record& group) const;
};

} // namespace diptrace::detail
