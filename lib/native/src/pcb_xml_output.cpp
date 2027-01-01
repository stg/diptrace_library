#include "pcb_xml_encoder.hpp"
#include "pcb_routing_priority.hpp"
#include "xml_output.hpp"

#include "pcb_dip_encoder.hpp"
#include "pcb_dip_wire.hpp"
#include "pcb_markings.hpp"
#include "pcb_static_via.hpp"
#include "xml_footprint_output.hpp"
#include "xml_grid_output.hpp"

#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/detail/xml_input.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <map>
#include <unordered_set>

namespace diptrace::detail {
namespace {
#include "generated/pcb_xml_declarations.inc"

constexpr std::string_view layer_types[]{"Signal", "Plane"};
constexpr std::string_view ring_types[]{"By Pads", "Fixed Ring"};
constexpr std::string_view mounting_sides[]{"None", "Top", "Bottom"};
constexpr std::string_view material_types[]{"Conductor", "Plane", "Dielectric"};
constexpr std::string_view panel_types[]{"V-Scoring", "Tab Routing"};
constexpr std::string_view shows[]{"Common", "Show", "Hide"};
constexpr std::string_view alignments[]{"Common", "Center", "Top", "Bottom", "Left", "Right", "Corner", "Auto", "Position"};
constexpr std::string_view assembly_object_fields[]{"AssyObjSilk", "AssyObjBorders", "AssyObjMarking", "AssyObjBoard", "AssyObjPads"};

std::string_view declaration(std::optional<int> requested) {
    return pcb::xml_write_declaration(requested.value_or(pcb::xml_default_write_version()));
}

Record output_root(const Document& document) {
    if (document.schema() != pcb::schema()) throw std::invalid_argument("DIPXML output requires a PCB document");
    document.validate();
    return document.root();
}

Record child(const Record& row, std::string_view name) {
    return row.valid() && row.child_count(name) ? row.child(name) : Record{};
}

[[noreturn]] void unmapped(const Record& row, std::string_view field = {}) {
    auto where = row.path();
    if (!field.empty()) where += '/' + std::string(field);
    throw std::invalid_argument("DIPXML output mapping is not implemented at " + where);
}

void require_board_coverage(const Record& board) {
    constexpr std::string_view sections[]{"Points", "Layers", "NonSignals", "LayerStackItems", "ViaStyles", "Groups",
        "HierarchySheets", "AssemblyVariants", "NetClasses", "ClassClearances", "DRC", "LastDRC",
        "Settings", "SheetSettings", "Tables", "ConnectivityCheck", "DesignErrors", "Panel", "Shapes", "Dimensions", "CopperPours", "Nets",
        "ProjectLibs_Folders", "ProjectLibs_Libs", "Userfields_Global", "CacheLib", "DesignCache_Links", "MainLengthRule", "LengthRules",
        "Components", "Ratlines", "DifferentialPairs", "RemovedDifferentialPairs"};
    for (const auto& section : board.children()) {
        if (std::ranges::find(sections, section.kind()) != std::end(sections)) continue;
        if (section.child_count() || !section.field_names().empty()) unmapped(section);
    }
    constexpr std::string_view fields[]{"Enabled", "Selected", "Locked", "PanelExclude", "ShieldGroup", "LayerStackName",
        "Toplock", "Bottomlock", "ProjectDir", "RelSchem", "RelSchem_Variable", "LockNetStructure", "SchemNetClasses",
        "OriginX", "OriginY", "CompRotate", "PatternFontVector", "CompFontMono", "CompFontName", "CompFontSize",
        "PatternFontWidth", "PatternFontScale", "PanelX", "PanelY", "PanelDX", "PanelDY", "RailShow", "RailLeft",
        "RailRight", "RailTop", "RailBottom", "ProjectLibs_Sorted", "ProjectLibs_Name", "ProjectLibs_Type", "ProjectLibs_Content",
        "UserField1", "UserField2", "ClassToClass", "DefaultClass", "DesignCache_Count"};
    for (const auto field : board.field_names()) {
        if (std::ranges::find(fields, field) != std::end(fields)
            || std::ranges::find(assembly_object_fields, field) != std::end(assembly_object_fields)
            || field.find("_Global_") != field.npos) continue;
        if (std::holds_alternative<Null>(board.get(field))) continue;
        unmapped(board, field);
    }
}

} // namespace

PcbXmlEncoder::PcbXmlEncoder(xml::Writer& output, const Document& document, const pcb::XmlOutputContext& options)
    : name_(declaration(options.version)), profile_(xml_application(name_, pcb_xml_families, pcb_xml_default, "pcb", "dipxml")),
      root_(output_root(document)), board_(root_.child("Board")), order_(board_),
      units_(options.units.value_or(length_unit(unicode::to_utf8(root_.text("Units"))))), notices_(options.diagnostics, "dipxml"),
      options_diagnostics_(options.diagnostics), legacy_picture_files_(options.legacy_picture_files),
      project_dir_override_(options.project_dir), out_(output) {}

void PcbXmlEncoder::scalar(std::string_view name, const Value& value, Form form) {
    if (std::holds_alternative<Null>(value)) return;
    if (form == Form::element) out_.begin(name);
    if (const auto* flag = std::get_if<bool>(&value)) {
        if (form == Form::attribute) out_.attribute(name, *flag); else out_.text(*flag ? "Y" : "N");
    } else if (const auto* integer = std::get_if<std::int64_t>(&value)) {
        if (form == Form::attribute) out_.attribute(name, *integer); else out_.integer_text(*integer);
    } else if (const auto* number = std::get_if<double>(&value)) {
        if (form == Form::attribute) out_.attribute(name, *number); else out_.number_text(*number);
    } else if (const auto* text = std::get_if<std::u16string>(&value)) {
        if (form == Form::attribute) out_.attribute(name, *text); else out_.text(*text);
    } else throw std::invalid_argument("DIPXML requires a scalar for " + std::string(name));
    if (form == Form::element) out_.end();
}

void PcbXmlEncoder::copy(const Record& row, std::string_view name, std::string_view source, Form form) {
    if (row.valid()) scalar(name, row.get(source.empty() ? name : source, Null{}), form);
}

void PcbXmlEncoder::fields(const Record& row, std::initializer_list<std::string_view> names, Form form) {
    for (const auto name : names) copy(row, name, {}, form);
}

void PcbXmlEncoder::length(const Record& row, std::string_view name, std::string_view source, Form form) {
    const auto key = source.empty() ? name : source;
    if (row.valid() && row.has(key) && !std::holds_alternative<Null>(row.get(key)))
        scalar(name, units_.from_shared(row.number(key)), form);
}

void PcbXmlEncoder::enumeration(const Record& row, std::string_view name, std::span<const std::string_view> labels, Form form) {
    if (!row.valid() || !row.has(name)) return;
    const auto value = xml_label(row.integer(name), labels);
    if (form == Form::attribute) out_.attribute(name, value);
    else { out_.begin(name); out_.text(value); out_.end(); }
}

void PcbXmlEncoder::font_size(const Record& row, std::string_view source, Form form) {
    if (!row.has(source)) return;
    const auto value = row.number(source), rounded = round_integral(value);
    scalar("FontSize", rounded, form);
    if (current()) {
        if (value != rounded) scalar("FontSizeFloat", value, form);
    } else if (value != rounded) notices_.add("fractional-font-size", "Destination rounds the fractional font size.", row,
        "Current font size remains editable in the source design.");
}

void PcbXmlEncoder::outline() {
    const auto points = pcb_children(board_, "Points", "pt");
    constexpr std::string_view flags[]{"Enabled", "Selected", "Locked", "PanelExclude"};
    const auto shield = optional_integer(board_, "ShieldGroup", -1);
    if (points.empty() && shield < 0 && std::ranges::none_of(flags, [&](auto name) { return board_.has(name); })) return;
    out_.begin("BoardOutline");
    if (!optional_boolean(board_, "Enabled", true)) copy(board_, "Enabled", {}, Form::attribute);
    copy(board_, "Selected", {}, Form::attribute);
    for (const auto name : {"Locked", "PanelExclude"})
        if (optional_boolean(board_, name, false)) copy(board_, name, {}, Form::attribute);
    if (shield >= 0) {
        if (!initial_profile()) copy(board_, "ShieldGroup", {}, Form::attribute);
        else notices_.add("shield-groups", "Destination omits the outline shield-group assignment.", board_,
            "The current outline and its geometry are retained.");
    }
    if (!points.empty()) {
        out_.begin("Points");
        for (const auto& point : points) {
            out_.begin("Point");
            const auto xy = units_.xml_point({point.number("X"), point.number("Y")});
            out_.attribute("X", xy.x);
            out_.attribute("Y", xy.y);
            copy(point, "Arc", {}, Form::attribute);
            out_.end();
        }
        out_.end();
    }
    out_.end();
}

void PcbXmlEncoder::board_layers() {
    const auto layers = pcb_children(board_, "Layers", "Layer");
    out_.begin("CopperLayers");
    for (const auto& layer : layers) {
        out_.begin("Lay");
        out_.attribute("Id", layer.ordinal());
        if (!optional_boolean(layer, "Enabled", true)) copy(layer, "Enabled", {}, Form::attribute);
        if (optional_boolean(layer, "Locked", false)) copy(layer, "Locked", {}, Form::attribute);
        enumeration(layer, "Type", layer_types, Form::attribute);
        out_.attribute("PlanePad", xml_label(optional_integer(layer, "HoleType", 0), ring_types));
        if (optional_integer(layer, "NetNumber", -1) != -1) copy(layer, "NetId", "NetNumber", Form::attribute);
        length(layer, "PlaneRing", "HoleRing", Form::attribute);
        copy(layer, "Color", {}, Form::attribute);
        copy(layer, "Name");
        out_.end();
    }
    out_.end();
    const auto custom = pcb_children(board_, "NonSignals", "NonSignal");
    if (!custom.empty()) {
        out_.begin("NonSignals");
        for (const auto& layer : custom) {
            out_.begin("NonSignal");
            out_.attribute("Id", layer.ordinal());
            copy(layer, "Color", {}, Form::attribute);
            enumeration(layer, "Side", mounting_sides, Form::attribute);
            copy(layer, "Name");
            out_.end();
        }
        out_.end();
    }
}

void PcbXmlEncoder::via_styles() {
    const auto vias = pcb_children(board_, "ViaStyles", "ViaStyle");
    out_.begin("ViaStyles");
    if (vias.empty()) {
        // The layout editor can rebuild the net classes when the style table
        // is missing. Supply the empty default while keeping selections unset.
        out_.begin("ViaStyle");
        out_.attribute("Id", std::int64_t{0});
        out_.attribute("Size", 0.);
        out_.attribute("HoleSize", 0.);
        out_.begin("Name"); out_.text(default_pcb_via_style_name); out_.end();
        out_.end();
        notices_.add("pcb-default-via-style", "DIPXML initializes an empty through-via style when the board supplies none.",
            board_, "Net class definitions and existing selections are retained.", Severity::info);
    }
    for (const auto& row : vias) {
        out_.begin("ViaStyle");
        out_.attribute("Id", row.ordinal());
        if (!row.boolean("Through")) {
            const auto first = row.integer("Lay1"), last = row.integer("Lay2");
            if (first == 0 && last == static_cast<std::int64_t>(order_.layers().size()) - 1)
                notices_.add("via-full-stack-span", "Destination represents a full stack span as a through via.", row,
                    "The same current copper layers are spanned.", Severity::info);
            else {
                out_.attribute("Lay1", first);
                out_.attribute("Lay2", last);
            }
        }
        length(row, "Size", {}, Form::attribute);
        length(row, "HoleSize", {}, Form::attribute);
        copy(row, "Name");
        out_.end();
    }
    out_.end();
}

void PcbXmlEncoder::groups() {
    const auto groups = pcb_children(board_, "Groups", "Group");
    if (!groups.empty()) {
        out_.begin("Groups");
        for (const auto& group : groups) {
            out_.begin("Group");
            out_.attribute("Id", group.ordinal());
            fields(group, {"Enabled", "Selected"}, Form::attribute);
            out_.end();
            if (optional_number(group, "X", 0.) != 0. || optional_number(group, "Y", 0.) != 0.)
                notices_.add("group-attributes", "Destination omits group anchor coordinates.", group, "Group membership is retained.");
        }
        out_.end();
    }
}

void PcbXmlEncoder::hierarchy_sheets() {
    const auto sheets = pcb_children(board_, "HierarchySheets", "HSheet");
    if (!sheets.empty()) {
        out_.begin("HierarchySheets");
        for (const auto& sheet : sheets) {
            out_.begin("HSheet");
            copy(sheet, "Number", {}, Form::attribute);
            copy(sheet, "Name");
            out_.begin("UpdateIds");
            for (const auto& block : pcb_children(sheet, "UpdateIds", "UId")) {
                out_.begin("UId");
                copy(block, "Name", "Id", Form::attribute);
                copy(block, "Name");
                out_.end();
            }
            out_.end();
            out_.end();
        }
        out_.end();
    }
}

void PcbXmlEncoder::assembly_variants() {
    const auto variants = pcb_children(board_, "AssemblyVariants", "AssemblyVariant");
    if (!variants.empty()) {
        out_.begin("AssemblyVariants");
        for (const auto& row : variants) copy(row, "AssemblyVariant", "Name");
        out_.end();
    }
}

void PcbXmlEncoder::stack() {
    copy(board_, "LayerStackName");
    const auto materials = pcb_children(board_, "LayerStackItems", "LayerStackItem");
    if (materials.empty()) return;
    out_.begin("LayerStackItems");
    for (const auto& row : materials) {
        out_.begin("LayerStackItem");
        copy(row, "Lay", {}, Form::attribute);
        const auto material = row.child("Material");
        out_.begin("Material");
        enumeration(material, "Type", material_types, Form::attribute);
        fields(material, {"VariableThickness", "Constant"}, Form::attribute);
        length(material, "Thickness", {}, Form::attribute);
        length(material, "TraceWidth", {}, Form::attribute);
        copy(material, "Name");
        out_.end();
        out_.end();
    }
    out_.end();
}

bool PcbXmlEncoder::needs_default_net_class() const {
    if (!order_.classes().empty()) return false;
    const auto nets = child(board_, "Nets");
    return nets.valid() && nets.child_count("Net") != 0;
}

void PcbXmlEncoder::net_classes() {
    const auto& classes = order_.classes();
    if (classes.empty()) {
        if (needs_default_net_class()) write_default_net_class();
        return;
    }
    if (classes.front().ordinal() != 0)
        notices_.add("default-class-position", "Destination saves the default net class first.", board_,
            "Class settings and assignments retain their identities.", Severity::info);
    out_.begin("NetClasses");
    for (const auto& row : classes) {
        const bool uniform = optional_boolean(row, "AllLayers", false);
        const auto properties = order_.layer_rows(row, "LayProperties", "LayProperty", uniform);
        if (!uniform && !properties.empty()) {
            std::unordered_set<std::u16string> names;
            for (const auto& layer : order_.layers())
                if (!names.emplace(layer.text("Name")).second) throw ReferenceError("DIPXML class properties require distinct layer names");
        }
        out_.begin("NetClass");
        out_.attribute("Id", order_.class_number(row));
        out_.attribute("UpdateId", optional_integer(row, "HiddenID", 0));
        constexpr std::string_view kinds[]{"Normal", "Differential Pair"};
        enumeration(row, "Type", kinds, Form::attribute);
        out_.attribute("AllLayers", uniform);
        out_.attribute("AllVias", optional_boolean(row, "AllVias", false));
        fields(row, {"CheckLength", "PerformDRC"}, Form::attribute);
        for (const auto name : {"Phase", "Phase_ErrorLength", "MaxUncoupledLength", "Tolerance"})
            out_.attribute(name, units_.from_shared(optional_number(row, name, 0.)));
        length(row, "LengthDelta", {}, Form::attribute);
        if (optional_number(row, "FixedLength", -1.) != -1.) length(row, "FixedLength", {}, Form::attribute);
        copy(row, "Name");
        out_.begin("LayProperties");
        for (const auto& rule : properties) {
            out_.begin("LayProperty");
            for (const auto name : {"Width", "Clearance", "DifClearance", "Neck_Width", "Neck_DifClearance", "Neck_MaxLength"})
                if (optional_number(rule, name, -1.) != -1.) length(rule, name, {}, Form::attribute);
            for (const auto name : {"MinWidth", "MaxWidth"})
                out_.attribute(name, units_.from_shared(optional_number(rule, name, -1.)));
            copy(rule, "LayerName");
            if (const auto details = child(rule, "ClearanceDetails"); details.valid()) {
                out_.begin("ClearanceDetails");
                for (const auto& column : class_clearance_columns) for (const auto name : column)
                    if (!name.empty() && optional_number(details, name, -1.) != -1.) length(details, name, {}, Form::attribute);
                out_.end();
            }
            out_.end();
        }
        out_.end();
        out_.begin("AllowedVias");
        for (const auto& via : pcb_children(row, "AllowedVias", "ViaStyle")) {
            if (!via.target("Via")) throw ReferenceError("DIPXML allowed via requires a current via style");
            copy(via, "ViaStyle", "Id");
        }
        out_.end();
        out_.begin("Autorouting");
        for (const auto name : {"RoutePriority", "RouteMaxVias", "RouteMaxIncorrectWay"})
            out_.attribute(name, optional_boolean(row, name, false));
        out_.attribute("RouteAllLayers", optional_boolean(row, "RouteAllLayers", false));
        out_.attribute("PriorityValue", projected_pcb_routing_priority(
            row, profile_.compare(dipxml_minimum_priority_version) >= 0, notices_));
        out_.attribute("MaxViasValue", optional_integer(row, "MaxViasValue", 0));
        out_.attribute("MaxIncorrectWayValue", optional_number(row, "MaxIncorrectWayValue", 0.));
        out_.begin("RouteLayers");
        for (const auto& flag : order_.layer_rows(row, "RouteLayers", "Item"))
            scalar("Item", optional_boolean(flag, "Enabled", true));
        out_.end();
        out_.end();
        out_.end();
    }
    out_.end();
}

void PcbXmlEncoder::write_default_net_class() {
    out_.begin("NetClasses");
    out_.begin("NetClass");
    out_.attribute("Id", 0);
    out_.attribute("UpdateId", 0);
    out_.attribute("Type", "Normal");
    out_.attribute("AllLayers", true);
    out_.attribute("AllVias", true);
    out_.attribute("CheckLength", false);
    out_.attribute("PerformDRC", false);
    out_.attribute("Phase", units_.from_shared(6.));
    out_.attribute("Phase_ErrorLength", units_.from_shared(15.));
    out_.attribute("MaxUncoupledLength", units_.from_shared(30.));
    out_.attribute("Tolerance", units_.from_shared(6.));
    out_.attribute("LengthDelta", units_.from_shared(7.62));
    scalar("Name", std::u16string{u"Default"});
    out_.begin("LayProperties");
    out_.begin("LayProperty");
    out_.attribute("Width", 0.);
    out_.attribute("Clearance", 0.);
    out_.attribute("MinWidth", units_.from_shared(.03));
    out_.attribute("MaxWidth", units_.from_shared(300.));
    out_.begin("LayerName");
    out_.end();
    out_.begin("ClearanceDetails");
    out_.end();
    out_.end();
    out_.end();
    out_.begin("AllowedVias");
    scalar("ViaStyle", std::int64_t{0});
    out_.end();
    out_.begin("Autorouting");
    out_.attribute("RoutePriority", false);
    out_.attribute("RouteMaxVias", false);
    out_.attribute("RouteMaxIncorrectWay", false);
    out_.attribute("RouteAllLayers", true);
    out_.attribute("PriorityValue", profile_.compare(dipxml_minimum_priority_version) >= 0 ? 1 : 0);
    out_.attribute("MaxViasValue", 10'000);
    out_.attribute("MaxIncorrectWayValue", 30'000);
    out_.begin("RouteLayers");
    out_.end();
    out_.end();
    out_.end();
    out_.end();
    notices_.add("pcb-xml-default-net-class", "DIPXML initializes a default routing class for the board's nets.",
        board_, "DipTrace uses it when the nets have no class selected.", Severity::info);
}

void PcbXmlEncoder::class_clearances() {
    const auto source = child(board_, "ClassClearances");
    if (!source.valid() && !board_.has("ClassToClass")) return;
    std::map<std::pair<std::int64_t, std::int64_t>, Record> cells;
    for (const auto& row : pcb_children(board_, "ClassClearances", "Cell")) {
        auto first = order_.class_number(row.target("Class1")), second = order_.class_number(row.target("Class2"));
        if (first < 0 || second < 0) throw ReferenceError("DIPXML class clearance requires two current net classes");
        if (!cells.emplace(std::minmax(first, second), row).second)
            throw ReferenceError("duplicate PCB class clearance for one unordered class pair");
    }
    const auto value = [&](const Record& row) {
        if (std::holds_alternative<Null>(row.get("Clearance", Null{}))) return -1.;
        const auto length = units_.from_shared(row.number("Clearance"));
        if (length == -1.) throw std::invalid_argument("DIPXML class clearance collides with its inherited value marker");
        return length;
    };
    out_.begin("ClassToClass");
    copy(board_, "Enabled", "ClassToClass", Form::attribute);
    if (cells.empty()) {
        out_.end();
        return;
    }
    out_.begin("CTC_Cells");
    for (const auto& [keys, row] : cells) {
        out_.begin("Cell");
        out_.attribute("NetClass1", keys.first);
        out_.attribute("NetClass2", keys.second);
        if (optional_boolean(row, "AllLayers", true)) {
            if (row.child_count("LayerClearances")) throw ReferenceError("uniform class clearance has layer-specific data");
            out_.attribute("Clearance", value(row));
        } else {
            if (!std::holds_alternative<Null>(row.get("Clearance", Null{})))
                throw ReferenceError("layer-specific class clearance has a uniform value");
            out_.begin("LayerClearances");
            const auto layers = order_.layer_rows(row, "LayerClearances", "LayerClearance");
            if (layers.size() != order_.layers().size()) throw ReferenceError("DIPXML class clearance needs a rule for every copper layer");
            for (const auto& rule : layers) {
                out_.begin("LayerClearance");
                copy(rule, "Id", "Lay", Form::attribute);
                out_.attribute("Clearance", value(rule));
                out_.end();
            }
            out_.end();
        }
        out_.end();
    }
    out_.end();
    out_.end();
}

void PcbXmlEncoder::drc_profile(const Record& profile, bool previous) {
    const auto uniform = optional_boolean(profile, "AllLayers", false);
    out_.begin(previous ? "LastDRC" : "DRC");
    out_.attribute("AllLayers", uniform);
    for (const auto name : pcb_drc_check_flags) copy(profile, name, {}, Form::attribute);
    length(profile, "SilkClearance", {}, Form::attribute);
    if (current()) copy(profile, "Name", {}, Form::attribute);
    else if (!profile.text("Name").empty())
        notices_.add("drc-profile-name", "This DIPXML revision omits the design-rule profile name.",
            profile, "The active rules and their limits are retained.");
    if (!previous) fields(profile, {"ShowList", "RealTimeMode", "DRCDone"});
    else if (profile.has("ShowList") || profile.has("RealTimeMode") || profile.has("DRCDone"))
        notices_.add("previous-check-ui", "Destination omits check-window state from the previous rules.", profile,
            "The previous design rules remain available.", Severity::info);
    out_.begin("LayClearances");
    for (const auto& rule : order_.layer_rows(profile, "LayClearances", "LayClearance", uniform)) {
        out_.begin("LayClearance");
        out_.attribute("Lay", uniform ? std::int64_t{0} : rule.integer("Lay"));
        // The XML reader supplies zero for omitted same-net values. Materialize
        // the model's inherited setting when the field was absent instead.
        for (const auto name : pcb_drc_same_net_fields)
            out_.attribute(name, units_.from_shared(optional_number(rule, name, -1.)));
        if (const auto details = child(rule, "ClearanceDetails"); details.valid()) {
            out_.begin("ClearanceDetails");
            for (const auto& column : drc_clearance_columns) for (const auto name : column)
                if (!name.empty() && optional_number(details, name, -1.) != -1.) length(details, name, {}, Form::attribute);
            out_.end();
        }
        out_.end();
    }
    out_.end();
    out_.begin("LaySizes");
    for (const auto& rule : order_.layer_rows(profile, "LaySizes", "LaySize", uniform)) {
        out_.begin("LaySize");
        out_.attribute("Lay", uniform ? std::int64_t{0} : rule.integer("Lay"));
        for (const auto name : pcb_drc_size_fields) length(rule, name, {}, Form::attribute);
        out_.end();
    }
    out_.end();
    out_.end();
}

void PcbXmlEncoder::design_rules() {
    const auto active = child(board_, "DRC"), previous = child(board_, "LastDRC");
    if (active.valid()) drc_profile(active, false);
    if (!previous.valid()) return;
    if (current()) drc_profile(previous, true);
    else {
        const bool same = equal_pcb_drc_profiles(active, previous, order_);
        notices_.add("previous-design-rules", same ? "Destination omits previous check rules identical to the current rules."
            : "Destination omits the separate previous design-rule settings.", previous,
            "The current rules are retained.", same ? Severity::info : Severity::warning);
    }
}

void PcbXmlEncoder::routing_settings(const Record& routing) {
    constexpr std::string_view routers[]{"Shape", "Grid"};
    out_.begin("Routing");
    enumeration(routing, "Router", routers);
    struct Fallback {
        std::optional<double> value;
        bool conflicting = false;

        void add(double candidate) {
            if (candidate > 0.) return;
            if (!value) value = candidate;
            else if (*value != candidate) conflicting = true;
        }
    };
    Fallback width, clearance;
    for (const auto& net_class : order_.classes()) {
        if (optional_integer(net_class, "Type", 0) != 1) continue;
        const auto uniform = optional_boolean(net_class, "AllLayers", false);
        for (const auto& rule : order_.layer_rows(net_class, "LayProperties", "LayProperty", uniform)) {
            width.add(optional_number(rule, "Width", -1.));
            clearance.add(optional_number(rule, "Clearance", -1.));
            clearance.add(optional_number(rule, "DifClearance", -1.));
        }
    }
    const auto write_fallback = [&](std::string_view name, const Fallback& fallback) {
        if (!fallback.value) {
            if (needs_default_net_class()) scalar(name, 0.);
            else length(routing, name);
            return;
        }
        // Positive default rules are already explicit in the class. A
        // nonpositive default and the pair entries share the XML fallback.
        auto value = fallback.conflicting ? -1. : *fallback.value;
        if (!std::holds_alternative<Null>(routing.get(name, Null{}))) {
            const auto default_value = routing.number(name);
            if (default_value <= 0.) value = default_value;
        }
        scalar(name, units_.from_shared(value), Form::element);
        if (fallback.conflicting || value != *fallback.value)
            notices_.add("xml-differential-class-fallback", "DIPXML shares a routing fallback among classes.", routing,
                std::string(name) + " cannot retain distinct nonpositive class values.", Severity::warning);
    };
    write_fallback("TraceWidth", width);
    write_fallback("TraceClearance", clearance);
    for (const auto name : {"BoardClearance", "ViaSize", "ViaHole", "FanoutLength"}) length(routing, name);
    if (optional_number(routing, "PadClearance", 0.) != 0. || optional_integer(routing, "ViaApply", 0) != 0)
        notices_.add("routing-default-options", "Destination omits separate default pad clearance and via-application choices.",
            routing, "Trace settings remain available.");
    out_.end();
}

void PcbXmlEncoder::panel() {
    const auto layout = child(board_, "Panel");
    if (!layout.valid() && !board_.has("PanelX") && !board_.has("PanelY") && !board_.has("PanelDX") && !board_.has("PanelDY")
            && !board_.has("RailShow") && !board_.has("RailLeft") && !board_.has("RailRight") && !board_.has("RailTop") && !board_.has("RailBottom")) return;
    out_.begin("Panel");
    copy(board_, "Columns", "PanelX", Form::attribute);
    copy(board_, "Rows", "PanelY", Form::attribute);
    length(board_, "ColumnSpacing", "PanelDX", Form::attribute);
    length(board_, "RowSpacing", "PanelDY", Form::attribute);
    copy(board_, "RailShow", {}, Form::attribute);
    for (const auto name : {"RailLeft", "RailRight", "RailTop", "RailBottom"}) {
        if (current()) length(board_, name, {}, Form::attribute); else copy(board_, name, {}, Form::attribute);
    }
    if (layout.valid()) {
        enumeration(layout, "Type", panel_types, Form::attribute);
        fields(layout, {"TabsDone", "KeepMaterial", "BorderTabs", "PanelizeSingle"}, Form::attribute);
        for (const auto name : {"TabWidth", "TabRadius", "TabStep", "HoleDiam", "HoleStep", "HoleInset", "HoleKeepout", "CombinedRadius"}) {
            if (current()) length(layout, name, {}, Form::attribute); else copy(layout, name, {}, Form::attribute);
        }
        for (const auto [name, spacing] : {std::pair{"LeftGap", "PanelDX"}, {"RightGap", "PanelDX"}, {"TopGap", "PanelDY"}, {"BottomGap", "PanelDY"}}) {
            if (!layout.has(name)) continue;
            if (initial_profile()) {
                if (layout.number(name) != optional_number(board_, spacing, 0.))
                    notices_.add("panel-side-gaps", "Destination omits independent panel-side spacing.", layout,
                        "Copy spacing remains available.");
            } else if (current()) length(layout, name, {}, Form::attribute); else copy(layout, name, {}, Form::attribute);
        }
        for (const std::string_view name : {"HorzTabsX", "VertTabsY"}) {
            const auto points = pcb_children(layout, name, "Item");
            if (points.empty()) continue;
            out_.begin(name);
            for (const auto& point : points) scalar("Item", units_.from_shared(point.number("Position")) * (name == "VertTabsY" ? -1. : 1.));
            out_.end();
        }
    }
    out_.end();
}

void PcbXmlEncoder::sheet() {
    const auto sheet = child(board_, "SheetSettings");
    if (!sheet.valid() && !root_.has("Scale") && !root_.has("Xpos") && !root_.has("Ypos")) return;
    out_.begin("SheetSettings");
    copy(root_, "Scale");
    if (root_.has("Xpos") || root_.has("Ypos")) {
        const auto pos = units_.xml_point({optional_number(root_, "Xpos", 0.), optional_number(root_, "Ypos", 0.)});
        scalar("Xpos", pos.x);
        scalar("Ypos", pos.y);
    }
    for (const auto key : {"SheetWidth", "SheetHeight", "LeftMargin", "TopMargin", "RightMargin", "BottomMargin"}) length(sheet, key);
    fields(sheet, {"DisplayTitles", "DisplaySheet"});
    if (const auto zones = child(sheet, "BorderZones"); zones.valid()) {
        out_.begin("BorderZones");
        fields(zones, {"Visible", "Border", "HorzZones", "VertZones", "Standard", "FontName"});
        length(zones, "HorzBorderSize");
        length(zones, "VertBorderSize");
        if (zones.has("FontLineWidth")) {
            const auto stroke = zones.number("FontLineWidth");
            scalar("FontLineWidth", stroke < 0. ? stroke : units_.from_shared(stroke));
        }
        font_size(zones, "FontSize");
        out_.end();
    }
    write_xml_title_blocks(out_, units_, sheet, true, current(), notices_);
    out_.end();
}

void PcbXmlEncoder::markings() {
    out_.begin("Markings");
    scalar("CompRotate", optional_boolean(board_, "CompRotate", pcb_default_rotate_markings));
    copy(board_, "FontVector", "PatternFontVector");
    copy(board_, "FontName", "CompFontName");
    copy(board_, "FontWidth", "PatternFontWidth");
    copy(board_, "FontScale", "PatternFontScale");
    font_size(board_, "CompFontSize");
    const auto mono = optional_boolean(board_, "CompFontMono", false);
    if (current()) {
        if (optional_boolean(board_, "PatternFontVector", true) || mono) scalar("FontMono", mono);
    } else if (mono)
        notices_.add("monospaced-font", "Destination omits monospaced vector-font selection.", board_, "Current font settings remain editable.");
    for (const auto label : pcb_marking_labels) {
        const auto silk = pcb_marking_prefix(label, "_Global_", "Silk"), assy = pcb_marking_prefix(label, "_Global_", "Assy");
        if (!board_.has(silk + "Show") && !board_.has(silk + "Align") && !board_.has(assy + "Show") && !board_.has(assy + "Align")) continue;
        out_.begin(std::string(label) + "Global");
        for (const auto side : pcb_marking_sides) {
            const auto base = pcb_marking_prefix(label, "_Global_", side);
            const auto name = std::string(side);
            out_.attribute(name + "Show", xml_label(optional_integer(board_, base + "Show", 0), shows));
            out_.attribute(name + "Align", xml_label(optional_integer(board_, base + "Align", 0), alignments));
        }
        out_.end();
    }
    const auto users = pcb_children(board_, "Userfields_Global", "UserField");
    if (!users.empty()) {
        out_.begin("AddFieldsGlobal");
        for (const auto& user : users) {
            out_.begin("AddField");
            for (const auto side : pcb_marking_sides) {
                const auto name = std::string(side);
                enumeration(user, name + "Show", shows, Form::attribute);
                enumeration(user, name + "Align", alignments, Form::attribute);
            }
            copy(user, "Name");
            out_.end();
        }
        out_.end();
    }
    out_.end();
}

void PcbXmlEncoder::layer_panel(const Record& settings) {
    const auto panel = child(settings, "LayerPanel");
    const auto layers = pcb_children(board_, "NonSignals", "NonSignal");
    if (!panel.valid() && std::ranges::none_of(layers, [](const Record& row) { return row.has("Visible"); })) return;
    out_.begin("LayerPanel");
    fields(panel, {"TopAssy", "TopMask", "TopPaste", "BotAssy", "BotMask", "BotPaste", "TopTerminals", "BotTerminals",
        "TopCourtyard", "BotCourtyard", "TopOutline", "BotOutline", "TopDimensions", "BotDimensions"}, Form::attribute);
    if (panel.valid() && panel.has("Board")) notices_.add("xml-board-outline-visibility", "Destination omits the outline display preference.",
        panel, "The outline geometry remains available.", panel.boolean("Board") ? Severity::info : Severity::warning);
    bool gap = false;
    for (const auto& layer : layers) {
        if (!layer.has("Visible")) { gap = true; continue; }
        if (gap) throw ReferenceError("DIPXML cannot skip a custom layer in the visibility list at " + layer.path());
        copy(layer, "NonSignal", "Visible");
    }
    out_.end();
}

void PcbXmlEncoder::settings() {
    const auto settings = child(board_, "Settings");
    out_.begin("Settings");
    markings();
    assembly_variants();
    if (settings.valid()) {
        out_.begin("Grid");
        copy(settings, "Visible", "GridEnabled");
        copy(settings, "Snap", "GridSnap");
        copy(settings, "YIdentical", "YGridIdentical");
        length(settings, "Size", "GridSize");
        length(settings, "YSize", "YGridSize");
        out_.end();
        out_.begin("Assembly");
        for (const auto [name, own] : {std::pair{"Pads", "AssyPads"}, {"Silk", "AssySilk"}, {"CompBorders", "AssyPatBorders"},
                {"BoardOutline", "AssyBoardOutline"}}) copy(settings, name, own);
        out_.end();
        out_.begin("LineWidth");
        for (const auto [name, own] : {std::pair{"Silk", "SilkLineWidth"}, {"Table", "TableLineWidth"}, {"Titles", "TitlesLineWidth"},
                {"BoardOutline", "BoardOutlineWidth"}, {"Assembly", "AssemblyWidth"}, {"CompOutline", "CompOutlineWidth"},
                {"Courtyard", "CourtyardWidth"}}) length(settings, name, own);
        out_.end();
        if (const auto routing = child(settings, "Routing"); routing.valid()) routing_settings(routing);
        fields(settings, {"StackLength", "SignalDelayLength", "ShowCompFiducials", "FlipTextAuto", "EditInactiveLayer"});
        length(settings, "SolderMaskSwell");
        length(settings, "PasteMaskShrink");
        constexpr std::string_view modes[]{"Current Only", "All Layers", "Contrast"}, jumper_layers[]{"Silk", "Assembly", "Signal", "Do Not Show"};
        enumeration(settings, "LayerDisplayMode", modes);
        enumeration(settings, "JumperLayer", jumper_layers);
    }
    if (board_.has("OriginX") || board_.has("OriginY") || (settings.valid() && (settings.has("OriginEnabled") || settings.has("AxisColor")))) {
        out_.begin("Origin");
        copy(settings, "Visible", "OriginEnabled");
        copy(settings, "AxisColor");
        const auto position = units_.xml_point({optional_number(board_, "OriginX", 0.), optional_number(board_, "OriginY", 0.)});
        scalar("X", position.x);
        scalar("Y", position.y);
        out_.end();
    }
    layer_panel(settings);
    if (board_.has("RelSchem") || board_.has("RelSchem_Variable")) {
        out_.begin("RelatedSchem");
        copy(board_, "Path", "RelSchem");
        copy(board_, "Var", "RelSchem_Variable");
        out_.end();
    }
    copy(board_, "TopComponentLock", "Toplock");
    copy(board_, "BottomComponentLock", "Bottomlock");
    copy(board_, "LockNetStructure");
    if (project_dir_override_) scalar("ProjectDir", *project_dir_override_);
    else copy(board_, "ProjectDir");
    if (current()) copy(board_, "SchemNetClasses");
    else if (optional_boolean(board_, "SchemNetClasses", false))
        notices_.add("schematic-net-classes", "Destination omits schematic net-class synchronization.", board_, "Current net-class settings remain.");
    out_.end();
}

void PcbXmlEncoder::connectivity_check() {
    if (const auto check = child(board_, "ConnectivityCheck"); check.valid()) {
        out_.begin("ConnectivityCheck");
        fields(check, {"Traces", "Shapes", "CopperPours"}, Form::attribute);
        out_.end();
    }
}

void PcbXmlEncoder::paths() {
    const bool header = board_.has("ProjectLibs_Name") || board_.has("ProjectLibs_Type") || board_.has("ProjectLibs_Content");
    const auto folders = pcb_children(board_, "ProjectLibs_Folders", "Folder"), libraries = pcb_children(board_, "ProjectLibs_Libs", "Lib");
    if (!header && folders.empty() && libraries.empty() && !board_.has("ProjectLibs_Sorted")) return;
    out_.begin("ProjectLibs");
    if (header || board_.has("ProjectLibs_Sorted")) out_.attribute("Sorted", optional_boolean(board_, "ProjectLibs_Sorted", false));
    const auto list = [&](std::string_view name, std::string_view element, std::span<const Record> rows) {
        if (rows.empty()) return;
        out_.begin(name);
        for (const auto& row : rows) {
            out_.begin(element);
            copy(row, "Path");
            copy(row, "Var", "VariablePath");
            out_.end();
        }
        out_.end();
    };
    list("Folders", "Folder", folders);
    list("Libs", "Lib", libraries);
    if (header) {
        const bool standard = board_.get("ProjectLibs_Name", u"Project Libraries") == Value{u"Project Libraries"}
            && optional_integer(board_, "ProjectLibs_Type", 2) == 2 && optional_integer(board_, "ProjectLibs_Content", 0) == 0;
        notices_.add("project-library-header", "Destination initializes its standard project-library header.", board_,
            "The project library paths remain available.", standard ? Severity::info : Severity::warning);
    }
    out_.end();
}

void PcbXmlEncoder::encode() {
    require_board_coverage(board_);
    if (auto* report = options_diagnostics_.report) {
        std::vector<std::string> disabled, enabled;
        const auto prefix = board_.path() + '/';
        for (const auto name : assembly_object_fields) if (board_.has(name))
            (board_.boolean(name) ? enabled : disabled).push_back(prefix + std::string(name));
        if (!disabled.empty()) report->notices.push_back({"pcb-xml-assembly-object-defaults", "dipxml",
            "DIPXML omits disabled assembly-object choices.", std::move(disabled),
            "Binary output restores the disabled choices.", Severity::info, Operation::export_,
            options_diagnostics_.file, options_diagnostics_.label});
        if (!enabled.empty()) report->notices.push_back({"assembly-object-choices", "dipxml",
            "DIPXML omits enabled assembly-object choices.", std::move(enabled),
            "Assembly display settings remain available.", Severity::warning, Operation::export_,
            options_diagnostics_.file, options_diagnostics_.label});
    }
    for (const auto name : {"UserField1", "UserField2"}) if (board_.has(name)) {
        const bool empty = board_.text(name).empty();
        notices_.add(empty ? "empty-document-fields" : "document-fields", "Destination omits a legacy document field.", board_,
            "The source document continues to hold its text.", empty ? Severity::info : Severity::warning);
    }
    out_.begin("Source");
    out_.attribute("Type", "DipTrace-PCB");
    out_.attribute("Version", name_);
    out_.attribute("Units", unit_name(units_.unit()));
    library_catalogues();
    out_.begin("Board");
    outline();
    panel();
    sheet();
    settings();
    paths();
    board_layers();
    stack();
    hierarchy_sheets();
    via_styles();
    net_classes();
    class_clearances();
    design_rules();
    connectivity_check();
    length_rules();
    placed_components();
    ratlines();
    const auto pairs = pcb_children(board_, "DifferentialPairs", "DifferentialPair");
    index_differential_pairs(pairs);
    nets();
    differential_pairs(pairs, false);
    differential_pairs(pcb_children(board_, "RemovedDifferentialPairs", "RemovedDifferentialPair"), true);
    const auto filled = pours();
    drawings();
    design_checks();
    tables();
    dimensions();
    groups();
    if (!filled.empty()) write_pour_fills(filled);
    out_.end();
    out_.end();
}

} // namespace diptrace::detail

namespace diptrace::pcb {
namespace {
constexpr auto output_versions = [] {
    std::array<int, std::size(detail::pcb_xml_output_versions)> versions{};
    for (std::size_t i = 0; i < versions.size(); ++i) versions[i] = detail::pcb_xml_output_versions[i].first;
    return versions;
}();
}

std::span<const int> xml_write_versions() noexcept { return output_versions; }
int xml_default_write_version() noexcept { return detail::pcb_xml_default_output_version; }

std::string_view xml_write_declaration(int version) {
    for (const auto& [revision, name] : detail::pcb_xml_output_versions) if (revision == version) return name;
    throw UnsupportedFileError("unsupported PCB XML output revision", "pcb", "dipxml", version, "version");
}

namespace {
std::string write_document(std::ostream* stream, const Document& document, const XmlOutputContext& context) {
    return detail::write_xml(stream, context.diagnostics, "dipxml", {}, [&](xml::Writer& output) {
        detail::PcbXmlEncoder(output, document, context).encode();
    });
}
}

std::string write_dipxml(const Document& document, const XmlOutputContext& context) {
    return write_document(nullptr, document, context);
}
void write_dipxml_to(std::ostream& stream, const Document& document, const XmlOutputContext& context) {
    (void)write_document(&stream, document, context);
}

} // namespace diptrace::pcb
