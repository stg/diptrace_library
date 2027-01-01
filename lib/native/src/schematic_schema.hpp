#pragma once

#include "binary_grid_input.hpp"

#include <diptrace/conversion.hpp>

#include <array>

namespace diptrace::detail {

struct SchematicSchemaHooks {
    RecordValidation validate_part;
    ReferenceValidation validate_pin_membership;
    ReferenceValidation validate_pin_pad;
    FieldCalculation grid_cell_position;
    FieldCalculation pin_net;
    FieldCalculation pin_net_number;
    FieldCalculation member_part_index;
};

void append_schematic_library(std::vector<RecordDefinition>&, const SchematicSchemaHooks&);
void append_schematic_layout(std::vector<RecordDefinition>&, const SchematicSchemaHooks&);
void append_schematic_simulation(std::vector<RecordDefinition>&, const SchematicSchemaHooks&);
void append_schematic_design(std::vector<RecordDefinition>&, const SchematicSchemaHooks&);
void declare_wire_endpoints(RecordDefinition&);
void declare_active_route(RecordDefinition&);
void declare_net_routing_dimensions(RecordDefinition&);
void declare_page_connector_bus(RecordDefinition&);
void declare_simulation_signal(RecordDefinition&);
void declare_symbol_caption(RecordDefinition&);
void declare_symbol_text_line(RecordDefinition&);
void declare_symbol_text_lines(RecordDefinition&);
void declare_placed_symbol_text(RecordDefinition&);
void declare_hierarchy_page(RecordDefinition&);
void declare_hierarchy_pin(RecordDefinition&);
void validate_wire_points(const ValidationView&, const Record&);
bool wire_endpoint_is_free(bool bus, std::int64_t mode) noexcept;

RecordInit default_schematic_document();
RecordInit default_schematic_simulator();
RecordInit default_schematic_page();
RecordInit default_schematic_part();
RecordInit default_schematic_pin();
RecordInit default_schematic_drawing();
RecordInit default_schematic_user_field();
RecordInit default_schematic_pad();
const RecordInit& cleared_schematic_pad_slot();
const RecordInit& schematic_xml_boundary_pad();
RecordInit default_schematic_footprint_drawing();
RecordInit default_schematic_sheet_drawing();
RecordInit default_schematic_net();
RecordInit schematic_import_prototype(std::string_view type);

inline const std::array<NamedValue, 5> schematic_class_rule_defaults{{{"DifClearance", -1.},
    {"MaxUncoupledLength", 30.}, {"Tolerance", 6.}, {"Phase", 6.}, {"Phase_ErrorLength", 30.}}};

void report_net_routing_copy(const Diagnostics&, std::string_view format, std::size_t net,
                            std::string_view field, double saved, double current, bool unresolved_class);

} // namespace diptrace::detail
