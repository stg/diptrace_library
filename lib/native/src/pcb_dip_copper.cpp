#include "pcb_dip_input.hpp"
#include "pcb_import_pour_regions.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <unordered_map>
#include <unordered_set>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

void read_vertices(wire::Reader& input, LibraryImport& rows, std::optional<Node> owner, std::string_view label) {
    auto count = input.count(label);
    if (!owner) {
        (void)input.take(static_cast<std::size_t>(count) * 2 * wire::number_bytes);
        return;
    }
    const auto points = rows.append("Points", *owner, "Points");
    for (; count; --count)
        (void)rows.append("Point", points, "pt", {{"X", input.number()}, {"Y", input.number()}});
}

void read_segments(wire::Reader& input, LibraryImport& rows, std::optional<Node> fill,
        PcbPourRegionSelections& selections, int version, bool spokes) {
    const auto kind = spokes ? "SpokeLine" : "Lines";
    const auto type = spokes ? "PcbSpokeLine" : "PcbFillLine";
    const auto collection = fill ? std::optional{rows.append(spokes ? "PcbSpokeLines" : "PcbFillLines", *fill, kind)}
                                 : std::nullopt;
    for (auto count = input.count(kind); count; --count) {
        const auto x1 = input.number(), y1 = input.number(), x2 = input.number(), y2 = input.number();
        const auto width = spokes ? input.number() : 0.;
        const auto label = version > 33 ? std::int64_t{input.integer()} : -1;
        if (collection) {
            const std::array<NamedValue, 5> fields{{{"X1", x1}, {"Y1", y1}, {"X2", x2}, {"Y2", y2}, {"Width", width}}};
            const auto member = rows.append(type, *collection, "Line", std::span{fields}.first(spokes ? 5 : 4));
            if (version >= 38 && label >= 0) selections.emplace_back(member, label);
        }
    }
}

void read_polygons(wire::Reader& input, LibraryImport& rows, std::optional<Node> fill,
        PcbPourRegionSelections& selections, int version) {
    const auto collection = fill ? std::optional{rows.append("PcbFillPolygons", *fill, "Polygons")} : std::nullopt;
    for (auto count = input.count("pour fill polygons"); count; --count) {
        const auto polygon = collection ? std::optional{rows.append("PcbFillPolygon", *collection, "Poly")} : std::nullopt;
        read_vertices(input, rows, polygon, "pour polygon points");
        const auto label = version > 33 ? std::int64_t{input.integer()} : -1;
        if (polygon && version >= 38 && label >= 0) selections.emplace_back(*polygon, label);
    }
}

} // namespace

std::vector<DipPourSlot> DipInput::copper_pours(const DipPreamble& head, const DipBoardLayout& layout,
        std::span<const DipNetSlot> nets) {
    const auto collection = rows_.append("PcbCopperPours", head.board, "CopperPours");
    std::unordered_map<std::int64_t, Node> net_keys;
    for (const auto& net : nets) if (net.net) net_keys.emplace(net.key, *net.net);
    std::unordered_set<std::int64_t> used_keys;
    std::vector<DipPourSlot> slots;
    PcbPourRegionSelections regions;
    for (auto count = input_.count("copper pours"); count; --count) {
        const auto enabled = input_.boolean(), selected = input_.boolean(), poured = input_.boolean();
        const auto line_width = input_.number(), clearance = input_.number(), threshold = input_.number();
        const auto group = integer(), layer = integer(), net_key = integer();
        std::optional<Node> pour;
        if (enabled) {
            pour = rows_.append("PcbCopperPour", collection, "CopperPour", {{"Enabled", true}, {"Selected", selected},
                {"Poured", poured}, {"LineWidth", line_width}, {"Clearance", clearance}, {"MinimumArea", threshold * threshold}});
            bind_board_group(*pour, layout.groups, group);
            if (layer >= 0) {
                if (static_cast<std::uint64_t>(layer) >= head.layers.size())
                    throw wire::ReadError(input_.position(), "invalid copper pour layer");
                rows_.resolve(*pour, "Layer", head.layers[static_cast<std::size_t>(layer)].layer);
            }
            if (const auto net = net_keys.find(net_key); net_key >= 0 && net != net_keys.end())
                rows_.resolve(*pour, "Net", net->second);
        }
        read_vertices(input_, rows_, pour, "pour boundary points");
        const auto fill = pour ? std::optional{rows_.append("PcbPourFill", *pour, "Fill")} : std::nullopt;
        regions.clear();
        read_segments(input_, rows_, fill, regions, version_, false);
        read_polygons(input_, rows_, fill, regions, version_);
        const auto type = integer(), spoke = integer();
        const auto spacing = input_.number(), width = input_.number();
        read_segments(input_, rows_, fill, regions, version_, true);
        const auto use_net = input_.boolean();
        (void)input_.boolean(); // Obsolete independent compatibility setting.
        const auto locked = input_.boolean(), snap = input_.boolean();
        const auto board_clearance = input_.number();
        const auto island = input_.boolean(), internal = input_.boolean(), connect = input_.boolean();
        const auto key = integer();
        const auto via = input_.boolean(), separate = input_.boolean();
        const auto smd_spoke = integer();
        const auto smd_width = input_.number();
        const auto exclude = input_.boolean();
        const auto counted = version_ > 33 && input_.boolean();
        const auto priority = version_ > 33 ? integer() : 0;
        if (pour) {
            if (!used_keys.insert(key).second) throw wire::ReadError(input_.position(), "ambiguous saved PCB pour key");
            rows_.update("PcbCopperPour", *pour, {{"Type", type}, {"Spoke", spoke}, {"LineSpacing", spacing},
                {"SpokeWidth", width}, {"UseNetClearance", use_net}, {"Locked", locked}, {"SnapToBoard", snap},
                {"BoardClearance", board_clearance}, {"IslandRegion", island}, {"IslandInternal", internal},
                {"IslandConnection", connect}, {"ViaDirect", via}, {"SMD_Separate", separate},
                {"SMD_Spoke", smd_spoke}, {"SMD_SpokeWidth", smd_width}, {"PanelExclude", exclude}, {"Priority", priority}});
            if (counted && version_ >= 38) bind_pcb_pour_regions(rows_, *fill, regions);
        }
        slots.push_back({pour, key});
    }
    return slots;
}

