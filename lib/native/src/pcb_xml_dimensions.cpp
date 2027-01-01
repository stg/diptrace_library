#include "pcb_xml_input.hpp"
#include "pcb_xml_encoder.hpp"
#include "pcb_import_dimensions.hpp"
#include "xml_footprint_input.hpp"
#include "xml_footprint_output.hpp"

namespace diptrace::detail {
namespace {
#include "generated/physical_xml_vocabulary.inc"

constexpr std::string_view type = "PcbDimension";
constexpr std::string_view dimension_types[]{"Horizontal", "Vertical", "Free", "Radius", "Pointer"};
constexpr std::string_view connections[]{"Pad", "Pattern Shape", "Pattern Hole", "Net", "Plane", "Shape",
    "Board Outline", "Origin", "Panel", "None"};
constexpr std::string_view unit_names[]{"Common", "inch", "mil", "mm"};
constexpr std::int64_t top_dimension_layer = 13;

std::int64_t choice(XMLFields& fields, std::string_view name, std::span<const std::string_view> labels,
        std::int64_t fallback = 0, std::optional<std::string_view> negative = {}) {
    const auto value = fields.take(name);
    return value ? value->choice(labels, negative) : fallback;
}
} // namespace

std::array<std::int64_t, 4> PcbXmlEncoder::dimension_endpoint(const Record& row, std::string_view side) const {
    const std::string suffix(side);
    const auto mode = row.integer("Connected" + suffix);
    std::array result{mode, row.integer("Object" + suffix), row.integer("SubObject" + suffix), row.integer("Point" + suffix)};
    if (mode < 0) return result;
    using enum PcbDimensionTarget;
    const auto selection = row.get("Attachment" + suffix);
    if (mode > std::int64_t(panel))
        throw ReferenceError("DIPXML has no mapping for the dimension attachment kind at " + row.path());
    if (std::holds_alternative<UnresolvedReference>(selection))
        notices_.add("unresolved-dimension-attachment", "Dimension attachment is unavailable.", row,
            "The original geometry and current selector remain editable.");
    if (mode > std::int64_t(hole)) return result;

    const auto active = std::get_if<Record>(&selection);
    auto member = active ? std::optional{*active} : row.target("AttachmentContainer" + suffix);
    if (member && member->kind() == "pt") member = member->parent()->parent();
    if (!member) throw ReferenceError("DIPXML requires an owned physical dimension attachment at " + row.path());
    if (mode == std::int64_t(footprint_drawing) && member->integer("Type") == 7 && optional_boolean(*member, "MarkingGenerated", false)) {
        notices_.add("dimension-marking-attachment", "Destination omits an attachment to calculated marking geometry.", row,
            "The endpoint coordinates remain available.");
        return {-1, 0, 0, 0};
    }
    const auto [owner, key] = placed_member_key(member, static_cast<PlacedMember>(mode));
    result[1] = owner;
    result[2] = key;
    return result;
}

void PcbXmlEncoder::dimensions() {
    const auto rows = pcb_children(board_, "Dimensions", "Dimension");
    if (rows.empty()) return;
    out_.begin("Dimensions");
    for (const auto& row : rows) {
        if (!row.boolean("Enabled")) throw ReferenceError("DIPXML requires an enabled dimension at " + row.path());
        out_.begin("Dimension");
        out_.attribute("Id", row.ordinal());
        for (const auto flag : {"Selected", "Locked", "PanelExclude"})
            if (optional_boolean(row, flag, false)) copy(row, flag, {}, Form::attribute);
        enumeration(row, "Type", dimension_types, Form::attribute);
        enumeration(row, "Layer", layers, Form::attribute);
        out_.attribute("NonSignal", document_layer(row, custom_drawing_layer));
        if (row.integer("GroupId") != -1) copy(row, "Group", "GroupId", Form::attribute);
        for (const auto side : {"1", "2"}) {
            const auto [mode, object, member, point] = dimension_endpoint(row, side);
            out_.attribute(std::string("Connected") + side, xml_label(mode, connections, "None"));
            out_.attribute(std::string("Object") + side, object);
            out_.attribute(std::string("SubObject") + side, member);
            out_.attribute(std::string("Point") + side, point);
        }
        for (const auto [x, y] : {std::pair{"X1", "Y1"}, {"X2", "Y2"}, {"XD", "YD"}}) {
            const auto xy = units_.xml_point({row.number(x), row.number(y)});
            out_.attribute(x, xy.x);
            out_.attribute(y, xy.y);
        }
        length(row, "ArrowSize", {}, Form::attribute);
        enumeration(row, "Units", unit_names, Form::attribute);
        if (row.integer("PointerMode") != 0) enumeration(row, "PointerMode", pointer_modes, Form::attribute);
        copy(row, "FontVector", "VectorFont", Form::attribute);
        fields(row, {"FontScale", "ShowUnits", "Angle", "ExternalRadius"}, Form::attribute);
        const auto stroke = optional_number(row, "FontWidth", -2.);
        out_.attribute("FontWidth", current() && stroke >= 0. ? units_.from_shared(stroke) : stroke);
        font_size(row, "FontSize", Form::attribute);
        const auto mono = optional_boolean(row, "FontMono", false);
        if (current()) out_.attribute("FontMono", mono);
        else if (mono) notices_.add("monospaced-font", "Destination omits monospaced dimension text.", row,
            "The current font choice remains available.");
        copy(row, "FontName");
        if (!row.text("PointerText").empty()) copy(row, "PointerText");
        out_.end();
    }
    out_.end();
}

void PcbXmlInput::dimension_record(Frame& row) {
    auto& f = row.fields;
    (void)f.integer("Id", 0);
    const auto enabled = f.boolean("Enabled", true);
    const auto layer = choice(f, "Layer", layers, top_dimension_layer);
    const auto group = f.integer("Group", -1);
    const auto non_signal = f.integer("NonSignal", 0);
    std::array<LibraryEndpoint, 2> ends;
    for (std::size_t i = 0; i < ends.size(); ++i) {
        const auto suffix = std::to_string(i + 1);
        ends[i] = {choice(f, "Connected" + suffix, connections, -1, "None"), f.integer("Object" + suffix, 0),
            f.integer("SubObject" + suffix, 0), f.integer("Point" + suffix, 0)};
    }
    const auto first = point(f, "X1", "Y1"), last = point(f, "X2", "Y2"), label = point(f, "XD", "YD");
    const auto arrow = f.take("ArrowSize");
    const auto arrow_size = arrow ? (legacy_xml_43_ ? arrow->number() : units_.to_shared(arrow->number())) : 3.;
    const auto size = font_size(f).value_or(4.);
    const auto width = xml_font_stroke(f.number("FontWidth", -2.), units_, current_xml_fields_);
    std::array values{NamedValue{"Enabled", true}, NamedValue{"Selected", f.boolean("Selected", false)},
        NamedValue{"Locked", f.boolean("Locked", false)}, NamedValue{"PanelExclude", f.boolean("PanelExclude", false)},
        NamedValue{"Type", choice(f, "Type", dimension_types, 2)}, NamedValue{"Layer", layer},
        NamedValue{"X1", first.x}, NamedValue{"Y1", first.y}, NamedValue{"X2", last.x}, NamedValue{"Y2", last.y},
        NamedValue{"XD", label.x}, NamedValue{"YD", label.y}, NamedValue{"ArrowSize", arrow_size},
        NamedValue{"Anchor1", Null{}}, NamedValue{"Anchor2", Null{}},
        NamedValue{"Units", choice(f, "Units", unit_names)}, NamedValue{"VectorFont", f.boolean("FontVector", true)},
        NamedValue{"FontName", f.text("FontName", u"Tahoma")}, NamedValue{"FontSize", size}, NamedValue{"FontWidth", width},
        NamedValue{"FontMono", f.boolean("FontMono", false)}, NamedValue{"FontScale", f.number("FontScale", 1.)},
        NamedValue{"ShowUnits", f.boolean("ShowUnits", false)}, NamedValue{"Angle", f.number("Angle", 0.)},
        NamedValue{"ExternalRadius", f.integer("ExternalRadius", -1)}, NamedValue{"PointerMode", choice(f, "PointerMode", pointer_modes)},
        NamedValue{"PointerText", f.text("PointerText", u"")}};
    for (const auto field : {"TextWidth", "TextHeight"}) if (const auto extent = f.take(field)) (void)extent->number();
    if (enabled) dimensions_.push_back({rows_.append(type, row.node, "Dimension", values), row.position, ends, group, layer, non_signal});
}

std::optional<PcbXmlInput::Node> PcbXmlInput::saved_footprint_member(std::int64_t component, std::int64_t member, bool hole) {
    const auto owner = component_keys_.find(component);
    if (owner == component_keys_.end()) return {};
    const auto& placed = placements_[owner->second];
    if (!placed.members) return {};
    const auto& members = hole ? placed.members->holes : placed.members->drawings;
    const auto key = members.find(member);
    if (key == members.end()) return {};
    const auto pattern = rows_.child(placed.node, "Pattern");
    return pattern ? pcb_owned_row(rows_, *pattern, hole ? "Holes" : "Shapes", hole ? "Hole" : "Shape", key->second)
                   : std::nullopt;
}

void PcbXmlInput::finish_dimensions(std::span<const Node> non_signals) {
    if (dimensions_.empty()) return;
    const auto named = [](const KeyTable& keys, std::int64_t key) -> std::optional<Node> {
        const auto found = keys.find(key);
        return found == keys.end() ? std::nullopt : std::optional{found->second};
    };
    using enum PcbDimensionTarget;
    const PcbDimensionLookup lookup = [&](PcbDimensionTarget mode, std::int64_t object, std::int64_t member) -> std::optional<Node> {
        switch (mode) {
        case pad:
            if (const auto* target = saved_pad(object, member)) return target->pad;
            return {};
        case footprint_drawing: case hole: return saved_footprint_member(object, member, mode == hole);
        case trace:
            if (const auto* target = saved_trace(object, member)) return target->trace;
            return {};
        case drawing: return named(drawing_keys_, object);
        case pour: return named(pour_keys_, object);
        case component:
            if (const auto key = component_keys_.find(object); key != component_keys_.end()) return placements_[key->second].node;
            return {};
        default: return {};
        }
    };
    PcbDimensionImport imported;
    std::vector<Node> discard;
    for (const auto& dimension : dimensions_) {
        const auto node = dimension.node;
        if (!imported.bind(rows_, board(), node, dimension.ends, lookup)) {
            discard.push_back(node);
            continue;
        }
        if (dimension.group >= 0) resolved({node, dimension.group, dimension.position}, group_keys_, "Group", "dimension group");
        bind_document_layer(node, type, dimension.layer, dimension.non_signal, non_signals, custom_drawing_layer, top_dimension_layer);
    }
    if (!discard.empty()) rows_.assembler().erase_closed_subtrees(discard);
    imported.report(diagnostics_, "dipxml");
}

} // namespace diptrace::detail
