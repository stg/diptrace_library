#include "pcb_xml_input.hpp"
#include "pcb_routing_priority.hpp"
#include "pcb_xml_library.hpp"
#include "pcb_import_placement.hpp"
#include "pcb_markings.hpp"

#include <diptrace/pcb.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>

namespace diptrace::detail {
namespace {
using Tag = PcbXmlTag;
#include "generated/pcb_xml_declarations.inc"

constexpr XMLVocabulary vocabulary{{number_attributes, number_attributes_scoped}, {boolean_attributes, boolean_attributes_scoped},
    {number_text, number_text_scoped}, {boolean_text, boolean_text_scoped}};

struct Child {
    Tag parent;
    std::string_view name;
    Tag tag;
    std::string_view type{}, kind{};
    bool repeated = false;
    std::initializer_list<std::string_view> required{};
};

// GCC 12 cannot constant-evaluate the nested initializer lists in this table.
const Child children[]{
    {Tag::source, "Board", Tag::board},
    {Tag::board, "Settings", Tag::settings, "PcbSettings", "Settings"},
    {Tag::settings, "Grid", Tag::grid}, {Tag::settings, "Origin", Tag::origin},
    {Tag::settings, "Assembly", Tag::assembly}, {Tag::settings, "LineWidth", Tag::widths},
    {Tag::settings, "Routing", Tag::routing, "PcbRoutingSettings", "Routing"},
    {Tag::settings, "LayerPanel", Tag::layer_panel, "PcbLayerPanel", "LayerPanel"},
    {Tag::layer_panel, "NonSignal", Tag::visibility, {}, {}, true},
    {Tag::settings, "Markings", Tag::markings}, {Tag::settings, "RelatedSchem", Tag::related},
    {Tag::markings, "RefDesGlobal", Tag::global_caption}, {Tag::markings, "NameGlobal", Tag::global_caption},
    {Tag::markings, "ValueGlobal", Tag::global_caption}, {Tag::markings, "PatternGlobal", Tag::global_caption},
    {Tag::markings, "ManufacturerGlobal", Tag::global_caption}, {Tag::markings, "DatasheetGlobal", Tag::global_caption},
    {Tag::markings, "AddFieldsGlobal", Tag::user_captions, "PcbGlobalUserFields", "Userfields_Global"},
    {Tag::user_captions, "AddField", Tag::user_caption, "PcbGlobalUserField", "UserField", true, {"Name"}},
    {Tag::board, "ConnectivityCheck", Tag::connectivity, "PcbConnectivityCheck", "ConnectivityCheck"},
    {Tag::board, "SheetSettings", Tag::sheet, "PcbSheetSettings", "SheetSettings"},
    {Tag::sheet, "BorderZones", Tag::border, "PcbBorderZones", "BorderZones"},
    {Tag::sheet, "TitleBlocks", Tag::empty_collection},
    {Tag::board, "Panel", Tag::panel, "PcbPanel", "Panel"},
    {Tag::panel, "HorzTabsX", Tag::tabs_x, "PcbPanelTabPositions", "HorzTabsX"},
    {Tag::panel, "VertTabsY", Tag::tabs_y, "PcbPanelTabPositions", "VertTabsY"},
    {Tag::tabs_x, "Item", Tag::tab, {}, {}, true},
    {Tag::tabs_y, "Item", Tag::tab, {}, {}, true},
    {Tag::board, "ProjectLibs", Tag::project},
    {Tag::project, "Folders", Tag::folders, "ProjectFolders", "ProjectLibs_Folders"},
    {Tag::project, "Libs", Tag::libraries, "ProjectLibraries", "ProjectLibs_Libs"},
    {Tag::folders, "Folder", Tag::path, "LibraryPath", "Folder", true, {"Path"}},
    {Tag::libraries, "Lib", Tag::path, "LibraryPath", "Lib", true, {"Path"}},
    {Tag::board, "HierarchySheets", Tag::hierarchy, "SchematicHierarchySheets", "HierarchySheets"},
    {Tag::hierarchy, "HSheet", Tag::hierarchy_sheet, "SchematicHierarchySheet", "HSheet", true},
    {Tag::hierarchy_sheet, "UpdateIds", Tag::blocks, "SchematicHierarchyBlocks", "UpdateIds"},
    {Tag::blocks, "UId", Tag::block, "SchematicHierarchyBlock", "UId", true},
    {Tag::board, "BoardOutline", Tag::outline},
    {Tag::outline, "Points", Tag::outline_points, "PcbOutlinePoints", "Points"},
    {Tag::outline_points, "Point", Tag::outline_point, "PcbOutlinePoint", "pt", true, {"X", "Y", "Arc"}},
    {Tag::board, "Groups", Tag::groups, "PcbGroups", "Groups"},
    {Tag::groups, "Group", Tag::group, "PcbGroup", "Group", true},
    {Tag::settings, "AssemblyVariants", Tag::variants, "PcbAssemblyVariants", "AssemblyVariants"},
    {Tag::board, "AssemblyVariants", Tag::variants, "PcbAssemblyVariants", "AssemblyVariants"},
    {Tag::variants, "AssemblyVariant", Tag::variant, "PcbAssemblyVariant", "AssemblyVariant", true, {"Name"}},
    {Tag::board, "CopperLayers", Tag::layers, "PcbCopperLayers", "Layers"},
    {Tag::layers, "Lay", Tag::layer, "PcbCopperLayer", "Layer", true, {"Name"}},
    {Tag::board, "NonSignals", Tag::non_signals, "PcbNonSignalLayers", "NonSignals"},
    {Tag::non_signals, "NonSignal", Tag::non_signal, "PcbNonSignalLayer", "NonSignal", true},
    {Tag::board, "LayerStackItems", Tag::stack, "PcbLayerStackItems", "LayerStackItems"},
    {Tag::stack, "LayerStackItem", Tag::stack_row, "PcbLayerStackItem", "LayerStackItem", true},
    {Tag::stack_row, "Material", Tag::material, "PcbLayerMaterial", "Material"},
    {Tag::board, "ViaStyles", Tag::vias, "PcbViaStyles", "ViaStyles"},
    {Tag::vias, "ViaStyle", Tag::via, "PcbViaStyle", "ViaStyle", true, {"Name", "Size", "HoleSize"}},
    {Tag::board, "NetClasses", Tag::net_classes, "PcbNetClasses", "NetClasses"},
    {Tag::net_classes, "NetClass", Tag::net_class, "PcbNetClass", "NetClass", true, {"Name"}},
    {Tag::net_class, "LayProperties", Tag::class_properties, "PcbClassLayerProperties", "LayProperties"},
    {Tag::class_properties, "LayProperty", Tag::class_property, "PcbClassLayerProperty", "LayProperty", true},
    {Tag::class_property, "ClearanceDetails", Tag::class_details, "PcbClassClearanceDetails", "ClearanceDetails"},
    {Tag::net_class, "AllowedVias", Tag::allowed_vias, "PcbAllowedVias", "AllowedVias"},
    {Tag::allowed_vias, "ViaStyle", Tag::allowed_via, "PcbAllowedVia", "ViaStyle", true},
    {Tag::net_class, "Autorouting", Tag::autorouting},
    {Tag::autorouting, "RouteLayers", Tag::route_layers, "PcbRouteLayers", "RouteLayers"},
    {Tag::route_layers, "Item", Tag::route_layer, "PcbRouteLayer", "Item", true},
    {Tag::board, "ClassToClass", Tag::class_matrix, "PcbClassClearances", "ClassClearances"},
    {Tag::class_matrix, "CTC_Cells", Tag::class_cells},
    {Tag::class_cells, "Cell", Tag::class_cell, {}, {}, true},
    {Tag::class_cell, "LayerClearances", Tag::cell_layers},
    {Tag::cell_layers, "LayerClearance", Tag::cell_layer, {}, {}, true},
    {Tag::board, "DRC", Tag::drc, "PcbDesignRules", "DRC"},
    {Tag::board, "LastDRC", Tag::drc, "PcbDesignRules", "LastDRC"},
    {Tag::drc, "LayClearances", Tag::drc_clearances},
    {Tag::drc_clearances, "LayClearance", Tag::drc_clearance, {}, {}, true},
    {Tag::drc_clearance, "ClearanceDetails", Tag::drc_details},
    {Tag::drc, "LaySizes", Tag::drc_sizes},
    {Tag::drc_sizes, "LaySize", Tag::drc_size, {}, {}, true},
    {Tag::board, "Shapes", Tag::drawings, "PcbBoardDrawings", "Shapes"},
    {Tag::drawings, "Shape", Tag::drawing, "PcbBoardDrawing", "Shape", true},
    {Tag::drawing, "Points", Tag::graphic_points, "Points", "Points"},
    {Tag::graphic_points, "Item", Tag::graphic_point, "Point", "pt", true, {"X", "Y"}},
    {Tag::graphic_points, "Point", Tag::graphic_point, "Point", "pt", true, {"X", "Y"}},
    {Tag::drawing, "TextLines", Tag::drawing_lines, "TextLines", "TextLine"},
    {Tag::drawing_lines, "TextLine", Tag::drawing_line, {}, {}, true},
    {Tag::drawing, "PictureFile", Tag::picture_file},
    {Tag::drawing, "PictureVector", Tag::picture_vector, "PcbVectorPicture", "PictureVector"},
    {Tag::picture_vector, "Polygons", Tag::picture_polygons, "PcbVectorPolygons", "Polygons"},
    {Tag::picture_polygons, "Polygon", Tag::picture_polygon, "PcbVectorPolygon", "Polygon", true},
    {Tag::picture_polygon, "Points", Tag::picture_points, "PcbVectorPoints", "Points"},
    {Tag::picture_points, "Item", Tag::picture_point, "PcbVectorPoint", "Item", true, {"X", "Y"}},
    {Tag::picture_points, "Point", Tag::picture_point, "PcbVectorPoint", "Item", true, {"X", "Y"}},
    {Tag::board, "CopperPours", Tag::pours, "PcbCopperPours", "CopperPours"},
    {Tag::board, "CopperPourFillsZ", Tag::pour_fills},
    {Tag::pours, "CopperPour", Tag::pour, "PcbCopperPour", "CopperPour", true},
    {Tag::pour, "Points", Tag::graphic_points, "Points", "Points"},
    {Tag::board, "Dimensions", Tag::dimensions, "PcbDimensions", "Dimensions"},
    {Tag::dimensions, "Dimension", Tag::dimension, {}, {}, true},
    {Tag::board, "Tables", Tag::tables, "PcbTables", "Tables"},
    {Tag::tables, "Table", Tag::table, "PcbTable", "Table", true},
    {Tag::table, "AutoUpdate", Tag::table_update, "PcbTableUpdate", "AutoUpdate"},
    {Tag::table_update, "Columns", Tag::table_columns, "PcbTableUpdateColumns", "Columns"},
    {Tag::table_columns, "Column", Tag::table_column, "PcbTableUpdateColumn", "Column", true},
    {Tag::table, "RowComponents", Tag::table_component_rows, "PcbTableComponentRows", "RowComponents"},
    {Tag::table_component_rows, "RowCom", Tag::table_component_row, "PcbTableComponentRow", "Row", true},
    {Tag::table_component_row, "Item", Tag::table_row_member, "PcbTableRowComponent", "Item", true},
    {Tag::board, "Components", Tag::components, "PcbComponents", "Components"},
    {Tag::components, "Component", Tag::component, "PcbComponent", "Component", true, {"Enabled", "X", "Y", "Angle"}},
    {Tag::component, "LibPath", Tag::component_path},
    {Tag::component, "Category", Tag::component_category},
    {Tag::component_category, "CategoryTypes", Tag::component_classifications, "Classifications", "Component_CategoryTypes"},
    {Tag::component_classifications, "CategoryType", Tag::component_classification, "CategoryType", "CategoryType", true,
        {"Type", "SubType", "TypeIndex", "SubTypeIndex"}},
    {Tag::component_classification, "Type", Tag::classification_name},
    {Tag::component_classification, "SubType", Tag::classification_name},
    {Tag::component, "Pads", Tag::component_pads},
    {Tag::component, "HierarchyPath", Tag::placement_hierarchy},
    {Tag::placement_hierarchy, "Item", Tag::hierarchy_step, {}, {}, true},
    {Tag::component, "AssemblyExclude", Tag::assembly_exclusions},
    {Tag::assembly_exclusions, "Item", Tag::assembly_exclusion, {}, {}, true},
    {Tag::component, "IntConRecords", Tag::internal_pairs},
    {Tag::internal_pairs, "Item", Tag::internal_pair, {}, {}, true},
    {Tag::component, "InternalConnections", Tag::internal_policies},
    {Tag::internal_policies, "IntCon", Tag::internal_policy, {}, {}, true},
    {Tag::internal_policy, "PadId", Tag::internal_members},
    {Tag::internal_members, "Item", Tag::internal_member, {}, {}, true},
    {Tag::internal_policy, "Ratlines", Tag::internal_ratlines},
    {Tag::internal_ratlines, "Ratline", Tag::internal_ratline, {}, {}, true},
    {Tag::component_pads, "Pad", Tag::component_pad, {}, {}, true},
    {Tag::component_pad, "HideRingLay", Tag::pad_layers}, {Tag::component_pad, "BlindLay", Tag::pad_layers},
    {Tag::pad_layers, "Item", Tag::pad_layer, {}, {}, true},
    {Tag::component_pad, "CustomSpokes", Tag::pad_thermals}, {Tag::pad_thermals, "CustomSpoke", Tag::pad_thermal, {}, {}, true},
    {Tag::component_pad, "MaskPaste", Tag::pad_mask}, {Tag::pad_mask, "TopSegments", Tag::pad_segments},
    {Tag::pad_mask, "BotSegments", Tag::pad_segments}, {Tag::pad_segments, "Item", Tag::pad_segment, {}, {}, true},
    {Tag::component_pad, "TeardropParams", Tag::pad_teardrop},
    {Tag::component, "RefDesMarking", Tag::component_marking}, {Tag::component, "NameMarking", Tag::component_marking},
    {Tag::component, "ValueMarking", Tag::component_marking}, {Tag::component, "PatternMarking", Tag::component_marking},
    {Tag::component, "ManufacturerMarking", Tag::component_marking}, {Tag::component, "DatasheetMarking", Tag::component_marking},
    {Tag::component, "AddFields", Tag::component_users, "PcbUserFields", "UserFields"},
    {Tag::component_users, "AddField", Tag::component_user, "PcbUserField", "UserField", true, {"Name", "Value", "Type"}},
    {Tag::component_marking, "Silk", Tag::marking_side}, {Tag::component_marking, "Assy", Tag::marking_side},
    {Tag::component_user, "Silk", Tag::marking_side}, {Tag::component_user, "Assy", Tag::marking_side},
    {Tag::board, "Nets", Tag::nets, "PcbNets", "Nets"},
    {Tag::nets, "Net", Tag::net, "PcbNet", "Net", true, {"Name", "Enabled"}},
    {Tag::net, "TeardropParams", Tag::net_teardrop, "TeardropParameters", "TeardropParams"},
    {Tag::net, "Pads", Tag::net_pads, "PcbNetMembers", "Pads"},
    {Tag::net_pads, "Item", Tag::net_pad, {}, {}, true},
    {Tag::net, "Traces", Tag::traces, "PcbTraces", "Traces"},
    {Tag::traces, "Trace", Tag::trace, "PcbTrace", "Trace", true},
    {Tag::trace, "Points", Tag::trace_points, "PcbTracePoints", "Points"},
    {Tag::trace_points, "Point", Tag::trace_point, "PcbTracePoint", "Point", true, {"X", "Y"}},
    {Tag::trace, "ConnectedTeardrops", Tag::trace_teardrops, "PcbTraceTeardrops", "ConnectedTeardrops"},
    {Tag::trace_teardrops, "Item", Tag::trace_teardrop, {}, {}, true},
    {Tag::net, "Teardrops", Tag::teardrops, "PcbTeardrops", "Teardrops"},
    {Tag::teardrops, "Teardrop", Tag::teardrop, "PcbTeardrop", "Teardrop", true},
    {Tag::teardrop, "Points", Tag::teardrop_points, "Points", "Points"},
    {Tag::teardrop_points, "Point", Tag::teardrop_point, "Point", "pt", true, {"X", "Y"}},
    {Tag::board, "DifferentialPairs", Tag::pairs, "PcbDifferentialPairs", "DifferentialPairs"},
    {Tag::pairs, "DifferentialPair", Tag::pair, "PcbDifferentialPair", "DifferentialPair", true},
    {Tag::board, "RemovedDifferentialPairs", Tag::removed_pairs, "PcbRemovedDifferentialPairs", "RemovedDifferentialPairs"},
    {Tag::removed_pairs, "RemovedDifferentialPair", Tag::removed_pair, "PcbRemovedDifferentialPair", "RemovedDifferentialPair", true},
    {Tag::pair, "PadPoints", Tag::paired_pads, "PcbPairedPads", "PadPoints"},
    {Tag::removed_pair, "PadPoints", Tag::paired_pads, "PcbPairedPads", "PadPoints"},
    {Tag::paired_pads, "PadPoint", Tag::paired_pad, {}, {}, true},
    {Tag::pair, "Segments", Tag::pair_segments, "PcbPairSegments", "Segments"},
    {Tag::removed_pair, "Segments", Tag::pair_segments, "PcbPairSegments", "Segments"},
    {Tag::pair_segments, "Segment", Tag::pair_segment, "PcbPairSegment", "Segment", true},
    {Tag::pair_segment, "CenterPoints", Tag::pair_centers, "PcbPairCenters", "CenterPoints"},
    {Tag::pair_centers, "CenterPoint", Tag::pair_center, "PcbPairCenter", "CenterPoint", true, {"X", "Y"}},
    {Tag::pair_center, "PosPoints", Tag::pair_side_points, "PcbPositivePoints", "PosPoints"},
    {Tag::pair_center, "NegPoints", Tag::pair_side_points, "PcbNegativePoints", "NegPoints"},
    {Tag::pair_side_points, "PosPoint", Tag::pair_side_point, "PcbPairSidePoint", "PosPoint", true, {"X", "Y"}},
    {Tag::pair_side_points, "NegPoint", Tag::pair_side_point, "PcbPairSidePoint", "NegPoint", true, {"X", "Y"}},
    {Tag::pair, "PosSeparateTraces", Tag::pair_routes, "PcbPositiveTraces", "PosSeparateTraces"},
    {Tag::pair, "NegSeparateTraces", Tag::pair_routes, "PcbNegativeTraces", "NegSeparateTraces"},
    {Tag::pair_routes, "PosTrace", Tag::pair_route, "PcbSeparateTrace", "PosTrace", true},
    {Tag::pair_routes, "NegTrace", Tag::pair_route, "PcbSeparateTrace", "NegTrace", true},
    {Tag::pair_route, "Points", Tag::trace_points, "PcbTracePoints", "Points"},
    {Tag::board, "Ratlines", Tag::ratlines},
    {Tag::ratlines, "Ratline", Tag::ratline, {}, {}, true},
    {Tag::board, "MainLengthRule", Tag::main_length_rule},
    {Tag::board, "LengthRules", Tag::length_rules},
    {Tag::length_rules, "LengthRule", Tag::length_rule, {}, {}, true},
    {Tag::main_length_rule, "Rules", Tag::length_connections},
    {Tag::length_rule, "Rules", Tag::length_connections},
    {Tag::length_connections, "Rule", Tag::length_connection, {}, {}, true},
    {Tag::board, "DesignErrors", Tag::design_checks, "PcbDesignErrors", "DesignErrors"},
    {Tag::design_checks, "DesignError", Tag::design_check, {}, {}, true},
    {Tag::design_check, "Lays", Tag::check_layers},
    {Tag::check_layers, "Item", Tag::check_layer, {}, {}, true},
};

bool text_row(Tag tag) {
    return tag == Tag::tab || tag == Tag::variant || tag == Tag::visibility || tag == Tag::allowed_via || tag == Tag::route_layer
        || tag == Tag::drawing_line || tag == Tag::pad_layer || tag == Tag::trace_teardrop || tag == Tag::check_layer
        || tag == Tag::table_row_member || tag == Tag::hierarchy_step || tag == Tag::assembly_exclusion || tag == Tag::internal_member
        || tag == Tag::classification_name || tag == Tag::pour_fills;
}

std::int64_t choice(XMLFields& fields, std::string_view name, std::span<const std::string_view> labels, std::int64_t fallback = 0) {
    const auto item = fields.take(name);
    return item ? item->choice(labels) : fallback;
}

} // namespace

PcbXmlInput::PcbXmlInput(const Diagnostics& diagnostics) : rows_(pcb::schema(), pcb_import_prototype), diagnostics_(diagnostics) {}
PcbXmlInput::~PcbXmlInput() = default;

Document PcbXmlInput::decode(XmlSource input) {
    input_ = input;
    input_.parse(*this);
    complete_pcb_markings(rows_, board(), "dipxml", diagnostics_);
    auto model = rows_.finish();
    if (diagnostics_.report && !nets_.empty()) {
        const auto nets = model.root().child("Board").child("Nets").children("Net");
        for (std::size_t i = 0; i < nets.size(); ++i)
            report_pcb_net_routing_copy(diagnostics_, "dipxml", nets[i], nets_.at(i).routing_copy);
    }
    return model;
}

PcbXmlInput::Node PcbXmlInput::begin_record(std::string_view type, Node parent, std::string_view kind,
                                          std::initializer_list<std::string_view> required) {
    // During streaming, children can arrive before required parent fields.
    // Explicit XML requirements are still checked when their element closes.
    std::vector<NamedValue> initial;
    initial.reserve(required.size());
    for (const auto name : required) initial.push_back({std::string(name), rows_.definition(type, name).default_value.value()});
    return rows_.append(type, parent, kind, initial);
}

void PcbXmlInput::start(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) {
    if (library_ && !library_->complete()) return library_->start(name, attributes, at);
    if (grid_input_ && !grid_input_->done()) return grid_input_->start(name, attributes, at);
    if (stack_.empty()) {
        if (name != "Source") throw UnsupportedFileError("not a PCB XML document", "pcb", "dipxml");
        XMLFields fields(attributes, vocabulary, name, at);
        source(fields, at);
        stack_.push_back({Tag::source, std::string(name), std::move(fields), at, board(), {}});
        return;
    }
    auto& parent = stack_.back();
    if (parent.tag == Tag::source && name == "Library") {
        parent.fields.claim(name, at);
        library_ = std::make_unique<PcbXmlLibrary>(input_, rows_, board(), units_.unit(), diagnostics_);
        return library_->start(name, attributes, at);
    }
    if (parent.tag == Tag::scalar || text_row(parent.tag)) throw xml::Error(at, "unexpected element in PCB XML text: " + parent.name);
    if (parent.tag == Tag::sheet) {
        const auto names = xml_title_block_names();
        if (const auto slot = std::ranges::find(names, name); slot != names.end()) {
            parent.fields.claim(name, at);
            const auto title = pcb_owned_row(rows_, parent.node, "TitleBlocks", "TitleBlock", slot - names.begin()).value();
            grid_input_.emplace(rows_, vocabulary, units_, title, XmlGridInput::Kind::pcb_title);
            return grid_input_->start(name, attributes, at);
        }
    }
    if (parent.tag == Tag::table && grid_input_->start_table_section(name, attributes, at)) {
        parent.fields.claim(name, at);
        return;
    }
    const auto child = std::ranges::find_if(children, [&](const Child& rule) { return rule.parent == parent.tag && rule.name == name; });
    if (child == std::end(children)) {
        if (!attributes.empty()) throw xml::Error(at, "unsupported PCB XML element: " + std::string(name));
        stack_.push_back({Tag::scalar, std::string(name), {}, at, parent.node, {}});
        return;
    }
    if ((child->tag == Tag::pair_side_point || child->tag == Tag::pair_route) && name.front() != parent.name.front())
        throw xml::Error(at, "PCB XML pair record belongs to the other side");
    if (!child->repeated) parent.fields.claim(name, at);
    const auto owner = child->tag == Tag::variants ? board() : parent.node;
    if (child->tag == Tag::variants && rows_.child(owner, child->kind))
        throw xml::Error(at, "duplicate PCB XML assembly variants");
    auto node = child->tag == Tag::markings ? board() : parent.node;
    // The UId attribute is the numeric block key. Its child Name remains text.
    if (child->tag == Tag::block) {
        XMLAttributes values(attributes, vocabulary, at, name);
        const auto key = values.required("Name").integer();
        values.finish();
        node = rows_.append(child->type, parent.node, child->kind, {{"Id", key}, {"Name", u""}});
        attributes = {};
    }
    XMLFields fields(attributes, vocabulary, name, at);
    if (child->tag == Tag::hierarchy_sheet)
        node = rows_.append(child->type, parent.node, child->kind, {{"Number", fields.required("Number").integer()}, {"Name", u""}});
    else if (child->tag != Tag::block && !child->type.empty())
        node = begin_record(child->type, owner, child->kind, child->required);
    if (child->tag == Tag::net_class) current_class_.emplace(ClassInput{node, at});
    if (child->tag == Tag::component) placements_.push_back({node, at});
    if (child->tag == Tag::component_pad) placements_.back().overrides.emplace_back();
    if (child->tag == Tag::internal_policy) placement_links().policies.push_back({{}, at});
    if (child->tag == Tag::net) nets_.push_back({node, at});
    if (child->tag == Tag::trace) {
        nets_.back().routes.push_back({node, {}, {}, -1, -1, 0});
        nets_.back().trace_inputs.push_back({at});
        active_route_ = &nets_.back().routes.back();
    }
    begin_pair_record(child->tag, node, name, at);
    if (child->tag == Tag::main_length_rule || child->tag == Tag::length_rule)
        length_inputs_.push_back({at, child->tag == Tag::main_length_rule});
    if (child->tag == Tag::design_check) check_inputs_.push_back({at});
    if (child->tag == Tag::sheet) add_title_blocks(node);
    if (child->tag == Tag::table) {
        tables_.push_back({node, at});
        grid_input_.emplace(rows_, vocabulary, units_, node, XmlGridInput::Kind::pcb_table, current_xml_fields_);
    }
    begin_design_rule(child->tag, node, at);
    stack_.push_back({child->tag, std::string(name), std::move(fields), at, node, {}});
}

void PcbXmlInput::end(std::string_view name, xml::Position at) {
    if (library_ && !library_->complete()) return library_->end(name, at);
    if (grid_input_ && !grid_input_->done()) {
        grid_input_->end();
        if (grid_input_->done() && grid_input_->title()) grid_input_.reset();
        return;
    }
    auto row = std::move(stack_.back());
    stack_.pop_back();
    if (row.tag == Tag::source) {
        if (!row.fields.has("Board")) throw xml::Error(at, "missing PCB XML Board element");
        row.fields.finish();
        finish_board();
        return;
    }
    auto& parent = stack_.back();
    if (row.tag == Tag::scalar) {
        const auto role = xml_content_role(vocabulary, parent.name, row.name);
        parent.fields.insert(std::move(row.name), std::move(row.content), role, row.position);
        return;
    }
    if (!settings(row, parent) && !rule_record(row) && !design_rule_record(row) && !graphic_record(row)
            && !placement_record(row, parent) && !placement_link_record(row) && !pad_options_record(row, parent) && !electrical_record(row)
            && !route_record(row) && !pair_record(row) && !connection_record(row) && !check_record(row) && !table_record(row)) board_record(row);
    row.fields.finish();
}

void PcbXmlInput::text(std::string_view content, xml::Position at) {
    if (library_ && !library_->complete()) return library_->text(content, at);
    if (grid_input_ && !grid_input_->done()) return grid_input_->text(content, at);
    if (stack_.empty()) return;
    auto& row = stack_.back();
    if (row.tag == Tag::scalar || text_row(row.tag)) row.content.append(content);
    else if (content.find_first_not_of(" \t\r\n") != content.npos) throw xml::Error(at, "unexpected text in PCB XML " + row.name);
}

void PcbXmlInput::source(XMLFields& f, xml::Position at) {
    if (f.text("Type", u"") != u"DipTrace-PCB") throw UnsupportedFileError("not a PCB XML document", "pcb", "dipxml");
    const auto version = xml_application(unicode::to_utf8(f.text("Version", u"")), pcb_xml_families, pcb_xml_default, "pcb", "dipxml");
    legacy_xml_43_ = version.compare({4, 3, 0, 3}) <= 0;
    current_xml_fields_ = version.compare({5, 3, 5, 0}) >= 0;
    minimum_routing_priority_ = version.compare(dipxml_minimum_priority_version) >= 0;
    auto units = f.text("Units", u"mm");
    if (units != u"mm" && units != u"mil" && units != u"inch") throw xml::Error(at, "unknown PCB XML length units");
    units_ = LengthScale(length_unit(unicode::to_utf8(units)));
    const auto root = rows_.append("PcbDocument", {}, {}, {{"Units", std::move(units)}});
    design_.emplace(Design{root, rows_.append("Board", root, "Board")});
}

void PcbXmlInput::remember(KeyTable& keys, Frame& row, std::int64_t key, std::string_view domain, bool allow_negative) {
    if ((!allow_negative && key < 0) || !keys.emplace(key, row.node).second)
        throw xml::Error(row.position, "invalid or duplicate PCB XML " + std::string(domain) + " Id");
}

void PcbXmlInput::resolved(const Selection& choice, const KeyTable& keys, std::string_view field, std::string_view domain) {
    if (choice.key == -1) return;
    const auto found = keys.find(choice.key);
    if (found == keys.end()) throw xml::Error(choice.position, "unresolved PCB XML " + std::string(domain));
    rows_.resolve(choice.node, field, found->second);
}

void PcbXmlInput::board_record(Frame& row) {
    auto& f = row.fields;
    const auto node = row.node;
    switch (row.tag) {
    case Tag::outline:
        rows_.update("Board", board(), {{"Enabled", f.boolean("Enabled", true)},
            {"Locked", f.boolean("Locked", false)}, {"PanelExclude", f.boolean("PanelExclude", false)},
            {"ShieldGroup", f.integer("ShieldGroup", -1)}});
        fields(row, board(), "Board", Measure::boolean, {"Selected"});
        break;
    case Tag::outline_point: {
        const auto [x, y] = point(f, "X", "Y", true);
        rows_.update("PcbOutlinePoint", node, {{"X", x}, {"Y", y}, {"Arc", f.boolean("Arc", false)}});
        break;
    }
    case Tag::group:
        remember(group_keys_, row, f.required("Id").integer(), "group");
        rows_.update("PcbGroup", node, {{"Enabled", f.boolean("Enabled", true)}, {"Selected", f.boolean("Selected", false)},
            {"X", 0.}, {"Y", 0.}});
        break;
    case Tag::dimension:
        dimension_record(row);
        break;
    case Tag::variant:
        rows_.update("PcbAssemblyVariant", node, {{"Name", unicode::from_utf8(row.content)}});
        break;
    case Tag::layer: {
        constexpr std::string_view types[]{"Signal", "Plane"}, rings[]{"By Pads", "Fixed Ring"};
        const auto key = f.required("Id").integer();
        remember(layer_keys_, row, key, "copper layer");
        copper_keys_.push_back(key);
        const auto ring = f.take("PlaneRing");
        rows_.update("PcbCopperLayer", node, {{"Name", f.text("Name", u"")}, {"Color", f.integer("Color", 0)},
            {"Enabled", f.boolean("Enabled", true)}, {"Locked", f.boolean("Locked", false)}, {"Type", choice(f, "Type", types)},
            {"HoleType", choice(f, "PlanePad", rings)}, {"HoleRing", ring ? units_.to_shared(ring->number()) : .6}});
        if (const auto key = f.integer("NetId", -1); key != -1) layer_nets_.push_back({node, key, row.position});
        break;
    }
    case Tag::non_signal: {
        constexpr std::string_view sides[]{"None", "Top", "Bottom"};
        const auto index = static_cast<std::int64_t>(non_signal_keys_.size());
        const auto key = f.integer("Id", index);
        remember(non_signal_keys_, row, key < 0 ? index : key, "non-signal layer");
        rows_.update("PcbNonSignalLayer", node, {{"Name", f.text("Name", u"")}, {"Color", f.integer("Color", 0x8a8a8a)},
            {"Side", choice(f, "Side", sides)}});
        break;
    }
    case Tag::via:
        remember(via_keys_, row, f.required("Id").integer(), "via style");
        rows_.update("PcbViaStyle", node, {{"Name", f.text("Name", u"")}, {"Size", units_.to_shared(f.required("Size").number())},
            {"HoleSize", units_.to_shared(f.required("HoleSize").number())}});
        via_spans_.push_back({node, f.integer("Lay1", 0), f.integer("Lay2", -1), row.position});
        break;
    case Tag::material: {
        constexpr std::string_view kinds[]{"Conductor", "Plane", "Dielectric"};
        // The material's conductivity is checked against its parent's layer
        // selection after all attributes and child fields are consumed.
        const auto kind = choice(f, "Type", kinds, 2);
        stack_.back().key = kind;
        rows_.update("PcbLayerMaterial", node, {{"Name", f.text("Name", u"")}, {"VariableThickness", f.boolean("VariableThickness", false)},
            {"Thickness", units_.to_shared(f.number("Thickness", 0.))}, {"TraceWidth", units_.to_shared(f.number("TraceWidth", 0.))},
            {"Constant", f.number("Constant", 0.)}});
        break;
    }
    case Tag::stack_row: {
        const auto layer = f.integer("Lay", -1);
        if (!f.has("Material") || (row.key < 2) != (layer >= 0))
            throw xml::Error(row.position, "invalid PCB XML stack material or copper link");
        stack_layers_.push_back({node, layer, row.position});
        break;
    }
    case Tag::board:
        fields(row, board(), "Board", Measure::text, {"LayerStackName"});
        break;
    default: break;
    }
}

void PcbXmlInput::finish_board() {
    if (!rows_.assembler().has(board(), rows_.field("Board", "CompRotate")))
        rows_.update("Board", board(), {{"CompRotate", pcb_default_rotate_markings}});
    const auto collection = [&](std::string_view type, std::string_view kind) {
        const auto existing = rows_.child(board(), kind);
        return existing ? *existing : rows_.append(type, board(), kind);
    };
    const auto layers = rows_.children(collection("PcbCopperLayers", "Layers"), "Layer");
    const auto non_signals = rows_.children(collection("PcbNonSignalLayers", "NonSignals"), "NonSignal");
    const auto stack = collection("PcbLayerStackItems", "LayerStackItems");
    (void)collection("PcbViaStyles", "ViaStyles");
    (void)collection("PcbNetClasses", "NetClasses");
    (void)collection("PcbComponents", "Components");
    (void)collection("PcbNets", "Nets");
    (void)collection("PcbDifferentialPairs", "DifferentialPairs");
    (void)collection("PcbRemovedDifferentialPairs", "RemovedDifferentialPairs");
    (void)collection("PcbOutlinePoints", "Points");
    (void)collection("PcbGroups", "Groups");
    (void)collection("PcbBoardDrawings", "Shapes");
    (void)collection("PcbCopperPours", "CopperPours");
    (void)collection("PcbDimensions", "Dimensions");
    (void)collection("PcbTables", "Tables");
    (void)collection("PcbAssemblyVariants", "AssemblyVariants");
    (void)collection("SchematicHierarchySheets", "HierarchySheets");
    if (stack_layers_.empty()) initialize_pcb_stack(rows_, board(), stack);
    for (const auto& choice : stack_layers_) resolved(choice, layer_keys_, "Layer", "material layer");
    for (const auto& choice : layer_nets_) resolved(choice, net_keys_, "Net", "plane net");
    const auto last_layer = static_cast<std::int64_t>(layers.size()) - 1;
    for (const auto& span : via_spans_) {
        if (span.first == 0 && (span.last < 0 || span.last == last_layer)) continue;
        const auto last = std::min(span.last, last_layer);
        if (last <= 0 || span.first < 0) throw xml::Error(span.position, "via span requires two PCB copper layers");
        const auto first = std::min(span.first, last - 1);
        rows_.resolve(span.via, "SpanFrom", layers[static_cast<std::size_t>(first)]);
        rows_.resolve(span.via, "SpanTo", layers[static_cast<std::size_t>(last)]);
    }
    finish_rules(layers);
    finish_design_rules(layers);
    finish_graphics(layers, non_signals);
    finish_placements(layers);
    finish_placement_links();
    finish_net_members();
    finish_routes();
    finish_dimensions(non_signals);
    finish_tables(non_signals);
    report_document_layers();
    finish_connections();
    finish_checks(layers);
    if (library_) library_->finish();
    for (std::size_t i = 0; i < std::min(visibility_.size(), non_signals.size()); ++i)
        rows_.update("PcbNonSignalLayer", non_signals[i], {{"Visible", static_cast<bool>(visibility_[i])}});
    if (visibility_.size() > non_signals.size() && diagnostics_.report)
        diagnostics_.report->notices.push_back({"non-signal-display-capacity", "dipxml", "Discarded display entries without a current custom layer.",
            {}, "Visibility of every current custom layer is retained.", Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});
}

} // namespace diptrace::detail

namespace diptrace::pcb {

std::span<const std::array<int, 2>> xml_read_families() noexcept { return detail::pcb_xml_families; }

Document read_dipxml(detail::XmlSource bytes, const XmlInputContext& context) {
    const auto& diagnostics = context.diagnostics;
    try {
        return detail::PcbXmlInput(diagnostics).decode(bytes);
    } catch (const std::exception& error) {
        if (diagnostics.report) diagnostics.report->notices.push_back({"import-failed", "dipxml", error.what(), {},
            "The DIPXML could not be loaded.", Severity::error, Operation::import_, diagnostics.file, diagnostics.label});
        throw;
    }
}

Document read_dipxml(std::span<const std::uint8_t> bytes, const XmlInputContext& context) {
    return read_dipxml(detail::XmlSource(bytes), context);
}

Document read_dipxml(std::string_view bytes, const XmlInputContext& context) {
    return read_dipxml(std::span{reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()}, context);
}

} // namespace diptrace::pcb
