#include "pcb_xml_input.hpp"
#include "pcb_import_placement.hpp"
#include "pcb_markings.hpp"

#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/unicode.hpp>

namespace diptrace::detail {
namespace {
constexpr std::string_view show[]{"Common", "Show", "Hide"};
constexpr std::string_view alignment[]{"Common", "Center", "Top", "Bottom", "Left", "Right", "Corner", "Auto", "Position"};

std::int64_t choice(XMLFields& fields, std::string_view name, std::span<const std::string_view> labels) {
    const auto item = fields.take(name);
    return item ? item->choice(labels) : 0;
}

} // namespace

std::optional<double> PcbXmlInput::font_size(XMLFields& fields) {
    std::optional<double> size;
    if (const auto legacy = fields.take("FontSize")) size = legacy->number();
    if (const auto current = fields.take("FontSizeFloat")) size = current->number();
    return size;
}

Value PcbXmlInput::value(const XMLValue& input, Measure how) const {
    switch (how) {
    case Measure::boolean: return input.boolean();
    case Measure::text: return input.text();
    case Measure::integer: return input.integer();
    case Measure::number: return input.number();
    case Measure::length: return units_.to_shared(input.number());
    case Measure::stroke: {
        const auto length = input.number();
        return length < 0 ? length : units_.to_shared(length);
    }
    }
    throw std::logic_error("unknown PCB XML field measure");
}

void PcbXmlInput::transfer(Frame& row, Node target, std::string_view type, std::initializer_list<Property> properties) {
    std::vector<NamedValue> output;
    for (const auto& property : properties)
        if (const auto input = row.fields.take(property.source)) output.push_back({std::string(property.target), value(*input, property.how)});
    if (!output.empty()) rows_.update(type, target, output);
}

void PcbXmlInput::fields(Frame& row, Node target, std::string_view type, Measure how, std::initializer_list<std::string_view> names) {
    std::vector<NamedValue> output;
    for (const auto name : names)
        if (const auto input = row.fields.take(name)) output.push_back({std::string(name), value(*input, how)});
    if (!output.empty()) rows_.update(type, target, output);
}

double PcbXmlInput::panel_length(double value) const { return current_xml_fields_ ? units_.to_shared(value) : value; }

geometry::Point PcbXmlInput::point(XMLFields& fields, std::string_view x, std::string_view y, bool required) const {
    return units_.from_xml(required ? geometry::Point{fields.required(x).number(), fields.required(y).number()}
                                    : geometry::Point{fields.number(x, 0.), fields.number(y, 0.)});
}

bool PcbXmlInput::settings(Frame& row, const Frame& parent) {
    using enum Measure;
    auto& f = row.fields;
    const auto node = row.node;
    const auto type = "PcbSettings";
    switch (row.tag) {
    case Tag::settings: {
        fields(row, node, type, boolean, {"StackLength", "SignalDelayLength", "ShowCompFiducials", "FlipTextAuto", "EditInactiveLayer"});
        fields(row, node, type, length, {"SolderMaskSwell", "PasteMaskShrink"});
        transfer(row, board(), "Board", {{"TopComponentLock", "Toplock", boolean}, {"BottomComponentLock", "Bottomlock", boolean}});
        fields(row, board(), "Board", boolean, {"LockNetStructure", "SchemNetClasses"});
        fields(row, board(), "Board", Measure::text, {"ProjectDir"});
        constexpr std::string_view displays[]{"Current Only", "All Layers", "Contrast"};
        constexpr std::string_view jumpers[]{"Silk", "Assembly", "Signal", "Do Not Show"};
        if (f.has("LayerDisplayMode")) rows_.update(type, node, {{"LayerDisplayMode", choice(f, "LayerDisplayMode", displays)}});
        if (f.has("JumperLayer")) rows_.update(type, node, {{"JumperLayer", choice(f, "JumperLayer", jumpers)}});
        break;
    }
    case Tag::grid:
        transfer(row, node, type, {{"Visible", "GridEnabled", boolean}, {"Snap", "GridSnap", boolean},
            {"YIdentical", "YGridIdentical", boolean}, {"Size", "GridSize", length}, {"YSize", "YGridSize", length}});
        break;
    case Tag::origin: {
        transfer(row, node, type, {{"Visible", "OriginEnabled", boolean}, {"AxisColor", "AxisColor", integer}});
        const auto [x, y] = point(f, "X", "Y");
        rows_.update("Board", board(), {{"OriginX", x}, {"OriginY", y}});
        break;
    }
    case Tag::assembly:
        transfer(row, node, type, {{"Pads", "AssyPads", boolean}, {"Silk", "AssySilk", boolean},
            {"CompBorders", "AssyPatBorders", boolean}, {"BoardOutline", "AssyBoardOutline", boolean}});
        break;
    case Tag::widths:
        transfer(row, node, type, {{"Silk", "SilkLineWidth", length}, {"Table", "TableLineWidth", length},
            {"Titles", "TitlesLineWidth", length}, {"BoardOutline", "BoardOutlineWidth", length}, {"Assembly", "AssemblyWidth", length},
            {"CompOutline", "CompOutlineWidth", length}, {"Courtyard", "CourtyardWidth", length}});
        break;
    case Tag::routing: {
        constexpr std::string_view routers[]{"Shape", "Grid"};
        if (f.has("Router")) rows_.update("PcbRoutingSettings", node, {{"Router", choice(f, "Router", routers)}});
        fields(row, node, "PcbRoutingSettings", length, {"BoardClearance", "ViaSize", "ViaHole", "FanoutLength"});
        if (const auto input = f.take("TraceWidth")) default_trace_width_ = units_.to_shared(input->number());
        if (const auto input = f.take("TraceClearance")) default_trace_clearance_ = units_.to_shared(input->number());
        break;
    }
    case Tag::layer_panel:
        fields(row, node, "PcbLayerPanel", boolean, {"TopAssy", "TopMask", "TopPaste", "BotAssy", "BotMask", "BotPaste", "Board",
            "TopTerminals", "BotTerminals", "TopCourtyard", "BotCourtyard", "TopOutline", "BotOutline", "TopDimensions", "BotDimensions"});
        break;
    case Tag::visibility:
        visibility_.push_back(XMLValue(row.content, XMLRole::boolean, row.position).boolean());
        break;
    case Tag::markings:
        transfer(row, board(), "Board", {{"FontName", "CompFontName", Measure::text}, {"CompRotate", "CompRotate", boolean},
            {"FontVector", "PatternFontVector", boolean}, {"FontMono", "CompFontMono", boolean},
            {"FontWidth", "PatternFontWidth", number}, {"FontScale", "PatternFontScale", number}});
        if (const auto size = font_size(f)) rows_.update("Board", board(), {{"CompFontSize", *size}});
        if (!rows_.child(board(), "Userfields_Global")) (void)rows_.append("PcbGlobalUserFields", board(), "Userfields_Global");
        break;
    case Tag::global_caption: case Tag::user_caption: {
        const bool user = row.tag == Tag::user_caption;
        std::vector<NamedValue> values;
        if (user) values.push_back({"Name", f.text("Name", u"")});
        for (const auto side : pcb_marking_sides) {
            const auto stem = user ? std::string(side) : pcb_marking_prefix(std::string_view(row.name).substr(0, row.name.size() - 6), "_Global_", side);
            values.push_back({stem + "Show", choice(f, std::string(side) + "Show", show)});
            values.push_back({stem + "Align", choice(f, std::string(side) + "Align", alignment)});
        }
        rows_.update(user ? "PcbGlobalUserField" : "Board", node, values);
        break;
    }
    case Tag::connectivity:
        fields(row, node, "PcbConnectivityCheck", boolean, {"Traces", "Shapes", "CopperPours"});
        break;
    case Tag::sheet: {
        fields(row, node, "PcbSheetSettings", length, {"SheetWidth", "SheetHeight", "LeftMargin", "TopMargin", "RightMargin", "BottomMargin"});
        fields(row, node, "PcbSheetSettings", boolean, {"DisplayTitles", "DisplaySheet"});
        fields(row, root(), "PcbDocument", number, {"Scale"});
        const auto [x, y] = point(f, "Xpos", "Ypos");
        rows_.update("PcbDocument", root(), {{"Xpos", x}, {"Ypos", y}});
        break;
    }
    case Tag::border:
        fields(row, node, "PcbBorderZones", boolean, {"Visible", "Border"});
        fields(row, node, "PcbBorderZones", integer, {"HorzZones", "VertZones", "Standard"});
        fields(row, node, "PcbBorderZones", Measure::text, {"FontName"});
        fields(row, node, "PcbBorderZones", length, {"HorzBorderSize", "VertBorderSize"});
        fields(row, node, "PcbBorderZones", stroke, {"FontLineWidth"});
        if (const auto size = font_size(f)) rows_.update("PcbBorderZones", node, {{"FontSize", *size}});
        break;
    case Tag::panel: {
        constexpr std::string_view types[]{"V-Scoring", "Tab Routing"};
        transfer(row, board(), "Board", {{"Columns", "PanelX", integer}, {"Rows", "PanelY", integer},
            {"ColumnSpacing", "PanelDX", length}, {"RailShow", "RailShow", boolean}});
        if (const auto spacing = f.take("RowSpacing"))
            rows_.update("Board", board(), {{"PanelDY", units_.to_shared(spacing->number()) * (legacy_xml_43_ ? -1. : 1.)}});
        for (const auto name : {"RailLeft", "RailRight", "RailTop", "RailBottom"})
            if (const auto input = f.take(name)) rows_.update("Board", board(), {{name, panel_length(input->number())}});
        if (f.has("Type")) rows_.update("PcbPanel", node, {{"Type", choice(f, "Type", types)}});
        fields(row, node, "PcbPanel", integer, {"BorderTabs"});
        fields(row, node, "PcbPanel", boolean, {"TabsDone", "KeepMaterial", "PanelizeSingle"});
        for (const auto name : {"TabWidth", "TabRadius", "TabStep", "HoleDiam", "HoleStep", "HoleInset", "HoleKeepout",
                "CombinedRadius", "LeftGap", "RightGap", "TopGap", "BottomGap"})
            if (const auto input = f.take(name)) rows_.update("PcbPanel", node, {{name, panel_length(input->number())}});
        for (const auto name : {"HorzTabsX", "VertTabsY"})
            if (!rows_.child(node, name)) (void)rows_.append("PcbPanelTabPositions", node, name);
        break;
    }
    case Tag::tab: {
        const auto raw = XMLValue(row.content, XMLRole::number, row.position).number();
        const auto position = legacy_xml_43_ ? raw : units_.to_shared(raw) * (parent.tag == Tag::tabs_y ? -1. : 1.);
        (void)rows_.append("PcbPanelTabPosition", parent.node, "Item", {{"Position", position}});
        break;
    }
    case Tag::related: case Tag::path: {
        const auto actual = f.text("Path", u"");
        const auto variable = f.text("Var", actual);
        if (row.tag == Tag::related) rows_.update("Board", board(), {{"RelSchem", actual}, {"RelSchem_Variable", variable}});
        else rows_.update("LibraryPath", node, {{"Path", actual}, {"VariablePath", variable}});
        break;
    }
    case Tag::project:
        initialize_project_library_settings(rows_, board(), "Board", f.boolean("Sorted", false));
        break;
    case Tag::hierarchy_sheet:
        rows_.update("SchematicHierarchySheet", node, {{"Name", f.text("Name", u"")}});
        if (!rows_.child(node, "UpdateIds")) (void)rows_.append("SchematicHierarchyBlocks", node, "UpdateIds");
        break;
    case Tag::block:
        rows_.update("SchematicHierarchyBlock", node, {{"Name", f.text("Name", u"")}});
        index_pcb_hierarchy_block(hierarchy_blocks_, rows_.integer("SchematicHierarchyBlock", node, "Id"), node);
        break;
    default: return false;
    }
    return true;
}

} // namespace diptrace::detail
