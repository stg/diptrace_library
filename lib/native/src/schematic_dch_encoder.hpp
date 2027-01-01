#pragma once

#include "schematic_angles.hpp"
#include "schematic_dch_output.hpp"
#include "schematic_marking_layout.hpp"
#include "schematic_output_keys.hpp"
#include "schematic_output_records.hpp"

#include <diptrace/detail/library_output.hpp>
#include <diptrace/wire.hpp>

namespace diptrace::detail {

class DchEncoder {
public:
    DchEncoder(int version, const schematic::DchOutputContext&, std::ostream*);
    std::vector<std::uint8_t> encode(const Document& document, DchOutputExtent extent);

private:
    const int version_;
    const schematic::DchOutputContext& options_;
    wire::Writer out_;
    ExportNotices notices_;
    SchematicOutputRecords records_;
    schematic::MarkingStyle marking_style_;
    std::vector<SchematicUserFieldRow> user_fields_;
    std::u16string project_dir_;
    std::size_t page_count_ = 0, class_count_ = 0;
    double grid_numerator_ = 0.;
    std::int64_t grid_divisor_ = 1;

    struct SymbolDrawing {
        Record source;
        const SchematicCaption* caption;
        bool hidden;
        [[nodiscard]] bool existing_decoration() const { return source.valid() && (!caption || !caption->new_decoration); }
    };
    std::unordered_map<Record, SchematicCaptionPlan, RecordHash> captions_;
    void project_captions(const Record& design);
    std::vector<SymbolDrawing> symbol_drawing_rows(const Record& part, bool placed) const;

    static std::u16string text_or_empty(const Record& record, std::string_view field);
    std::int64_t ordinal_key(const Record& record, std::string_view binding, std::string_view field, std::size_t size) const;
    std::u16string variable_path(const Record&, std::string_view field, std::u16string_view actual, bool eligible) const;
    std::u16string picture_path(const Record&) const;

    void integer(std::int64_t value);
    void count(std::size_t value);
    void rounded_integer(double value);
    void integers(const Record& record, std::initializer_list<std::string_view> fields);
    void numbers(const Record& record, std::initializer_list<std::string_view> fields);
    void flags(const Record& record, std::initializer_list<std::string_view> fields);
    void texts(const Record& record, std::initializer_list<std::string_view> fields);
    void color(std::int64_t value);
    void colors(const Record& record, std::initializer_list<std::string_view> fields);
    void sheet_and_group(const Record& record, const SchematicKeyPlan& keys);
    void points(const Record& owner, std::string_view collection);
    void first_line(const Record& drawing);
    void text_rows(const Record& owner, std::string_view collection, std::string_view kind, std::string_view field);
    void user_fields(const Record& owner);
    void header(const Record& root, const Record& drawing);
    void placed_component(const Record& part, const SchematicKeyPlan& keys);
    void symbol_pins(const Record& part, const SchematicKeyPlan& keys, bool placed);
    void symbol_drawings(const Record& part, bool placed);
    void placed_footprint(const Record& part);
    void pattern_parameters(const Record& pattern);
    void footprint_geometry(const Record& pattern);
    void footprint_model(const Record& pattern);
    void footprint_pads(const Record& pattern);
    void compatibility_point(geometry::Point point, const Record& drawing);
    void footprint_drawings(const Record& pattern);
    void footprint_dimension(const Record& dimension, const Record& pattern);
    void page_connectors(const Record& schematic, const SchematicKeyPlan& keys);
    void sheet_drawings(const Record& schematic, const SchematicKeyPlan& keys);
    void wires(const Record& owner, bool bus, const SchematicKeyPlan& keys);
    void active_route(const Record& owner, const SchematicKeyPlan& keys);
    void topology(const Record& schematic, const SchematicKeyPlan& keys);
    void title_block(const Record& grid);
    void page_layouts(const Record& schematic);
    void tables(const Record& schematic, const SchematicKeyPlan& keys);
    void settings(const Record& record);

    void classifications(const Record& owner, std::string_view collection);
    void pattern_classification(const Record& pattern);
    void component_classification(const Record& part);
    void early_extensions(const Record& schematic, const SchematicKeyPlan& keys);
    void cached_definition(const Record& definition, const SchematicKeyPlan& keys);
    void library_cache(const Record& schematic, const SchematicKeyPlan& keys);
    void common_extensions(const Record& root, const Record& schematic, const SchematicKeyPlan& keys);
    static std::vector<Record> cache_definitions(const Record& schematic);
    void marking(const Record& part, std::string_view field, bool placed);
    void drawing_text(const Record& drawing, bool schematic_angle);
    void local_groups(const Record& owner, std::string_view collection);
    void footprint_extensions(const Record& pattern);
    void symbol_extensions(const Record& part, bool placed);
    void drawing_extensions(const Record& schematic);
    void supplier(const Record& part, bool placed);
    void simulation_arguments(const std::optional<Record>& simulator, std::string_view group,
                              std::span<const std::string_view> fields);
    void simulation(const std::optional<Record>& simulator, const SchematicKeyPlan& keys);
    void advanced_simulation(const std::optional<Record>& simulator, const Record& schematic);
    void project_extensions(const Record& schematic, const SchematicKeyPlan& keys);
    void recent_extensions(const Record& schematic);
};

} // namespace diptrace::detail
