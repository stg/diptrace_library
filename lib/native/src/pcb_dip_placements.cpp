#include "pcb_dip_input.hpp"
#include "pcb_import_placement.hpp"

#include <diptrace/detail/binary_footprint_input.hpp>
#include <diptrace/detail/text_model.hpp>

#include <algorithm>
#include <numbers>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;
constexpr auto quarter_turn = std::numbers::pi / 2.;
constexpr auto point_bytes = 2 * wire::number_bytes;
constexpr int modern_footprints = 47;

void read_points(wire::Reader& input, LibraryImport& rows, std::optional<Node> owner, std::string_view kind,
                 std::uint32_t count) {
    if (!owner) {
        (void)input.take(static_cast<std::size_t>(count) * point_bytes);
        return;
    }
    const auto points = rows.append("Points", *owner, kind);
    for (; count; --count)
        (void)rows.append("Point", points, "pt", {{"X", input.number()}, {"Y", input.number()}});
}

void select_layer(LibraryImport& rows, const wire::Reader& input, Node source,
                  const DipPreamble& head, std::int64_t position) {
    if (position < 0 || static_cast<std::uint64_t>(position) >= head.layers.size())
        throw wire::ReadError(input.position(), "placement selector is outside the saved copper stack");
    rows.resolve(source, "Layer", head.layers[static_cast<std::size_t>(position)].layer);
}

bool pad_label(std::u16string_view label, std::u16string_view refdes) {
    const auto last = refdes.find_last_not_of(u"0123456789 ");
    return last != std::u16string_view::npos && lowercase_text(label) == u"pad" &&
        lowercase_text(refdes.substr(0, last + 1)) == u"pad";
}
} // namespace

std::vector<DipPlacement> DipInput::placements(const DipPreamble& head, const Diagnostics& diagnostics) {
    const auto components = rows_.append("PcbComponents", head.board, "Components");
    std::vector<DipPlacement> slots;
    std::size_t unavailable_blocks = 0;
    for (auto count = head.component_count; count; --count)
        slots.push_back(placement(components, head, unavailable_blocks));
    report_pcb_hierarchy_paths(diagnostics, "dip", unavailable_blocks);
    return slots;
}

