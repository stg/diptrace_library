#include "pcb_dip_input.hpp"
#include "binary_grid_input.hpp"
#include "pcb_graphic_geometry.hpp"
#include "pcb_import.hpp"

#include <diptrace/detail/binary_footprint_input.hpp>
#include <algorithm>
#include <numbers>
#include <unordered_map>
#include <unordered_set>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;
constexpr std::int64_t custom_table_layer = 4;

std::optional<Node> custom_layer(const DipPreamble& head, std::int64_t key) {
    if (key < 0) return {};
    if (static_cast<std::uint64_t>(key) < head.non_signals.size()) {
        const auto& [saved, layer] = head.non_signals[static_cast<std::size_t>(key)];
        if (saved == key) return layer;
        if (saved < 0) {
            bool ordered = true;
            for (std::size_t i = 0; i < head.non_signals.size(); ++i) {
                const auto number = head.non_signals[i].first;
                if (number >= 0 && static_cast<std::uint64_t>(number) != i) {
                    ordered = false;
                    break;
                }
            }
            if (ordered) return layer;
        }
    }
    for (const auto& [saved, layer] : head.non_signals) if (saved == key) return layer;
    return {};
}

struct LegacyDrawingPlacement {
    double angle, width = 0., height = 0.;
};

LegacyDrawingPlacement modernize_drawing(std::int64_t& type, std::int64_t orientation, std::vector<geometry::Point>& points) {
    LegacyDrawingPlacement style{static_cast<double>(orientation) * std::numbers::pi / 2.};
    if (points.size() < 2) return style;
    auto first = points[0], opposite = points[1];
    if (type == 7) {
        const auto left = std::min(first.x, opposite.x), top = std::min(first.y, opposite.y);
        style = {0., std::max(first.x, opposite.x) - left, std::max(first.y, opposite.y) - top};
        first = {left, top};
        orientation = 0;
    }
    if (type == 6 || type == 7) {
        const std::array corners{first, geometry::Point{first.x, opposite.y}, opposite, geometry::Point{opposite.x, first.y}};
        points.resize(1);
        points[0] = orientation >= 0 && orientation < 4 ? corners[static_cast<std::size_t>(orientation)] : first;
    } else if (type == 4 || type == 5) {
        // The common ellipse operation uses the same measured tolerance; the
        // PCB and footprint type numbers differ for an outlined ellipse.
        auto [expanded_type, vertices] = expand_normalized_footprint_drawing(type == 4 ? 3 : 5,
            {first, opposite, {}}, {}, {1., 1.}, 0);
        if (expanded_type == 8 || expanded_type == 9) {
            type = expanded_type;
            points = std::move(vertices);
        }
    }
    return style;
}

bool degenerate_fill(std::int64_t kind, const std::vector<geometry::Point>& points) {
    if (kind == 9) return points.size() == 2;
    // The bound is one saved coordinate tick. A span strictly smaller
    // than this is exactly a repeated coordinate in the base DIP grid.
    return (kind == 3 || kind == 5) && points.size() >= 2 &&
        (points[0].x == points[1].x || points[0].y == points[1].y);
}
} // namespace

void DipInput::bind_board_group(Node object, const std::map<std::int64_t, Node>& groups, std::int64_t key) {
    if (key < 0) return;
    const auto group = groups.find(key);
    if (group == groups.end()) throw wire::ReadError(input_.position(), "unresolved saved PCB group");
    rows_.resolve(object, "Group", group->second);
}

void DipInput::bind_route_groups(const DipBoardLayout& layout, std::span<const DipNetSlot> nets,
                                const DipPairRouting& routing) {
    for (const auto& net : nets)
        for (const auto& route : net.traces)
            if (route.trace) bind_board_group(*route.trace, layout.groups, route.group);
    for (const auto& pair : routing.current)
        for (const auto& side : pair.separate)
            for (const auto& route : side)
                if (route.route.trace) bind_board_group(*route.route.trace, layout.groups, route.route.group);
}

void DipInput::bind_non_signal(const DipPreamble& head, Node object, std::string_view type,
        std::int64_t key, std::int64_t family, std::int64_t active_family, std::int64_t fallback) {
    if (const auto selected = custom_layer(head, key)) rows_.resolve(object, "NonSignalLayer", *selected);
    else if (family == active_family) {
        if (head.non_signals.empty()) rows_.update(type, object, {{"Layer", fallback}});
        else rows_.resolve(object, "NonSignalLayer", head.non_signals.back().second);
    } else if (key >= 0 && !(key == 0 && head.non_signals.empty()))
        rows_.update(type, object, {{"NonSignalLayer", UnresolvedReference{{{"Index", key}}}}});
}

