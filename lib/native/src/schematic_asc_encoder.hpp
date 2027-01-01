#pragma once

#include "asc_field_output.hpp"
#include "schematic_marking_layout.hpp"
#include "schematic_output_keys.hpp"
#include "schematic_output_records.hpp"

namespace diptrace::detail {

struct SchematicFootprintProjection;

class SchematicAscEncoder : private AscFieldOutput {
public:
    SchematicAscEncoder(const schematic::AscOutputContext& options, int revision, std::ostream* stream)
        : AscFieldOutput(options.encoding, options.diagnostics, stream), options_(options), revision_(revision) {}

    std::u16string encode(const Document& document);

private:
    void integer_field(const Record&, std::string_view name);
    void pages(const Record&);
    void net_classes(const Record&);
    void differential_pairs(const Record&, const SchematicKeyPlan&);
    void page_connectors(const Record&, const SchematicKeyPlan&);
    void placed_symbols(const Record&, const SchematicKeyPlan&, const schematic::MarkingStyle&);
    void placed_pins(const Record&, const SchematicKeyPlan&);
    void placed_drawings(const Record&, const SchematicMarkingLayout&);
    void placed_drawing(std::size_t, const Record& owner, const Record* source, const SchematicCaption*,
                        bool hidden, const std::u16string* family);
    void symbol_user_fields(const Record&, bool cached);
    void placed_suppliers(const Record&);
    void placed_classifications(const Record&);
    void placed_footprint(const Record& part);
    void footprint(const Record& pattern, bool refresh, bool cached);
    void footprint_pad(const SchematicFootprintProjection&, std::size_t, std::size_t groups, const Record* cache_defaults);
    void footprint_drawing(const SchematicFootprintProjection&, std::size_t, std::size_t groups, bool cached);
    void footprint_connections(const Record&, std::size_t pads);
    void footprint_users(const Record&, bool cached);
    void local_groups(const Record&, std::string_view collection);
    void classification_rows(const Record&, std::string_view collection, std::string_view tag, std::string_view entry);
    void footprint_dimensions(const Record&, const SchematicFootprintProjection&, std::size_t groups);
    void footprint_model(const Record&, bool cached, bool refresh);
    void physical_points(std::string_view name, std::span<const geometry::Point>, double x_scale = 1., double y_scale = 1.);
    void receiver_text(std::u16string, const Record&);
    void sheet_drawings(const Record&, const SchematicKeyPlan&);
    const text::Layout& text_layout() const;
    void compatibility_box(const geometry::Bounds&);
    void compatibility_points(const Record&, const Record& points, double angle, const text::Style* style = nullptr);
    void point_rows(std::string_view name, const Record& points);
    void drawing_lines(const Record& lines, bool receiver_normalizes);
    void point(double x, double y);
    void nets(const Record&, const SchematicKeyPlan&);
    void buses(const Record&, const SchematicKeyPlan&);
    void wires(const Record&, bool bus, const SchematicKeyPlan&, bool hide_power = false);
    void active_route(const Record&, const SchematicKeyPlan&);
    void simulation(const Record&, const SchematicKeyPlan&);
    void marking_settings(const Record&, double size, std::int64_t color, bool use_color);
    void global_labels();
    void groups(const Record&, const SchematicKeyPlan&);
    void tables(const Record&, const SchematicKeyPlan&);
    void table_axis(const Record&, std::string_view kind, std::string_view field);
    void cell(const Record&, std::size_t rows, std::size_t index);
    void paths(const Record&, std::string_view collection, std::string_view kind, std::string_view variable);
    std::u16string variable_path(std::u16string expression, std::u16string_view actual, bool eligible = true) const;
    void library_cache(const Record&, const SchematicKeyPlan&);
    void cached_part(const Record&, const SchematicKeyPlan&, std::span<const Record> pads, bool owns_footprint);
    void cached_pins(const Record&, const SchematicKeyPlan&, std::span<const Record> pads, bool owns_footprint);
    void cached_drawings(const Record&);

    const schematic::AscOutputContext& options_;
    SchematicOutputRecords records_;
    std::vector<SchematicUserFieldRow> user_fields_;
    std::u16string project_dir_;
    int revision_;
    std::size_t page_count_ = 0, class_count_ = 0;
};

} // namespace diptrace::detail