std::vector<DipBoardDimension> DipInput::board_dimensions(const DipPreamble& head) {
    const auto collection = rows_.append("PcbDimensions", head.board, "Dimensions");
    std::vector<DipBoardDimension> slots;
    for (auto count = input_.count("board dimensions"); count; --count) {
        const auto enabled = input_.boolean(), selected = input_.boolean(), locked = input_.boolean();
        auto record = read_binary_dimension(input_, rows_, enabled ? std::optional{collection} : std::nullopt,
            "PcbDimension", unicode_text(),
            {{"Enabled", true}, {"Selected", selected}, {"Locked", locked}, {"Anchor1", Null{}}, {"Anchor2", Null{}},
             {"FontMono", false}});
        const auto group = integer();
        const auto exclude = input_.boolean();
        const auto custom = version_ > 32 ? integer() : 0;
        if (record.dimension) {
            const auto dimension = *record.dimension;
            rows_.update("PcbDimension", dimension, {{"PanelExclude", exclude}});
            bind_non_signal(head, dimension, "PcbDimension", custom, rows_.integer("PcbDimension", dimension, "Layer"), 15, 13);
        }
        slots.push_back({record, group});
    }
    return slots;
}

namespace {
enum class SpokePlacement { unchanged, perpendicular, diagonal };

SpokePlacement legacy_spoke_placement(double angle) {
    constexpr auto half_turn = std::numbers::pi;
    if (std::abs(std::remainder(angle / (half_turn / 2), 1.)) > .45) return SpokePlacement::diagonal;
    if (std::abs(std::remainder(angle / half_turn, 1.)) > .49) return SpokePlacement::perpendicular;
    return SpokePlacement::unchanged;
}

std::int64_t current_spoke(SpokePlacement orientation, std::int64_t spoke) {
    if (orientation == SpokePlacement::perpendicular && (spoke == 1 || spoke == 2)) return 3 - spoke;
    if (orientation == SpokePlacement::diagonal && spoke >= 1 && spoke <= 4) return spoke == 3 ? 4 : 3;
    return spoke;
}

bool in_pour(geometry::Point p, std::span<const geometry::Point> vertices) {
    if (vertices.size() < 3) return false;
    bool inside = false;
    auto first = vertices.back();
    for (const auto next : vertices) {
        if ((first.y < p.y && p.y <= next.y) || (next.y < p.y && p.y <= first.y)) {
            const auto crossing = first.x + (p.y - first.y) * (next.x - first.x) / (next.y - first.y);
            if (crossing < p.x) inside = !inside;
        }
        first = next;
    }
    return inside;
}
} // namespace