DipBoardLayout DipInput::board_layout(const DipPreamble& head, std::span<const DipPlacement> placements,
        std::span<const DipNetSlot> nets) {
    auto drawings = board_drawings(head, nets);
    auto groups = board_groups(head.board);
    for (const auto& drawing : drawings)
        if (drawing.drawing) bind_board_group(*drawing.drawing, groups, drawing.group);
    for (const auto& placement : placements)
        if (placement.component) bind_board_group(*placement.component, groups, placement.group);
    DipBoardLayout layout{sheet_layout(head.board), std::move(groups), std::move(drawings), {}};
    layout.tables = board_tables(head, layout);
    return layout;
}

std::vector<DipBoardDrawingSlot> DipInput::board_drawings(const DipPreamble& head, std::span<const DipNetSlot> nets) {
    const auto drawings = rows_.append("PcbBoardDrawings", head.board, "Shapes");
    std::unordered_map<std::int64_t, Node> net_keys;
    for (const auto& net : nets) if (net.net) net_keys.emplace(net.key, *net.net);
    std::unordered_set<std::int64_t> used_keys;
    std::vector<DipBoardDrawingSlot> slots;
    for (auto remaining = input_.count("board shapes"); remaining; --remaining) {
        const auto enabled = input_.boolean(), selected = input_.boolean();
        const auto orientation = integer();
        const auto all_layers = input_.boolean();
        const auto layer = integer(), layer_position = integer();
        auto type = integer();
        const auto font_size = integer(), bitmap = integer(), group = integer();
        const auto pen = color(), brush = color(), font_color = color();
        const auto width = input_.number();
        std::vector<geometry::Point> points;
        const auto count = input_.count("board drawing points");
        if (enabled) {
            for (auto point = count; point; --point) points.push_back({input_.number(), input_.number()});
        } else (void)input_.take(static_cast<std::size_t>(count) * 2 * wire::number_bytes);
        auto line = text(), font = text();
        const auto locked = input_.boolean();
        const auto net_key = integer();
        const auto vector = input_.boolean();
        const auto font_width = input_.number(), scale = input_.number();
        const auto key = integer();
        const auto panel_exclude = input_.boolean();
        LegacyDrawingPlacement legacy_style{};
        if (enabled && version_ < 47) legacy_style = modernize_drawing(type, orientation, points);
        std::optional<Node> drawing;
        if (enabled && !degenerate_fill(type, points)) {
            if (!used_keys.insert(key).second) throw wire::ReadError(input_.position(), "ambiguous saved PCB drawing key");
            const auto filled = pcb_board_filled_drawing(type);
            if (filled && width != -1.) ++inactive_drawing_strokes_;
            drawing = rows_.append("PcbBoardDrawing", drawings, "Shape",
                {{"Enabled", true}, {"Selected", selected}, {"AllLayers", all_layers}, {"Layer", layer},
                 {"Type", type}, {"FontSize", font_size}, {"Color", pen}, {"BrushColor", brush}, {"FontColor", font_color},
                 {"PenWidth", filled ? -1. : width}, {"FontName", std::move(font)}, {"Locked", locked}, {"VectorFont", vector},
                 {"FontWidth", font_width}, {"FontScale", scale}, {"PanelExclude", panel_exclude}});
            if (const auto net = net_keys.find(net_key); net_key >= 0 && net != net_keys.end())
                rows_.resolve(*drawing, "Net", net->second);
            if (layer_position >= 0) {
                const auto index = static_cast<std::size_t>(layer_position);
                if (layer == copper_drawing_layer) {
                    if (index >= head.layers.size()) throw wire::ReadError(input_.position(), "invalid copper drawing layer");
                    rows_.resolve(*drawing, "LayerTarget", head.layers[index].layer);
                } else if (layer == custom_drawing_layer) {
                    if (index >= head.non_signals.size()) throw wire::ReadError(input_.position(), "invalid custom drawing layer");
                    rows_.resolve(*drawing, "LayerTarget", head.non_signals[index].second);
                }
            }
            if (type == 7)
                rows_.update("PcbBoardDrawing", *drawing, {{"BitmapIndex", version_ < 47 ? std::max(std::int64_t{-1}, bitmap) : -1}});
            if (version_ < 50)
                rows_.update("PcbBoardDrawing", *drawing, {{"PictureRaster", false}, {"Picture_File", u""}, {"PictureTransparent", 0.}});
            if (version_ < 47)
                rows_.update("PcbBoardDrawing", *drawing, {{"TextAngle", legacy_style.angle}, {"TextHorz", std::int64_t{-1}},
                    {"TextVert", std::int64_t{-1}}, {"TextAlign", std::int64_t{-1}}, {"LineSpacing", 1.2},
                    {"PictureWidth", legacy_style.width}, {"PictureHeight", legacy_style.height},
                    {"PictureProportions", false}, {"Inverted", false}});
            const auto vertices = rows_.append("Points", *drawing, "Points");
            for (const auto& point : points)
                (void)rows_.append("Point", vertices, "pt", {{"X", point.x}, {"Y", point.y}});
            const auto lines = rows_.append("TextLines", *drawing, "TextLine");
            if (version_ < 47) {
                if (line.empty() && pcb_board_geometric_drawing(type)) ++empty_geometric_lines_;
                else (void)rows_.append("TextLine", lines, "pt", {{"Text", std::move(line)}});
            }
        }
        slots.push_back({drawing, key, group});
    }
    return slots;
}

