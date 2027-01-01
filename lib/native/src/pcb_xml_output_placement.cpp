#include "pcb_xml_encoder.hpp"
#include "pcb_import.hpp"
#include "pcb_import_placement.hpp"
#include "pcb_markings.hpp"
#include "pcb_static_via.hpp"
#include "xml_footprint_output.hpp"

#include <diptrace/detail/numeric.hpp>

namespace diptrace::detail {
namespace {

constexpr std::string_view shows[]{"Common", "Show", "Hide"};
constexpr std::string_view alignments[]{"Common", "Center", "Top", "Bottom", "Left", "Right", "Corner", "Auto", "Position"};
constexpr std::string_view horizontal[]{"Center", "Right", "Left"}, vertical[]{"Center", "Bottom", "Top"};

bool default_model(const Record&);

bool matches_implicit_recipe(const Record& record, const std::vector<NamedValue>& defaults,
                             std::span<const std::string_view> exempt_fields, std::span<const std::string_view> emitted_children) {
    for (const auto name : record.field_names()) {
        if (std::ranges::find(exempt_fields, name) != exempt_fields.end()) continue;
        const auto expected = std::ranges::lower_bound(defaults, name, {}, &NamedValue::name);
        const auto actual = record.get(name);
        if (std::holds_alternative<Null>(actual) && (expected == defaults.end() || expected->name != name)) continue;
        if (expected != defaults.end() && expected->name == name) {
            if (actual == expected->value) continue;
            if (const auto integer = std::get_if<std::int64_t>(&expected->value))
                if (const auto real = std::get_if<double>(&actual); real && *real == static_cast<double>(*integer)) continue;
        }
        return false;
    }
    for (const auto& section : record.children()) {
        if (std::ranges::find(emitted_children, section.kind()) != emitted_children.end()) continue;
        if (!section.child_count() && section.field_names().empty()) continue;
        if (section.kind() == "Model3D" && default_model(section)) continue;
        return false;
    }
    return true;
}

bool default_model(const Record& model) {
    // The binary format supplies a 3D settings block even with no attachment.
    // An XML implicit via can reconstruct only the untouched settings.
    static const auto defaults = [] {
        auto value = pcb_import_prototype("Model3D");
        std::ranges::sort(value.values, {}, &NamedValue::name);
        for (auto& child : value.children) std::ranges::sort(child.record.values, {}, &NamedValue::name);
        return value;
    }();
    constexpr std::string_view axes[]{"Offset", "Rotate", "Zoom"};
    if (!matches_implicit_recipe(model, defaults.values, {}, axes)) return false;
    for (const auto& axis : defaults.children) if (model.child_count(axis.name))
        if (!matches_implicit_recipe(model.child(axis.name), axis.record.values, {}, {})) return false;
    return true;
}

bool matches_implicit_pattern(const Record& pattern) {
    static const auto pattern_defaults = [] {
        auto fields = pcb_import_prototype("PcbPattern").values;
        for (auto& field : fields) {
            if (field.name == "Type") field.value = static_via_type;
            else if (field.name == "Mounting") field.value = std::int64_t{0};
        }
        fields.insert(fields.end(), {{"Pattern_CategoryName", u""}, {"Pattern_CategoryIndex", std::int64_t{-1}},
            {"RefDes", u""}, {"Datasheet", u""}});
        std::ranges::sort(fields, {}, &NamedValue::name);
        return fields;
    }();
    constexpr std::string_view projections[]{"Width", "Height", "PadWidth", "PadHeight", "PadTerminalCount"};
    constexpr std::string_view children[]{"Pads"};
    return matches_implicit_recipe(pattern, pattern_defaults, projections, children);
}

bool matches_implicit_pad(const Record& pad, bool supports_note) {
    const auto number = pad.text("StringNumber"), name = pad.text("Name");
    // PCB XML reconstructs the sole via pad as number 1. Older binary and
    // ASCII files can leave that number blank or put it in the label slot.
    if (!(number == u"1" && (supports_note || name.empty())) && !static_via_uses_generated_pad_number(pad)) return false;
    static const auto pad_defaults = [] {
        auto fields = pcb_import_prototype("PcbPad").values;
        std::ranges::sort(fields, {}, &NamedValue::name);
        return fields;
    }();
    constexpr std::string_view pad_projections[]{"Name", "StringNumber", "Index", "PadTerminalCount", "EffectiveBlindLayers", "Net", "NetNumber",
        "DirectNet", "PadWidth_New", "PadHeight_New", "PadHole", "PadHoleH", "ShieldGroup", "SignalDelay", "Standard",
        "DisableTopMask", "DisableBottomMask", "DisableTopPaste", "DisableBottomPaste", "CustomSwell_New", "CustomShrink_New",
        "PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"};
    constexpr std::string_view pad_children[]{"HideLayer", "BlindLayer", "CustomSpokes", "TeardropParams",
        "PadMask_TopSegments", "PadMask_BotSegments"};
    return matches_implicit_recipe(pad, pad_defaults, pad_projections, pad_children);
}

bool default_hidden_marking(const Record& row, std::string_view label) {
    for (const auto side : pcb_marking_sides) {
        const auto prefix = pcb_marking_prefix(label, "_", side);
        if (optional_integer(row, prefix + "Show", 2) != 2) return false;
        for (const auto field : {"Align", "Horz", "Vert"})
            if (optional_integer(row, prefix + field, 0) != 0) return false;
        for (const auto field : {"X", "Y", "Angle"})
            if (optional_number(row, prefix + field, 0.) != 0.) return false;
    }
    return true;
}

} // namespace

bool PcbXmlEncoder::implicit_placement(const Record& component, std::int64_t kind) const {
    if (!component.boolean("Enabled")) throw ReferenceError("DIPXML requires an enabled placement at " + component.path());
    const auto pattern = component.child("Pattern");
    if (kind != static_via_type) return false;
    const auto pads = pcb_children(pattern, "Pads", "Pad");
    if (!component.target("Via") || pads.size() != 1)
        throw ReferenceError("DIPXML via requires a selected style and one current pad at " + component.path());
    if (pattern.child_count("Model3D") && !default_model(pattern.child("Model3D")))
        throw ReferenceError("DIPXML via initialization cannot preserve the independent 3D settings at " + component.path());
    return matches_implicit_pad(pads.front(), current()) && matches_implicit_pattern(pattern);
}

std::pair<std::int64_t, std::int64_t> PcbXmlEncoder::placed_member_key(const std::optional<Record>& selected,
                                                                    PlacedMember kind) const {
    if (!selected) return {-1, -1};
    const auto members = selected->parent();
    const auto pattern = members ? members->parent() : std::nullopt;
    const auto component = pattern ? pattern->parent() : std::nullopt;
    if (!component || component->type() != "PcbComponent" || component->ordinal() >= placements_.size())
        throw ReferenceError("DIPXML member has no emitted placement at " + selected->path());
    const auto& keys = placements_[component->ordinal()].members[static_cast<std::size_t>(kind)];
    const auto index = selected->ordinal();
    if (index >= keys.size() || keys[index] < 0)
        throw ReferenceError("DIPXML physical member has no emitted key at " + selected->path());
    return {static_cast<std::int64_t>(component->ordinal()), keys[index]};
}

std::pair<std::int64_t, std::int64_t> PcbXmlEncoder::pad_key(const std::optional<Record>& selected) const {
    return placed_member_key(selected, PlacedMember::pad);
}

void PcbXmlEncoder::pad_endpoints(const Record& row) {
    for (const auto [component, pad] : {std::pair{"Comp1", "Pad1"}, {"Comp2", "Pad2"}}) {
        const auto [owner, key] = pad_key(row.target(pad));
        if (key == 0) throw ReferenceError("DIPXML length or guide endpoint requires a positive pad key at " + row.path());
        out_.attribute(component, owner);
        out_.attribute(pad, key);
    }
}

void PcbXmlEncoder::ratlines() {
    const auto rows = pcb_children(board_, "Ratlines", "Ratline");
    if (rows.empty() && !writes_empty_board_sections()) return;
    out_.begin("Ratlines");
    for (const auto& line : rows) {
        if (!optional_boolean(line, "Enabled", true)) {
            notices_.add("inactive-ratline", "Destination omits an inactive connection guide.", line,
                "Active guides and electrical assignments remain.", Severity::info);
            continue;
        }
        out_.begin("Ratline");
        out_.attribute("Id", line.ordinal());
        copy(line, "Hidden", {}, Form::attribute);
        for (const auto [x, y] : {std::pair{"X1", "Y1"}, {"X2", "Y2"}}) {
            const auto xy = units_.xml_point({optional_number(line, x, 0.), optional_number(line, y, 0.)});
            out_.attribute(x, xy.x);
            out_.attribute(y, xy.y);
        }
        pad_endpoints(line);
        out_.end();
    }
    out_.end();
}

void PcbXmlEncoder::placed_marking(const Record& row, geometry::Point shift, bool hidden, std::string_view label) {
    for (const auto side : pcb_marking_sides) {
        const auto prefix = pcb_marking_prefix(label, label.empty() ? "" : "_", side);
        out_.begin(side);
        out_.attribute("Show", xml_label(hidden ? 2 : optional_integer(row, prefix + "Show", 0), shows));
        const auto align = optional_integer(row, prefix + "Align", 0);
        out_.attribute("Align", xml_label(align, alignments));
        out_.attribute("Horz", xml_label(optional_integer(row, prefix + "Horz", 0), horizontal, horizontal[2]));
        out_.attribute("Vert", xml_label(optional_integer(row, prefix + "Vert", 0), vertical, vertical[2]));
        const auto fixed = align == 8 ? shift : geometry::Point{};
        const auto xy = units_.xml_point({optional_number(row, prefix + "X", 0.) - fixed.x,
            optional_number(row, prefix + "Y", 0.) - fixed.y});
        out_.attribute("X", xy.x);
        out_.attribute("Y", xy.y);
        out_.attribute("Angle", optional_number(row, prefix + "Angle", 0.));
        out_.end();
    }
}

void PcbXmlEncoder::placed_pad(const Record& component, const Record& pad, std::int64_t internal_group) {
    const auto& placement = placements_.at(component.ordinal());
    const bool via = placement.kind == static_via_type;
    out_.begin("Pad");
    out_.attribute("Id", pad_key(pad).second);
    copy(pad, "NetId", "NetNumber", Form::attribute);
    if (current()) copy(pad, "DefStyle", "Standard", Form::attribute);
    else if (via && pad.boolean("Standard"))
        notices_.add("pad-style-inheritance", "Destination loads the static-via pad with individual inheritance.", pad,
            "Mask, drill and electrical settings remain available.");
    if (const auto delay = optional_number(pad, "SignalDelay", 0.); delay != 0.)
        out_.attribute("SignalDelay", delay);
    // The editor uses this selector to rebuild guides on load. The pad group
    // comes from the same connectivity plan as the explicit group records.
    if (!via) out_.attribute("InternalConnection", internal_group);
    if (optional_integer(pad, "ShieldGroup", -1) >= 0) {
        if (!initial_profile()) copy(pad, "ShieldGroup", {}, Form::attribute);
        else notices_.add("shield-groups", "Destination omits the pad shield-group assignment.", pad, "The physical pad remains available.");
    }
    const auto name = pad.text("Name");
    if (current() && !name.empty() && !(via && static_via_uses_generated_pad_number(pad)))
        scalar("Note", name);
    if (via) {
        if (!placement.style.empty() && !matches_implicit_pad(pad, current()))
            notices_.add("xml-via-pad-data", "DIPXML reload initializes the pad from the via style.", pad,
                "Connectivity and placed options remain. The physical template carries the independent pad data.");
        write_xml_pad_mask(out_, pad, units_, true, optional_boolean(component, "BottomSide", false));
    }
    if (const auto hidden = pcb_children(pad, "HideLayer", "Item"); !hidden.empty()) {
        out_.begin("HideRingLay");
        for (const auto& row : hidden) {
            if (!row.target("Layer")) throw ReferenceError("DIPXML requires a current hidden-ring layer at " + row.path());
            copy(row, "Item", "Lay");
        }
        out_.end();
    }
    const auto blind = static_via_exclusions(component);
    if (blind && !blind->empty()) {
        out_.begin("BlindLay");
        for (const auto& row : *blind) scalar("Item", static_cast<std::int64_t>(row.ordinal()));
        out_.end();
    } else if (!blind) {
        const auto layers = pcb_children(pad, "BlindLayer", "Item");
        if (!layers.empty()) {
            out_.begin("BlindLay");
            for (const auto& row : layers) {
                if (!row.target("Layer")) throw ReferenceError("DIPXML requires a current blind layer at " + row.path());
                copy(row, "Item", "Lay");
            }
            out_.end();
        }
    }
    if (const auto spokes = pcb_children(pad, "CustomSpokes", "CustomSpoke"); !spokes.empty()) {
        out_.begin("CustomSpokes");
        for (const auto& row : spokes) {
            // An absent layer is the global override. Preserve its -1 selector.
            if (std::holds_alternative<UnresolvedReference>(row.get("Layer")))
                throw ReferenceError("DIPXML cannot address the unavailable thermal layer at " + row.path());
            out_.begin("CustomSpoke");
            fields(row, {"Lay", "Type", "Spoke"}, Form::attribute);
            length(row, "Width", {}, Form::attribute);
            out_.end();
        }
        out_.end();
    }
    teardrop_parameters(pad);
    out_.end();
}

void PcbXmlEncoder::placement_connections(const Record& component, const PcbPlacementConnections& connections) {
    const auto& keys = placements_.at(component.ordinal()).members[static_cast<std::size_t>(PlacedMember::pad)];
    if (!connections.authored_pairs.empty()) {
        out_.begin("IntConRecords");
        for (const auto& [first, second] : connections.authored_pairs) {
            out_.begin("Item");
            out_.attribute("X", keys.at(first));
            out_.attribute("Y", keys.at(second));
            out_.end();
        }
        out_.end();
    }
    if (connections.groups.empty()) return;
    out_.begin("InternalConnections");
    for (const auto& group : connections.groups) {
        out_.begin("IntCon");
        out_.attribute("ConnectAll", group.connect_all.value_or(false));
        out_.begin("PadId");
        for (const auto pad : group.members) scalar("Item", keys.at(pad));
        out_.end();
        std::vector<std::pair<std::size_t, std::size_t>> guides;
        try {
            guides = connections.ratlines(group.members);
        } catch (const std::invalid_argument&) {
            // XML can store pad positions beyond the positional guide grid.
            // The editor can regenerate its optional guides from the pad group.
        }
        if (!guides.empty()) {
            out_.begin("Ratlines");
            for (const auto& [first, second] : guides) {
                out_.begin("Ratline");
                out_.attribute("X", keys.at(first));
                out_.attribute("Y", keys.at(second));
                out_.end();
            }
            out_.end();
        }
        out_.end();
    }
    out_.end();
}

void PcbXmlEncoder::placed_components() {
    const auto components = board_.child("Components").children("Component");
    if (components.empty()) return;
    out_.begin("Components");
    for (const auto& row : components) {
        const auto pattern = row.child("Pattern");
        const auto via = row.target("Via");
        const auto& plan = placements_.at(row.ordinal());
        const PcbPlacementConnections connections(row, plan.shift);
        const auto base = std::get<std::u16string>(row.get("BaseName", u""));
        if (!base.empty() && base != pattern.text("Name"))
            notices_.add("component-base-name", "Destination omits the independent component base name.", row,
                "The current placement and footprint names remain available.");
        if (row.target("Layer"))
            notices_.add("component-connected-layer", "Destination omits the component's independent connected layer.", row,
                "The placement and electrical assignments remain available.");
        if (row.child_count("Suppliers")) {
            const auto source = row.child("Suppliers");
            const bool supplied = std::ranges::any_of(source.field_names(), [&](auto name) {
                if (name == "MainSupplier") return false;
                const auto value = source.get(name);
                return !std::holds_alternative<Null>(value) && value != Value{u""} && value != Value{false};
            });
            if (supplied || !pcb_children(source, "Prices", "Quote").empty())
                notices_.add("placed-supplier-data", "Destination omits the component's separate supplier fields.", source,
                    "The placement and source document remain editable.");
            if (optional_boolean(source, "MainSupplier", false))
                notices_.add("supplier-preference", "PCB XML omits the cached preferred-supplier match.", source,
                    "The preferred-supplier match depends on application settings.", Severity::info);
        }
        out_.begin("Component");
        out_.attribute("Id", row.ordinal());
        const auto kind = plan.kind;
        const auto hidden_markings = pcb_standalone_hidden_markings(kind);
        const auto mounting_hole = kind == 15;
        const auto standalone = mounting_hole || kind == static_via_type;
        const auto omit_placement_defaults = mounting_hole || initial_profile();
        const auto omit_side_and_font_defaults = mounting_hole || (kind == static_via_type && initial_profile());
        if (kind == static_via_type) out_.attribute("Type", "Via");
        else if (mounting_hole) out_.attribute("Type", "MtHole");
        else if (kind == 14) out_.attribute("Type", "Pad");
        else out_.attribute("Type", kind);
        if (via && (kind == static_via_type || via->ordinal() != 0)) out_.attribute("ViaStyle", via->ordinal());
        else if (!via && kind != static_via_type) out_.attribute("ViaStyle", -1);
        if (!plan.style.empty()) out_.attribute("PatternStyle", plan.style);
        if (current()) {
            constexpr std::string_view common[]{"Show", "Hide"}, courtyard[]{"Show", "Hide", "Show if not center"};
            out_.attribute("OriginCommon", xml_label(pattern.integer("OriginCommon"), common));
            out_.attribute("OriginCourtyard", xml_label(pattern.integer("OriginCourtyard"), courtyard));
        }
        copy(row, "UpdateId", "HiddenId", Form::attribute);
        const auto xy = units_.xml_point(geometry::transform(plan.shift, {row.number("X"), row.number("Y")}, row.number("Angle")));
        out_.attribute("X", xy.x);
        out_.attribute("Y", xy.y);
        if (!omit_placement_defaults || row.number("Angle") != 0.) copy(row, "Angle", {}, Form::attribute);
        const auto bottom = optional_boolean(row, "BottomSide", false);
        if (!omit_side_and_font_defaults || bottom) out_.attribute("Side", bottom ? "Bottom" : "Top");
        constexpr std::string_view grid[]{"Pad", "Origin"};
        const auto alignment = optional_integer(row, "GsType", 0);
        if (!mounting_hole || alignment != (current() ? 1 : 0)) out_.attribute("GridAlign", xml_label(alignment, grid));
        const auto show_fiducials = optional_integer(row, "ShowFiducial", 0);
        if (!omit_placement_defaults || show_fiducials != 0) out_.attribute("ShowFiducials", xml_label(show_fiducials, shows));
        if (!omit_placement_defaults || optional_boolean(row, "Flipped", false)) copy(row, "Flip", "Flipped", Form::attribute);
        if (!omit_placement_defaults || optional_boolean(row, "HorizontalFlip", false)) copy(row, "HorzFlip", "HorizontalFlip", Form::attribute);
        for (const auto flag : {"Selected", "Locked", "PanelExclude"})
            if (!omit_placement_defaults || optional_boolean(row, flag, false)) copy(row, flag, {}, Form::attribute);
        for (const auto flag : {"CustomMarkingFont", "MarkingFontAll"})
            if (!mounting_hole || optional_boolean(row, flag, false)) copy(row, flag, {}, Form::attribute);
        if (row.integer("GroupId") >= 0) copy(row, "Group", "GroupId", Form::attribute);
        if (optional_integer(row, "ShieldGroup", -1) >= 0) {
            if (!initial_profile()) copy(row, "ShieldGroup", {}, Form::attribute);
            else notices_.add("shield-groups", "Destination omits the component shield group.", row, "The current placement remains available.");
        }
        if (optional_number(row, "PlacementClearance", -1.) >= 0.) length(row, "PlacementClearance", {}, Form::attribute);
        const auto size = optional_number(row, "MarkingFontSize", 5.), nominal = round_integral(size);
        if (!omit_side_and_font_defaults || size != 5.) out_.attribute("MarkingFontSize", nominal);
        if (size != nominal) {
            if (current()) out_.attribute("MarkingFontSizeFloat", size);
            else notices_.add("fractional-font-size", "Destination rounds the placement marking font size.", row,
                "The source document retains its exact size.");
        }
        if (mounting_hole || initial_profile()) {
            for (const auto name : {"RefDes", "Name", "Value"}) scalar(name, row.get(name, u""));
        } else {
            for (const auto name : {"Name", "RefDes", "Value"}) scalar(name, row.get(name, u""));
        }
        if (plan.style.empty())
            for (const auto [field, inherited] : {std::pair{"Manufacturer", "Pattern_Manufacturer"}, {"Datasheet", "Datasheet"}}) {
                const auto value = row.get(field, u"");
                if (!mounting_hole || value != Value{u""} || pattern.get(inherited, u"") != Value{u""}) scalar(field, value);
            }
        const auto path = row.get("LibPath", u""), variable = row.get("LibPath_Variable", u"");
        if (standalone ? path != Value{u""} || variable != Value{u""} : row.has("LibPath") || row.has("LibPath_Variable")) {
            out_.begin("LibPath");
            scalar("Path", path);
            scalar("Var", variable);
            out_.end();
        }
        const auto rotates = optional_boolean(board_, "CompRotate", pcb_default_rotate_markings);
        const auto marking_angle = pcb_marking_axes_angle(rotates, row.number("Angle"));
        const auto marking_shift = marking_angle ? geometry::transform(plan.shift, {}, marking_angle) : plan.shift;
        for (const auto label : pcb_marking_labels) {
            // Reopening reconstructs the hidden markings of these placements.
            if (standalone && default_hidden_marking(row, label)) continue;
            out_.begin(std::string(label) + "Marking");
            placed_marking(row, marking_shift, hidden_markings, label);
            out_.end();
        }
        if (const auto users = pcb_children(row, "UserFields", "UserField"); !users.empty()) {
            out_.begin("AddFields");
            constexpr std::string_view types[]{"Text", "Link"};
            for (const auto& item : users) {
                out_.begin("AddField");
                enumeration(item, "Type", types, Form::attribute);
                copy(item, "Name");
                copy(item, "Text", "Value");
                placed_marking(item, marking_shift, hidden_markings);
                out_.end();
            }
            out_.end();
        }
        if (const auto exclusions = pcb_children(row, "AssemblyExclude", "Item"); !exclusions.empty()) {
            out_.begin("AssemblyExclude");
            const auto variants = board_.child("AssemblyVariants").child_count("AssemblyVariant");
            for (const auto& item : exclusions) {
                const auto position = item.integer("Index");
                if (std::holds_alternative<UnresolvedReference>(item.get("Variant")) && position >= 0 &&
                        static_cast<std::uint64_t>(position) < variants)
                    throw ReferenceError("DIPXML assembly exclusion would select a different variant at " + item.path());
                copy(item, "Item", "Index");
            }
            out_.end();
        }
        if (const auto path = pcb_children(row, "HierarchyPath", "Item"); !standalone && !path.empty()) {
            if (optional_integer(row, "HiddenId", -1) < 0)
                throw ReferenceError("DIPXML hierarchy needs a current linked component at " + row.path());
            out_.begin("HierarchyPath");
            for (const auto& step : path) copy(step, "Item", "Id");
            copy(row, "Item", "HiddenId");
            out_.end();
        }
        if (!mounting_hole || !connections.pads.empty()) {
            out_.begin("Pads");
            for (const auto& pad : connections.pads) placed_pad(row, pad, connections.pad_group[pad.ordinal()]);
            out_.end();
        }
        placement_connections(row, connections);
        const auto category = row.get("Component_CategoryName", u"");
        const auto index = optional_integer(row, "Component_CategoryIndex", -1);
        const auto classifications = pcb_children(row, "Component_CategoryTypes", "CategoryType");
        if (category != Value{u""} || index >= 0 || !classifications.empty()) {
            out_.begin("Category");
            out_.attribute("Index", index);
            if (category != Value{u""}) scalar("Name", category);
            if (!classifications.empty()) {
                out_.begin("CategoryTypes");
                for (const auto& item : classifications) {
                    out_.begin("CategoryType");
                    for (const auto [tag, field] : {std::pair{"Type", "TypeIndex"}, {"SubType", "SubTypeIndex"}}) {
                        out_.begin(tag);
                        copy(item, "Index", field, Form::attribute);
                        out_.text(item.text(tag));
                        out_.end();
                    }
                    out_.end();
                }
                out_.end();
            }
            out_.end();
        }
        out_.end();
    }
    out_.end();
}

} // namespace diptrace::detail
