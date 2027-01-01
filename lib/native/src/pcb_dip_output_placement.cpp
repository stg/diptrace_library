#include "pcb_dip_encoder.hpp"
#include "pcb_static_via.hpp"
#include "binary_footprint_output.hpp"
#include "pcb_markings.hpp"
#include "pcb_pad_sets.hpp"
#include "pcb_import_dimensions.hpp"

#include <diptrace/detail/numeric.hpp>
#include <diptrace/refdes.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>

namespace diptrace::detail {
namespace {
using geometry::Point;

constexpr std::array mask_fields{"DisableTopMask", "DisableBottomMask", "DisableTopPaste", "DisableBottomPaste"};

Record optional_child(const Record& owner, std::string_view kind) {
    return owner.valid() && owner.child_count(kind) ? owner.child(kind) : Record{};
}

double dimension_or_marker(const Record& pad, std::string_view field) {
    if (!pad.valid()) return 0.;
    return std::holds_alternative<Null>(pad.get(field)) ? -1. : pad.number(field);
}

} // namespace

void report_omitted_placed_pattern_prefix(const Record& component, const Record& pattern, const ExportNotices& notices) {
    if (!notices.enabled() || !pattern.has("RefDes")) return;
    const auto prefix = pattern.text("RefDes");
    if (prefix.empty()) return;
    if (prefix == split_refdes(component.text("RefDes")).prefix) {
        notices.add("placed-pattern-reference-default", "Destination omits the default footprint reference prefix.", pattern,
            "The placed reference designator supplies the same prefix.", Severity::info);
    } else {
        notices.add("placed-pattern-metadata", "Destination omits an independent footprint reference prefix.", pattern,
            "The placed reference designator remains available.");
    }
}

std::int64_t dip_output_quarters(double angle) {
    const auto coarse = round_integral((wire::number_ticks(angle) / 10'000.) / (std::numbers::pi / 2.));
    return (static_cast<std::int64_t>(coarse) % 4 + 4) % 4;
}

PcbPlacementConnections::PcbPlacementConnections(const Record& component, Point placement_shift)
    : pads(pcb_children(component.child("Pattern"), "Pads", "Pad")), pad_group(pads.size(), -1), shift(placement_shift) {
    PcbPadSets sets(pads.size());
    std::map<std::u16string, std::size_t> labels;
    for (std::size_t i = 0; i < pads.size(); ++i) {
        if (pads[i].integer("PadShape_New") == 20) continue;
        auto key = pads[i].text("StringNumber");
        std::erase_if(key, [](char16_t ch) { return ch == u' ' || ch == u'@'; });
        const auto [old, unique] = labels.emplace(std::move(key), i);
        if (!unique) sets.join(old->second, i);
    }
    const auto position = [&](const Record& selector, std::string_view field) {
        const auto pad = selector.target(field);
        if (!pad || pad->ordinal() >= pads.size() || pads[pad->ordinal()] != *pad)
            throw ReferenceError("internal connection must select a pad of the placed footprint");
        return pad->ordinal();
    };
    for (const auto& pair : pcb_children(component, "IntConRecords", "Item")) {
        const auto first = position(pair, "Pad1"), second = position(pair, "Pad2");
        authored_pairs.emplace_back(first, second);
        sets.join(first, second);
    }
    std::vector<std::int64_t> group_at_root(pads.size(), -1);
    for (std::size_t i = 0; i < pads.size(); ++i) {
        const auto root = sets.root(i);
        if (!sets.size(root)) continue;
        auto& group = group_at_root[root];
        if (group == -1) {
            group = static_cast<std::int64_t>(groups.size());
            groups.emplace_back();
        }
        pad_group[i] = group;
        groups[static_cast<std::size_t>(group)].members.push_back(i);
    }
    for (const auto& policy : pcb_children(component, "InternalConnections", "IntCon")) {
        const auto group = pad_group[position(policy, "Pad")];
        if (group < 0) throw ReferenceError("internal connection policy needs a connected pad group");
        auto& existing = groups[static_cast<std::size_t>(group)].connect_all;
        const bool supplied = optional_boolean(policy, "ConnectAll", false);
        if (existing && *existing != supplied) throw ReferenceError("internal PCB connection has conflicting policies");
        existing = supplied;
    }
}

std::vector<std::pair<std::size_t, std::size_t>> PcbPlacementConnections::ratlines(std::span<const std::size_t> members) const {
    if (members.size() < 2) return {};
    // Placement coordinates are serialized on the four-place wire grid.
    // Classify ties on that grid so projected ratlines remain stable.
    std::vector<std::pair<std::int64_t, std::int64_t>> points;
    points.reserve(members.size());
    for (const auto index : members) points.emplace_back(
        wire::number_ticks(pads[index].number("X") - shift.x),
        wire::number_ticks(pads[index].number("Y") - shift.y));
    const auto distance = [&](std::size_t first, std::size_t second) {
        const auto x = points[first].first - points[second].first;
        const auto y = points[first].second - points[second].second;
        return x*x + y*y;
    };
    std::vector<std::int64_t> nearest(members.size());
    std::vector<std::size_t> from(members.size());
    std::vector<bool> connected(members.size());
    connected.front() = true;
    for (std::size_t i = 1; i < members.size(); ++i) nearest[i] = distance(i, 0);
    std::vector<std::pair<std::size_t, std::size_t>> result;
    result.reserve(members.size() - 1);
    while (result.size() + 1 < members.size()) {
        std::size_t next = 0;
        auto best = std::numeric_limits<std::int64_t>::max();
        for (std::size_t i = 1; i < members.size(); ++i) if (!connected[i] && nearest[i] < best) {
            best = nearest[i];
            next = i;
        }
        result.emplace_back(members[from[next]], members[next]);
        connected[next] = true;
        for (std::size_t i = 1; i < members.size(); ++i) if (!connected[i]) {
            const auto candidate = distance(i, next);
            if (candidate < nearest[i]) {
                nearest[i] = candidate;
                from[i] = next;
            }
        }
    }
    return result;
}

const std::vector<PcbPlacementOutput>& DipEncoder::placements() {
    if (placements_.empty()) {
        const auto settings = optional_child(board_, "Settings");
        const bool show_fiducials = !settings.valid() || optional_boolean(settings, "ShowCompFiducials", true);
        const auto rows = board_.child("Components").children("Component");
        placements_.reserve(rows.size());
        for (const auto& component : rows)
            placements_.push_back(pcb_placement_output(component, board_, show_fiducials, notices_));
        plan_captions();
    }
    return placements_;
}

void DipEncoder::placement_header(const PcbPlacementOutput& placed) {
    const auto& component = placed.component;
    const auto& pattern = placed.pattern;
    flags(component, {"Enabled"}, true);
    flags(component, {"Selected"});
    integer(placed.kind);
    integers(pattern, {"Number1", "Number2"});
    const auto quarter = dip_output_quarters(placed.angle);
    integer(quarter);
    integer(component.integer("GroupId"));
    count(component.ordinal());
    integers(pattern, {"PadShape"});
    flags(pattern, {"SurfacePad"});
    for (const auto value : {0, 6, 0, 6}) integer(value); // The named placements follow in the extension.
    for (int i = 0; i < 4; ++i) out_.number(0.);
    flags(component, {"BottomSide"});
    integers(component, {"ConnectedLayer"}, -1);
    flags(component, {"Flipped"});
    integers(component, {"HiddenId"}, -1);
    out_.number(optional_number(pattern, "OriginX", 0.) - placed.shift.x);
    out_.number(optional_number(pattern, "OriginY", 0.) - placed.shift.y);
    out_.boolean(optional_integer(pattern, "OriginCommon", 1) == 0);
    flags(component, {"HorizontalFlip"});
    const auto fields = pcb_children(component, "UserFields", "UserField");
    count(fields.size());
    for (const auto& field : fields) {
        const auto name = field.text("Name");
        if (optional_boolean(component, "Enabled", true) && name.find_first_not_of(u' ') == std::u16string::npos) {
            out_.text(u"Untitled");
            notices_.add("empty-user-field-name", "Named a blank component field Untitled in the output.", field,
                "The source field name is unchanged.", Severity::info);
        } else out_.text(name);
        texts(field, {"Value"});
        integers(field, {"Type"});
    }
    integer(-1);
    integer(-1);
    out_.number(0.);
    flags(component, {"Locked"});
    texts(component, {"LibPath"});
    integers(component, {"GsType"});
    const auto contour = pcb_children(pattern, "PadPoints", "pt");
    count(contour.size());
    for (const auto& point : contour) numbers(point, {"X", "Y"});
    flags(pattern, {"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4"});
    out_.number(placed.position.x);
    out_.number(placed.position.y);
    numbers(pattern, {"Spacing1", "Spacing2"});
    flags(pattern, {"VariableParameter5"});
    numbers(pattern, {"Spacing3"});
    flags(pattern, {"LockProperties"});
    flags(component, {"PanelExclude"});
    integral_number(pattern, "PatternOrientation");
    integers(component, {"ViaStyle"}, -1);
    texts(pattern, {"Name"});
    out_.number(quarter % 2 ? placed.dimensions.y : placed.dimensions.x);
    out_.number(quarter % 2 ? placed.dimensions.x : placed.dimensions.y);
    numbers(pattern, {"PadWidth", "PadHeight", "PadHole", "PadHoleH"});
    integers(pattern, {"PadHoleType"});
    const auto path = placed.kind == 15 || placed.kind == static_via_type
        ? std::vector<Record>{} : pcb_children(component, "HierarchyPath", "Item");
    const auto hidden_id = optional_integer(component, "HiddenId", -1);
    if (!path.empty() && hidden_id < 0)
        throw ReferenceError("an unlinked PCB object cannot have a schematic hierarchy path");
    count(path.empty() ? 0 : path.size() + 1);
    if (!path.empty()) {
        for (const auto& step : path) integer(step.integer("Id"));
        integer(hidden_id);
    }
    texts(component, {"Name", "RefDes", "Value", "BaseName"});
}

void DipEncoder::placed_pad(const Record& pad, Point shift, const std::optional<std::vector<Record>>& via_layers) {
    const bool active = pad.valid();
    out_.boolean(active && dip_output_quarters(pad.number("PadAngle")) % 2 == 1);
    integer(active ? static_cast<std::int64_t>(pad.ordinal()) + 1 : -1);
    integers(pad, {"NetNumber"}, -1);
    out_.number(active ? pad.number("X") - shift.x : 0.);
    out_.number(active ? pad.number("Y") - shift.y : 0.);
    texts(pad, {"StringNumber", "Name"});
    pad_geometry(pad);
    out_.boolean(false);
    for (const auto name : {"HideLayer", "BlindLayer"}) {
        if (active && via_layers && name == std::string_view("BlindLayer")) {
            count(via_layers->size());
            for (const auto& layer : *via_layers) count(layer.ordinal());
            continue;
        }
        const auto layers = pcb_children(pad, name, "Item");
        count(layers.size());
        for (const auto& row : layers) {
            if (!row.target("Layer")) throw ReferenceError("placed pad layer override needs a current layer");
            integers(row, {"Lay"});
        }
    }
    const auto spokes = pcb_children(pad, "CustomSpokes", "CustomSpoke");
    count(spokes.size());
    for (const auto& spoke : spokes) {
        integers(spoke, {"Lay"}, -1);
        integers(spoke, {"Type", "Spoke"});
        numbers(spoke, {"Width"});
    }
    flags(pad, {"Locked"});
    pad_mask_states(pad, false);
    numbers(pad, {"CustomSwell_New", "CustomShrink_New"}, -1000.);
    flags(pad, {"Sided"});
}

void DipEncoder::pad_geometry(const Record& pad) {
    for (const auto field : {"PadWidth_New", "PadHeight_New"}) out_.number(dimension_or_marker(pad, field));
    numbers(pad, {"PadHole", "PadHoleH"});
    integers(pad, {"PadHoleType"});
    flags(pad, {"SurfacePad"});
    integers(pad, {"PadShape_New"});
    flags(pad, {"Standard"});
    const auto points = pcb_children(pad, "PadPoints_New", "pt");
    count(points.size());
    for (const auto& point : points) numbers(point, {"X", "Y"});
}

void DipEncoder::pad_mask_states(const Record& pad, bool extended) {
    for (const auto field : mask_fields) {
        const auto value = pad.valid() ? optional_integer(pad, field, 0) : 0;
        if (extended) integer(value);
        else out_.boolean(value == 2);
    }
}

void DipEncoder::footprint_compatibility_point(const Record& owner, Point position, Point dimensions) {
    constexpr double limit = 100'000.;
    for (const auto& [coordinate, size] : {std::pair{position.x, dimensions.x}, {position.y, dimensions.y}}) {
        // Derive the legacy ratio from the full coordinate and extent this file will store.
        const auto saved_size = round_four_decimals(size);
        const auto scaled = saved_size != 0. ? round_four_decimals(coordinate) / saved_size : 0.;
        const auto bounded = std::clamp(scaled, -limit, limit);
        if (scaled != bounded)
            notices_.add("footprint-compatibility-coordinate", "Bounded the legacy footprint coordinate.", owner,
                "The current drawing geometry is written in full.", Severity::info);
        out_.number(bounded);
    }
}

void DipEncoder::footprint_drawing(const Record& drawing, Point dimensions, Point origin, bool placed, std::optional<Point> position) {
    const bool active = drawing.valid();
    const auto type = active ? drawing.integer("Type") : 0;
    integer(placed && type == 7 && optional_boolean(drawing, "MarkingGenerated", false) ? 700 : type);
    if (active && drawing.target("Pad"))
        notices_.add(placed ? "placed-drawing-pad" : "cached-drawing-pad", "DIP omits a footprint drawing's pad association.",
            drawing, "The drawing geometry is retained.");
    const auto points = pcb_children(drawing, "Points_New", "pt");
    const auto compatibility_point = [&](const Record& point) {
        const auto logical = position ? *position : Point{point.number("X"), point.number("Y")};
        footprint_compatibility_point(drawing, {logical.x - origin.x, logical.y - origin.y}, dimensions);
    };
    const auto control_count = type > 0 && type < 8 ? std::min<std::size_t>(points.size(), type == 6 ? 3 : 2) : 0;
    for (std::size_t i = 0; i < 3; ++i) {
        if (i < control_count) compatibility_point(points[i]);
        else { out_.number(0.); out_.number(0.); }
    }
    flags(drawing, {"Locked"});
    integers(drawing, {"Layer"});
    const auto lines = pcb_children(drawing, "TextLine", "pt");
    out_.text(lines.empty() ? std::u16string{} : lines.front().text("Text"));
    texts(drawing, {"FontName"});
    flags(drawing, {"VectorFont"}, true);
    rounded_integer(active ? drawing.number("FontSize") : 6.);
    numbers(drawing, {"FontScale"}, 1.);
    numbers(drawing, {"FontWidth"}, -1.);
    integer(active ? dip_output_quarters(drawing.number("TextAngle")) : 0);
    integers(drawing, {"TextShow"});
    numbers(drawing, {"Width"}, .3);
    count(points.size());
    for (const auto& point : points) compatibility_point(point);
}

void DipEncoder::caption_drawing(const PcbPlacementOutput& placed, const PcbCaptionDrawing& caption) {
    const auto& anchor = caption.anchor;
    const auto& style = placed.caption_style;
    const Point shifted{anchor.position.x - placed.shift.x, anchor.position.y - placed.shift.y};
    integer(700); // A generated text drawing in the legacy compatibility body.
    footprint_compatibility_point(placed.component, shifted, placed.dimensions);
    for (int coordinate = 0; coordinate < 4; ++coordinate) out_.number(0.);
    out_.boolean(false);
    integer(caption.layer);
    out_.text(caption.text);
    out_.text(style.family);
    out_.boolean(style.vector);
    rounded_integer(style.size);
    out_.number(style.scale);
    out_.number(style.width);
    integer(dip_output_quarters(anchor.angle));
    integer(caption.mode);
    out_.number(-1.);
    count(1);
    footprint_compatibility_point(placed.component, shifted, placed.dimensions);
}

void DipEncoder::caption_extension(const PcbPlacementOutput& placed, const PcbCaptionDrawing& caption) {
    const auto& anchor = caption.anchor;
    out_.number(anchor.position.x - placed.shift.x);
    out_.number(anchor.position.y - placed.shift.y);
    out_.number(anchor.angle);
    integer(anchor.horizontal);
    integer(anchor.vertical);
    integer(-1); // Text alignment and group are independent of the anchor.
    out_.number(1.);
    count(1);
    out_.text(caption.text);
    out_.boolean(false);
    integer(-1);
    out_.boolean(true);
}

void DipEncoder::placed_hole(const Record& hole, Point shift) {
    const bool enabled = hole.valid() && hole.boolean("Enabled");
    out_.boolean(enabled);
    out_.number(hole.valid() ? hole.number("X") - (enabled ? shift.x : 0.) : 0.);
    out_.number(hole.valid() ? hole.number("Y") - (enabled ? shift.y : 0.) : 0.);
    numbers(hole, {"Diam", "HoleDiam"});
    flags(hole, {"Locked"});
}

void DipEncoder::dimension_properties(const Record& dimension, Point shift, bool board, const PcbCachePadLayout* cached_pads) {
    integers(dimension, {"Type"});
    for (const std::string side : {"1", "2"}) {
        const auto mode = dimension.integer("Connected" + side);
        auto member = board ? pcb_dimension_stream_member(dimension, side, mode) : dimension.integer("SubObject" + side);
        auto object = dimension.integer("Object" + side);
        if (cached_pads && dimension.target("Attachment" + side)) {
            if (mode == 0) member = cached_pads->key(member);
            else if (mode == 3) object = cached_pads->key(object);
        }
        integer(mode);
        integer(object);
        integer(member);
        integer(dimension.integer("Point" + side));
    }
    integers(dimension, {"Layer"});
    for (const auto field : {"X1", "Y1", "X2", "Y2", "XD", "YD"})
        out_.number(dimension.number(field) - (field[0] == 'X' ? shift.x : shift.y));
    numbers(dimension, {"ArrowSize"});
    integers(dimension, {"Units"});
    flags(dimension, {"VectorFont"});
    texts(dimension, {"FontName"});
    rounded_integer(dimension.number("FontSize"));
    numbers(dimension, {"FontScale"}, 1.);
    numbers(dimension, {"FontWidth"}, -1.);
    flags(dimension, {"ShowUnits"});
    numbers(dimension, {"Angle"});
    integral_number(dimension, "ExternalRadius");
    integers(dimension, {"PointerMode"});
    texts(dimension, {"PointerText"});
}

void DipEncoder::model_base(const Record& model) {
    texts(model, {"Model3DFile"});
    for (const auto* name : {"Offset", "Rotate", "Zoom"})
        numbers(optional_child(model, name), {"X", "Y", "Z"}, std::string_view(name) == "Zoom" ? 1. : 0.);
    flags(model, {"Mirror", "NoSearch"});
}

void DipEncoder::model_extensions(const Record& model) {
    numbers(model, {"IPC_XOff", "IPC_YOff", "AutoHeight"});
    if (model.valid()) {
        if (model.has("AutoColor")) color(model, "AutoColor");
        else out_.color(0x4b4b4b);
    } else out_.color(0x4b4b4b);
    integers(model, {"Type"});
}

void DipEncoder::placed_components() {
    constexpr std::string_view footprint_text[]{"Value", "Datasheet", "Pattern_Manufacturer"};
    for (const auto& placed : placements()) {
        placement_header(placed);
        const auto& pattern = placed.pattern;
        const auto via_layers = static_via_exclusions(placed.component);
        report_omitted_placed_pattern_prefix(placed.component, pattern, notices_);
        if (options_.diagnostics.report && std::ranges::any_of(footprint_text, [&](const auto field) {
                return pattern.has(field) && !pattern.text(field).empty();
            }))
            notices_.add("placed-pattern-metadata", "DIP omits independent placed-footprint text metadata.", pattern,
                "The editable source footprint retains these values.");
        if (pattern.has("Sided"))
            notices_.add("placed-pattern-sided", "DIP omits the footprint template's default side.", pattern,
                "Placed component and individual pad sides are retained.",
                pattern.boolean("Sided") ? Severity::warning : Severity::info);
        const auto array_count = [&](std::string_view collection, std::string_view kind) {
            const auto rows = optional_child(pattern, collection);
            count(2 + (rows.valid() ? rows.child_count(kind) : 0));
        };
        array_count("Pads", "Pad");
        footprint_slots(pattern, "Pads", "Pad", [&](const Record& pad) {
            if (pad.valid() && pad.has("Id"))
                notices_.add("pad-persistent-key", "DIP generates positional pad keys.", pad,
                    "Pad data and relationships are retained.", Severity::info);
            placed_pad(pad, placed.shift, via_layers);
        });
        const auto authored_shapes = optional_child(pattern, "Shapes");
        count(2 + (authored_shapes.valid() ? authored_shapes.child_count("Shape") : 0) + placed.captions.size());
        placed_drawing_slots(placed, [&](const Record& drawing) {
            footprint_drawing(drawing, placed.dimensions, placed.shift, true, placed.marking_position(drawing));
        }, [&](const PcbCaptionDrawing& caption) { caption_drawing(placed, caption); });
        array_count("Holes", "Hole");
        footprint_slots(pattern, "Holes", "Hole", [&](const Record& hole) { placed_hole(hole, placed.shift); });
        const auto dimensions = pcb_children(pattern, "Dimensions", "Dimension");
        count(dimensions.size());
        for (const auto& row : dimensions) {
            flags(row, {"Enabled", "Locked"});
            dimension_properties(row, row.boolean("Enabled") ? placed.shift : Point{0., 0.});
        }
        model_base(optional_child(pattern, "Model3D"));
    }
}

void DipEncoder::placed_masks() {
    for (const auto& placed : placements())
        footprint_slots(placed.pattern, "Pads", "Pad", [&](const Record& pad) { pad_mask_states(pad, true); });
}

void DipEncoder::placement_geometry(const PcbPlacementOutput& placed, const PcbPlacementConnections& connections) {
    const auto& component = placed.component;
    const auto& pattern = placed.pattern;
    out_.number(placed.dimensions.x);
    out_.number(placed.dimensions.y);
    out_.number(placed.angle);
    flags(pattern, {"OriginCross", "OriginCircle"}, true);
    integers(pattern, {"OriginCommon"}, 1);
    integers(pattern, {"OriginCourtyard"});
    integers(component, {"ShowFiducial"});
    texts(pattern, {"Name_Description", "Name_Unique", "RecoveryCode"});
    flags(pattern, {"RecoveryCode_Generator", "RecoveryCode_Model"}, true);
    flags(component, {"CustomMarkingFont"});
    rounded_integer(optional_number(component, "MarkingFontSize", 5.));
    flags(component, {"MarkingFontAll"});

    const auto marking_shift = placed.marking_shift();
    const auto marking = [&](const Record& owner, const std::string& name) {
        const auto align = optional_integer(owner, name + "Align", 0);
        integer(placed.hide_markings ? 2 : optional_integer(owner, name + "Show", 0));
        integers(owner, {name + "Align", name + "Horz", name + "Vert"});
        out_.number(optional_number(owner, name + "X", 0.) - (align == 8 ? marking_shift.x : 0.));
        out_.number(optional_number(owner, name + "Y", 0.) - (align == 8 ? marking_shift.y : 0.));
        numbers(owner, {name + "Angle"});
    };
    for (const auto name : pcb_marking_labels) for (const auto side : pcb_marking_sides)
        marking(component, pcb_marking_prefix(name, "_", side));
    for (const auto& field : pcb_children(component, "UserFields", "UserField"))
        for (const auto side : pcb_marking_sides) marking(field, side);

    default_pad_extension(pattern);
    footprint_slots(pattern, "Pads", "Pad", [&](const Record& pad) {
        integers(pad, {"Group"}, -1);
        integer(pad.valid() ? connections.pad_group[pad.ordinal()] : -1);
        pad_shape_extension(pad);
    });
    placed_drawing_slots(placed, [&](const Record& drawing) {
        footprint_drawing_extension(drawing, placed.shift, placed.marking_position(drawing));
        integers(drawing, {"Group"}, -1);
        flags(drawing, {"MarkingGenerated"});
    }, [&](const PcbCaptionDrawing& caption) { caption_extension(placed, caption); });
    footprint_slots(pattern, "Holes", "Hole", [&](const Record& hole) { integers(hole, {"Group"}, -1); });
    for (const auto& dimension : pcb_children(pattern, "Dimensions", "Dimension"))
        integers(dimension, {"Group"}, -1);
    model_extensions(optional_child(pattern, "Model3D"));
}

void DipEncoder::paste_geometry(const Record& owner) {
    numbers(owner, {"PadMask_Percent"}, 50.);
    numbers(owner, {"PadMask_EdgeGap"}, .9);
    numbers(owner, {"PadMask_SegmentGap"}, .6);
    numbers(owner, {"PadMask_SegmentSide"}, 3.);
    if (owner.valid()) write_binary_paste_segments(out_, owner);
    else { count(0); count(0); }
}

void DipEncoder::default_pad_extension(const Record& pattern) {
    numbers(pattern, {"PadCorner", "PadShape_X", "PadShape_Y"});
    if (pattern.valid()) write_binary_pad_terminals(out_, pattern); else count(0);
    integers(pattern, {"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State"});
    numbers(pattern, {"CustomSwell_New", "CustomShrink_New"}, -1000.);
    paste_geometry(pattern);
}

void DipEncoder::pad_shape_extension(const Record& pad) {
    numbers(pad, {"PadCorner", "PadAngle", "PadShape_X", "PadShape_Y"});
    if (pad.valid()) write_binary_pad_terminals(out_, pad); else count(0);
    paste_geometry(pad);
}

void DipEncoder::footprint_drawing_extension(const Record& drawing, Point shift, std::optional<Point> position) {
    for (const auto& point : pcb_children(drawing, "Points_New", "pt")) {
        const auto logical = position ? *position : Point{point.number("X"), point.number("Y")};
        out_.number(logical.x - shift.x);
        out_.number(logical.y - shift.y);
    }
    drawing_text_extensions(drawing);
    flags(drawing, {"AllLayers"});
}

void DipEncoder::placement_connections(const PcbPlacementConnections& connections) {
    const auto pair = [&](const std::pair<std::size_t, std::size_t>& edge) {
        count(edge.first + 1);
        count(edge.second + 1);
    };
    count(connections.authored_pairs.size());
    for (const auto& edge : connections.authored_pairs) pair(edge);
    count(connections.groups.size());
    for (const auto& group : connections.groups) {
        out_.boolean(group.connect_all.value_or(false));
        count(group.members.size());
        for (const auto index : group.members) count(index + 1);
        const auto ratlines = connections.ratlines(group.members);
        count(ratlines.size());
        for (const auto& edge : ratlines) pair(edge);
    }
}

void DipEncoder::placed_extensions() {
    for (const auto& placed : placements()) {
        const PcbPlacementConnections connections(placed.component, placed.shift);
        placement_geometry(placed, connections);
        placement_connections(connections);
    }
}

} // namespace diptrace::detail