std::map<std::int64_t, Node> DipInput::board_groups(Node board) {
    const auto collection = rows_.append("PcbGroups", board, "Groups");
    std::map<std::int64_t, Node> groups;
    for (auto count = input_.count("groups"); count; --count) {
        const auto enabled = input_.boolean(), selected = input_.boolean();
        (void)input_.boolean();
        const auto key = integer();
        const auto x = input_.number(), y = input_.number();
        if (!enabled) continue;
        if (groups.contains(key)) throw wire::ReadError(input_.position(), "ambiguous saved PCB group key");
        groups.emplace(key, rows_.append("PcbGroup", collection, "Group",
            {{"Enabled", true}, {"Selected", selected}, {"X", x}, {"Y", y}}));
    }
    return groups;
}

Node DipInput::sheet_layout(Node board) {
    const auto sheet = rows_.append("PcbSheetSettings", board, "SheetSettings",
        {{"SheetWidth", input_.number()}, {"SheetHeight", input_.number()}, {"LeftMargin", input_.number()},
         {"TopMargin", input_.number()}, {"RightMargin", input_.number()}, {"BottomMargin", input_.number()}});
    const auto titles = rows_.append("PcbTitleBlocks", sheet, "TitleBlocks");
    BinaryGridInput grids(input_, rows_, unicode_text());
    for (std::size_t i = 0; i < title_block_count; ++i) grids.title_block(titles, true);
    (void)rows_.append("PcbBorderZones", sheet, "BorderZones",
        {{"Visible", input_.boolean()}, {"HorzZones", integer()}, {"VertZones", integer()}, {"Standard", integer()},
         {"FontName", text()}, {"FontSize", integer()}, {"Border", input_.boolean()},
         {"HorzBorderSize", input_.number()}, {"VertBorderSize", input_.number()}, {"FontLineWidth", input_.number()}});
    return sheet;
}

std::vector<DipTableSlot> DipInput::board_tables(const DipPreamble& head, const DipBoardLayout& layout) {
    const auto tables = rows_.append("PcbTables", head.board, "Tables");
    BinaryGridInput grids(input_, rows_, unicode_text());
    std::vector<DipTableSlot> slots;
    for (auto count = input_.count("tables"); count; --count) {
        const auto enabled = input_.boolean(), selected = input_.boolean();
        const auto layer = integer(), align = integer(), size = integer(), orientation = integer(), group = integer();
        const auto shade = color();
        const auto width = input_.number(), height = input_.number();
        const auto x1 = input_.number(), y1 = input_.number(), x2 = input_.number(), y2 = input_.number();
        auto font = text(), name = text();
        std::optional<Node> table;
        if (enabled) {
            table = rows_.append("PcbTable", tables, "Table", {{"Enabled", true}, {"Selected", selected},
                {"Layer", layer}, {"DefAlign", align}, {"DefFontSize", size}, {"Orientation", orientation},
                {"DefFontColor", shade}, {"DefCellWidth", width}, {"DefCellHeight", height},
                {"X1", x1}, {"Y1", y1}, {"X2", x2}, {"Y2", y2}, {"DefFontName", std::move(font)}, {"Name", std::move(name)}});
            bind_board_group(*table, layout.groups, group);
        }
        const auto columns = input_.count("table columns");
        grids.axis(table, columns, true);
        const auto rows = input_.count("table rows");
        grids.axis(table, rows, false);
        grids.table_cells(table, columns, rows);
        const auto locked = input_.boolean(), vector = input_.boolean();
        const auto font_width = input_.number(), scale = input_.number();
        const auto hide_border = input_.boolean(), exclude = input_.boolean();
        const auto custom = version_ > 32 ? integer() : 0;
        if (table) {
            rows_.update("PcbTable", *table, {{"Locked", locked}, {"DefVectorFont", vector}, {"DefFontWidth", font_width},
                {"DefFontScale", scale}, {"HideBorder", hide_border}, {"PanelExclude", exclude}});
            bind_non_signal(head, *table, "PcbTable", custom, layer, custom_table_layer, 0);
            if (version_ < 47) rows_.update("PcbTable", *table, {{"DefLineSpacing", 1.2}});
            if (version_ < 43) rows_.update("PcbTable", *table, {{"DocType", std::int64_t{0}}, {"DocUnits", std::int64_t{0}}});
            if (version_ < 52) rows_.update("PcbTable", *table, {{"Supplier", u""}});
        }
        slots.push_back({table, columns, rows});
    }
    return slots;
}

} // namespace diptrace::detail