DipPlacement DipInput::placement(Node components, const DipPreamble& head, std::size_t& unavailable_blocks) {
    DipPlacement slot;
    const auto enabled = input_.boolean(), selected = input_.boolean();
    const auto kind = integer(), number1 = integer(), number2 = integer();
    const auto orientation = integer(), group = integer(), key = integer();
    const auto pad_shape = integer();
    const auto surface = input_.boolean();
    DipLegacyMarkings markings;
    for (auto& choice : markings.choices) choice = integer();
    for (auto& position : markings.positions) position = input_.number();
    const auto bottom = input_.boolean();
    const auto layer = integer();
    const auto flipped = input_.boolean();
    auto hidden = integer();
    const auto origin_x = input_.number(), origin_y = input_.number();
    const auto origin_common = std::int64_t{input_.boolean() ? 0 : 1};
    const auto horizontal_flip = input_.boolean();
    if (enabled) {
        slot.key = key;
        slot.group = group;
        slot.component = rows_.append("PcbComponent", components, "Component",
            {{"Enabled", true}, {"Selected", selected}, {"Angle", static_cast<double>(orientation) * quarter_turn},
             {"X", 0.}, {"Y", 0.}, {"BottomSide", bottom}, {"Flipped", flipped}, {"HorizontalFlip", horizontal_flip}});
        if (layer >= 0) select_layer(rows_, input_, *slot.component, head, layer);
        slot.pattern = rows_.append("PcbPattern", *slot.component, "Pattern",
            {{"Type", kind}, {"Number1", number1}, {"Number2", number2}, {"PadShape", pad_shape},
             {"SurfacePad", surface}, {"OriginX", origin_x}, {"OriginY", origin_y}, {"Width", 0.}, {"Height", 0.},
             {"OriginCommon", version_ < modern_footprints ? std::int64_t{1} : origin_common}});
    }
    const auto user_fields = enabled
        ? std::optional{rows_.append("PcbUserFields", *slot.component, "UserFields")} : std::nullopt;
    slot.user_fields = input_.count("component user fields");
    for (auto count = slot.user_fields; count; --count) {
        auto name = text(), value = text();
        const auto type = integer();
        if (user_fields) (void)rows_.append("PcbUserField", *user_fields, "UserField",
            {{"Name", std::move(name)}, {"Value", std::move(value)}, {"Type", type}});
    }
    for (auto& binding : markings.user_fields) binding = integer();
    markings.extra_rotation_degrees = input_.number();
    if (enabled && version_ < modern_footprints) slot.legacy_markings = markings;
    const auto locked = input_.boolean();
    auto library = text();
    const auto gs_type = integer();
    const auto contour = input_.count("default pad contour points");
    read_points(input_, rows_, slot.pattern, "PadPoints", contour);
    const auto first = input_.boolean(), second = input_.boolean(), third = input_.boolean(), fourth = input_.boolean();
    const auto x = input_.number(), y = input_.number();
    const auto pitch_x = input_.number(), pitch_y = input_.number();
    const auto fifth = input_.boolean();
    const auto pitch_extra = input_.number();
    const auto lock_properties = input_.boolean(), panel_exclude = input_.boolean();
    const auto pattern_orientation = integer(), via = integer();
    auto pattern_name = text();
    geometry::Point size{input_.number(), input_.number()};
    if (orientation % 2) std::swap(size.x, size.y);
    const auto pad_width = input_.number(), pad_height = input_.number(), drill = input_.number(), drill_height = input_.number();
    const auto drill_type = integer();
    std::vector<std::int64_t> hierarchy_steps;
    if (version_ > 31) for (auto count = input_.count("component hierarchy path"); count; --count) {
        const auto id = integer();
        if (enabled) hierarchy_steps.push_back(id);
    }
    auto name = text(), refdes = text(), value = text(), base = text();
    if (enabled) {
        if (version_ < 35 && hidden >= 20000 && (kind == 15 || (kind == 14 && pad_label(name, refdes)))) hidden = -1;
        if (!bind_pcb_hierarchy_path(rows_, *slot.component, head.hierarchy_blocks, hierarchy_steps, hidden, kind, unavailable_blocks))
            throw wire::ReadError(input_.position(), "PCB hierarchy path does not end with the component identity");
        rows_.update("PcbComponent", *slot.component, {{"Name", std::move(name)}, {"RefDes", std::move(refdes)},
            {"Value", std::move(value)}, {"BaseName", std::move(base)}, {"X", x}, {"Y", y}, {"HiddenId", hidden},
            {"GsType", gs_type}, {"Locked", locked}, {"PanelExclude", panel_exclude}, {"LibPath", std::move(library)}});
        if (via >= 0) {
            if (static_cast<std::uint64_t>(via) >= head.vias.size())
                throw wire::ReadError(input_.position(), "placement via selector is outside the saved style list");
            rows_.resolve(*slot.component, "Via", head.vias[static_cast<std::size_t>(via)]);
        }
        rows_.update("PcbPattern", *slot.pattern, {{"Name", std::move(pattern_name)}, {"Width", size.x}, {"Height", size.y},
            {"VariableParameter1", first}, {"VariableParameter2", second}, {"VariableParameter3", third},
            {"VariableParameter4", fourth}, {"VariableParameter5", fifth}, {"Spacing1", pitch_x}, {"Spacing2", pitch_y},
            {"Spacing3", pitch_extra}, {"LockProperties", lock_properties}, {"PatternOrientation", pattern_orientation},
            {"PadWidth", pad_width}, {"PadHeight", pad_height}, {"PadHole", drill}, {"PadHoleH", drill_height},
            {"PadHoleType", drill_type}});
    }
    placed_pads(slot, head);
    slot.drawings = footprint_drawings(slot.pattern, size, bottom, false);
    slot.holes = footprint_holes(slot.pattern, false);
    slot.dimensions = footprint_dimensions(slot.pattern, false);
    placed_model(slot.pattern);
    return slot;
}

