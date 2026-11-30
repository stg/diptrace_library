#pragma once

#include "schematic_label_output.hpp"
#include "schematic_output_keys.hpp"
#include "schematic_output_records.hpp"
#include <diptrace/detail/library_output.hpp>

namespace diptrace::detail {

using SchematicXmlOutputOptions = schematic::XmlOutputContext;

class SchematicXmlEncoder {
public:
    SchematicXmlEncoder(xml::Writer&, const Record& schematic, const SchematicXmlOutputOptions&, int version,
        std::string_view declaration);
    void encode();

private:
    void attr(std::string_view name, const Value&);
    void field(std::string_view name, const Value&);
    void label(std::string_view name, std::string_view text);
    void flag(const Record&, std::string_view name, std::string_view property = {});
    void point(double x, double y, std::string_view x_name = "X", std::string_view y_name = "Y");
    void bounds(std::span<const double, 4>);
    void location(const Record&, bool sheet_required);
    void path(std::string_view name, std::u16string actual, std::u16string variable, bool expand = true);
    void project_libraries();
    void simulator();
    void sheet_settings();
    void settings();
    void markings(const Record& settings);
    void erc(const Record&);
    void font_size(const Record&, double size, bool mono, std::string_view legacy, bool attribute);
    void grid_font(const Record&, std::string_view prefix = {});
    void table_grid(const Record&);
    void tables();
    void net_classes();
    void pairs();
    void wires(const Record&, bool bus);
    void nets();
    void buses();
    void connectors();
    void groups();
    void drawings();
    void drawing(const Record&);

    Record design_;
    const SchematicXmlOutputOptions& options_;
    int version_;
    std::string_view declaration_;
    LengthScale units_;
    std::u16string project_dir_;
    xml::Writer& out_;
    ExportNotices notices_;
    SchematicOutputRecords records_;
    SchematicKeyPlan keys_;
};

} // namespace diptrace::detail