void DipInput::modernize_thermal_spokes(const DipPreamble& head, std::span<const DipPlacement> placements,
        std::span<const DipNetSlot> nets, std::span<const DipPourSlot> pours, const Diagnostics& diagnostics) {
    if (version_ >= 47 || pours.empty() || head.layers.empty()) return;
    std::vector<std::int64_t> net_keys;
    for (const auto& slot : nets) if (slot.net) net_keys.push_back(slot.key);
    struct PourTarget {
        Node record;
        std::size_t layer;
        std::optional<std::vector<geometry::Point>> vertices;
    };
    std::unordered_map<std::int64_t, std::vector<PourTarget>> connected;
    auto& assembly = rows_.assembler();
    const auto pour_net = rows_.field("PcbCopperPour", "Net"), pour_layer = rows_.field("PcbCopperPour", "Layer");
    for (const auto& slot : pours) if (slot.pour) {
        const auto net = assembly.target_ordinal(*slot.pour, pour_net);
        const auto layer = assembly.target_ordinal(*slot.pour, pour_layer);
        if (net && layer) connected[net_keys.at(*net)].push_back({*slot.pour, *layer, {}});
    }
    if (connected.empty()) return;
    const auto thermal_layer = rows_.field("PcbPadThermal", "Layer");
    std::size_t changed = 0;
    std::vector<bool> covered(head.layers.size());
    for (const auto& placement : placements) if (placement.component) {
        const auto component = *placement.component;
        const auto bottom = rows_.boolean("PcbComponent", component, "BottomSide");
        const auto angle = rows_.number("PcbComponent", component, "Angle");
        const geometry::Point origin{rows_.number("PcbComponent", component, "X"), rows_.number("PcbComponent", component, "Y")};
        for (const auto& saved : placement.pads) if (saved) {
            const auto copper = connected.find(saved->net);
            if (copper == connected.end()) continue;
            const auto pad = saved->pad;
            const auto orientation = legacy_spoke_placement(angle + rows_.number("PcbPad", pad, "PadAngle"));
            if (orientation == SpokePlacement::unchanged) continue;
            auto collection = rows_.child(pad, "CustomSpokes");
            const auto existing = collection ? rows_.children(*collection, "CustomSpoke") : std::vector<Node>{};
            bool modified = false, global = false;
            std::fill(covered.begin(), covered.end(), false);
            for (const auto row : existing) {
                const auto before = rows_.integer("PcbPadThermal", row, "Spoke");
                const auto after = current_spoke(orientation, before);
                if (const auto layer = assembly.target_ordinal(row, thermal_layer)) covered[*layer] = true;
                else global = true;
                if (before != after) {
                    rows_.update("PcbPadThermal", row, {{"Spoke", after}});
                    modified = true;
                }
            }
            if (!global) {
                const auto visible = rows_.boolean("PcbPad", pad, "SurfacePad");
                if (visible) {
                    const auto active = bottom != rows_.boolean("PcbPad", pad, "Sided") ? head.layers.size()-1 : 0;
                    for (std::size_t layer = 0; layer < covered.size(); ++layer) if (layer != active) covered[layer] = true;
                } else for (const auto name : {"HideLayer", "BlindLayer"}) if (const auto layers = rows_.child(pad, name))
                    for (const auto row : rows_.children(*layers, "Item"))
                        if (const auto layer = assembly.target_ordinal(row, rows_.field("PcbPadLayer", "Layer"))) covered[*layer] = true;
                const auto world = geometry::transform({rows_.number("PcbPad", pad, "X"), rows_.number("PcbPad", pad, "Y")}, origin, angle);
                for (auto& target : copper->second) {
                    if (covered[target.layer]) continue;
                    if (!target.vertices) {
                        auto& vertices = target.vertices.emplace();
                        if (const auto points = rows_.child(target.record, "Points"))
                            for (const auto point : rows_.children(*points, "pt"))
                                vertices.push_back({rows_.number("Point", point, "X"), rows_.number("Point", point, "Y")});
                    }
                    if (!in_pour(world, *target.vertices)) continue;
                    const auto old_spoke = rows_.integer("PcbCopperPour", target.record, "Spoke");
                    const auto spoke = current_spoke(orientation, old_spoke);
                    if (spoke != old_spoke) {
                        if (!collection) collection = rows_.append("PadThermals", pad, "CustomSpokes");
                        const auto row = rows_.append("PcbPadThermal", *collection, "CustomSpoke",
                            {{"Spoke", spoke}, {"Type", std::int64_t{0}}, {"Width", rows_.number("PcbCopperPour", target.record, "SpokeWidth")}});
                        if (!existing.empty()) rows_.resolve(row, "Layer", head.layers[target.layer].layer);
                        modified = true;
                    }
                    break; // The first applicable pour owns the default.
                }
            }
            changed += modified;
        }
    }
    if (changed && diagnostics.report)
        diagnostics.report->notices.push_back({"legacy-thermal-spokes", "dip",
            "Modernized rotated pad thermal settings (" + std::to_string(changed) + ").", {},
            "Current spoke choices retain the older placement meaning.", Severity::info, Operation::import_,
            diagnostics.file, diagnostics.label});
}

} // namespace diptrace::detail