void DipInput::placed_pads(DipPlacement& slot, const DipPreamble& head) {
    const auto pads = slot.pattern ? std::optional{rows_.append("PcbPads", *slot.pattern, "Pads")} : std::nullopt;
    const auto count = input_.count("component pads");
    for (std::uint32_t index = 0; index < count; ++index) {
        const auto inverted = input_.boolean();
        const auto number = integer(), net = integer();
        const auto x = input_.number(), y = input_.number();
        auto label = text(), name = text();
        std::optional<Node> pad;
        if (pads && index > 0 && index + 1 < count && number >= 0)
            pad = rows_.append("PcbPad", *pads, "Pad", {{"X", x}, {"Y", y}, {"StringNumber", std::move(label)},
                {"Name", std::move(name)}, {"PadAngle", inverted ? quarter_turn : 0.}});
        slot.pads.push_back(pad ? std::optional{DipPadSlot{*pad, number, net}} : std::nullopt);
        (void)read_binary_pad_geometry(input_, rows_, pad, "PcbPad", false, false);
        if (pad) for (const auto field : {"PadWidth_New", "PadHeight_New"})
            if (rows_.number("PcbPad", *pad, field) == -1.) rows_.update("PcbPad", *pad, {{field, Null{}}});
        (void)input_.boolean(); // Compatibility selection slot.
        for (const auto& [kind, type] : {std::pair{"HideLayer", "HiddenPadLayers"}, {"BlindLayer", "BlindPadLayers"}}) {
            const auto layers = pad ? std::optional{rows_.append(type, *pad, kind)} : std::nullopt;
            for (auto pending = input_.count(kind); pending; --pending) {
                const auto position = integer();
                if (layers) select_layer(rows_, input_, rows_.append("PcbPadLayer", *layers, "Item"), head, position);
            }
        }
        const auto thermals = pad ? std::optional{rows_.append("PadThermals", *pad, "CustomSpokes")} : std::nullopt;
        for (auto pending = input_.count("custom thermal settings"); pending; --pending) {
            const auto position = integer(), type = integer(), spoke = integer();
            const auto width = input_.number();
            if (thermals) {
                const auto thermal = rows_.append("PcbPadThermal", *thermals, "CustomSpoke",
                    {{"Type", type}, {"Spoke", spoke}, {"Width", width}});
                if (position != -1) select_layer(rows_, input_, thermal, head, position);
            }
        }
        const auto locked = input_.boolean();
        pad_mask_states(pad, "PcbPad", false);
        const auto swell = input_.number(), shrink = input_.number();
        const auto sided = input_.boolean();
        if (pad) rows_.update("PcbPad", *pad, {{"Locked", locked}, {"Sided", sided},
            {"CustomSwell_New", swell}, {"CustomShrink_New", shrink}});
    }
}

std::vector<DipDrawingSlot> DipInput::footprint_drawings(std::optional<Node> pattern, geometry::Point size, bool bottom, bool cached) {
    const auto shapes = pattern ? std::optional{rows_.append(cached ? "LibraryPatternDrawings" : "PcbPatternDrawings",
        *pattern, "Shapes")} : std::nullopt;
    const bool legacy = version_ < modern_footprints;
    const auto count = input_.count("footprint drawings");
    std::vector<DipDrawingSlot> drawings;
    drawings.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        auto type = integer();
        const bool retain = shapes && type > 0 && (cached ? i > 0 && i + 1 < count : !legacy || type != 700);
        std::array<geometry::Point, 3> corners{};
        if (legacy && retain) for (auto& corner : corners) corner = {input_.number(), input_.number()};
        else (void)input_.take(corners.size() * point_bytes);
        const auto locked = input_.boolean();
        const auto layer = integer();
        auto line = text(), font = text();
        const auto vector = input_.boolean();
        const auto font_size = integer();
        const auto font_scale = input_.number(), font_width = input_.number();
        const auto orientation = integer(), shown = integer();
        const auto width = input_.number();
        const auto vertices = input_.count("footprint drawing points");
        std::vector<geometry::Point> points;
        if (legacy && retain) {
            if (type >= 8) {
                for (auto remaining = vertices; remaining; --remaining) points.push_back({input_.number(), input_.number()});
            } else (void)input_.take(static_cast<std::size_t>(vertices) * point_bytes);
            if (bottom && type == 7) std::swap(corners[0].x, corners[1].x);
            auto expanded = expand_normalized_footprint_drawing(type, corners, std::move(points), size, orientation);
            type = expanded.first;
            points = std::move(expanded.second);
        } else (void)input_.take(static_cast<std::size_t>(vertices) * point_bytes);
        std::optional<Node> drawing;
        if (retain) {
            const bool legacy_text = legacy && type == 7;
            const std::int64_t justification = legacy_text ? -1 : 0;
            drawing = rows_.append(cached ? "LibraryPatternDrawing" : "PcbPatternDrawing", *shapes, "Shape",
                {{"Type", !cached && type == 700 ? std::int64_t{7} : type}, {"Locked", locked}, {"Layer", layer},
                 {"FontName", std::move(font)}, {"VectorFont", vector}, {"FontSize", font_size}, {"FontScale", font_scale},
                 {"FontWidth", font_width}, {cached ? "TextShow" : "UserField", shown}, {"Width", width}, {"AllLayers", false},
                 {"TextAngle", legacy_text ? static_cast<double>(orientation) * quarter_turn : 0.}, {"TextHorz", justification},
                 {"TextVert", justification}, {"TextAlign", std::int64_t{-1}}, {"LineSpacing", 1.2},
                 {"Group", cached ? Value{Null{}} : Value{std::int64_t{-1}}}});
            // Legacy generated captions use their own type and are skipped
            // above. Retained placement drawings already have an explicit role.
            if (legacy && !cached) rows_.update("PcbPatternDrawing", *drawing, {{"MarkingGenerated", false}});
            const auto coordinates = rows_.append("Points", *drawing, "Points_New");
            for (const auto point : points)
                (void)rows_.append("Point", coordinates, "pt", {{"X", point.x}, {"Y", point.y}});
            const auto lines = rows_.append("TextLines", *drawing, "TextLine");
            if (legacy) (void)rows_.append("TextLine", lines, "pt", {{"Text", std::move(line)}});
        }
        drawings.push_back({drawing, vertices});
    }
    return drawings;
}

std::vector<std::optional<Node>> DipInput::footprint_holes(std::optional<Node> pattern, bool cached) {
    const auto holes = pattern ? std::optional{rows_.append(cached ? "LibraryHoles" : "PcbHoles", *pattern, "Holes")} : std::nullopt;
    const auto count = input_.count("footprint holes");
    std::vector<std::optional<Node>> result;
    result.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto enabled = input_.boolean();
        const auto x = input_.number(), y = input_.number(), diameter = input_.number(), drill = input_.number();
        const auto locked = input_.boolean();
        std::optional<Node> hole;
        if (enabled && holes && (!cached || (i > 0 && i + 1 < count))) hole = rows_.append(cached ? "LibraryHole" : "Hole", *holes, "Hole",
            {{"Enabled", true}, {"Locked", locked}, {"X", x}, {"Y", y}, {"Diam", diameter},
             {"HoleDiam", drill}, {"Group", cached ? Value{Null{}} : Value{std::int64_t{-1}}}});
        result.push_back(hole);
    }
    return result;
}

std::vector<BinaryDimension> DipInput::footprint_dimensions(std::optional<Node> pattern, bool cached) {
    const auto dimensions = pattern ? std::optional{rows_.append(cached ? "LibraryDimensions" : "PcbPatternDimensions",
        *pattern, "Dimensions")} : std::nullopt;
    const auto count = input_.count("footprint dimensions");
    std::vector<BinaryDimension> result;
    result.reserve(count);
    for (auto remaining = count; remaining; --remaining) {
        const auto enabled = input_.boolean(), locked = input_.boolean();
        // Boards without a saved cache use placement records to rebuild the template.
        const auto retained = enabled || cached || version_ < 39;
        result.push_back(read_binary_dimension(input_, rows_, retained ? dimensions : std::nullopt,
            cached ? "LibraryDimension" : "PcbPatternDimension", unicode_text(),
            {{"Enabled", enabled}, {"Locked", locked}, {"Anchor1", Null{}}, {"Anchor2", Null{}}, {"FontMono", false},
             {"Group", cached ? Value{Null{}} : Value{std::int64_t{-1}}}}));
    }
    return result;
}

void DipInput::placed_model(std::optional<Node> pattern) {
    auto path = text();
    std::optional<Node> model;
    if (pattern) model = rows_.append("Model3D", *pattern, "Model3D", {{"Model3DFile", std::move(path)}});
    for (const auto& [kind, type] : {std::pair{"Offset", "ModelOffset"}, {"Rotate", "ModelRotate"}, {"Zoom", "ModelZoom"}}) {
        const auto x = input_.number(), y = input_.number(), z = input_.number();
        if (model) (void)rows_.append(type, *model, kind, {{"X", x}, {"Y", y}, {"Z", z}});
    }
    const auto mirror = input_.boolean(), no_search = input_.boolean();
    if (model) rows_.update("Model3D", *model, {{"Mirror", mirror}, {"NoSearch", no_search}});
}

} // namespace diptrace::detail
