#include "pcb_asc_placement.hpp"

#include "pcb_dip_encoder.hpp"
#include "pcb_markings.hpp"

namespace diptrace::detail::pcb_asc {
namespace {

std::string saved_pad_name(std::string_view name) {
    const auto wide = unicode::from_utf8(name);
    for (const auto& [saved, model] : pad_aliases)
        if (wide == model) return unicode::to_utf8(saved);
    return std::string(name);
}

void check_children(const Record& row, std::initializer_list<std::string_view> handled) {
    for (const auto& child : row.children())
        if (std::ranges::find(handled, child.kind()) == handled.end())
            throw std::invalid_argument("PCB ASC footprint section needs a mapping at " + child.path());
}

std::int64_t selection(const Record& row, std::string_view name, std::string_view unresolved_key = "Index") {
    const auto current = row.get(name, Null{});
    if (const auto* record = std::get_if<Record>(&current)) return static_cast<std::int64_t>(record->ordinal());
    if (const auto* selector = std::get_if<UnresolvedReference>(&current)) {
        const auto slot = std::ranges::find(selector->selector, unresolved_key, &NamedValue::name);
        if (slot != selector->selector.end()) return std::get<std::int64_t>(slot->value);
        throw ReferenceError("unavailable PCB ASC selector at " + row.path());
    }
    if (!std::holds_alternative<Null>(current)) throw ReferenceError("invalid PCB ASC selector at " + row.path());
    return -1;
}

void fixed_marking(const Record& row, const std::string& prefix, geometry::Point shift, std::vector<NamedValue>& fields) {
    if (optional_integer(row, prefix + "Align", 0) != 8) return;
    auto x = prefix + "X", y = prefix + "Y";
    const auto px = optional_number(row, x, 0.) - shift.x, py = optional_number(row, y, 0.) - shift.y;
    fields.push_back({std::move(x), px});
    fields.push_back({std::move(y), py});
}
} // namespace

void PlacementOutput::placements(const Record& board) {
    begin("Components");
    const bool show_fiducials = !board.child_count("Settings") || optional_boolean(board.child("Settings"), "ShowCompFiducials", true);
    for (const auto& placement : pcb_children(board, "Components", "Component")) component(placement, show_fiducials);
    out.end();
}

void PlacementOutput::owned_fields(const Record& row, std::initializer_list<std::string_view> excluded,
        std::span<const std::pair<std::string_view, std::string_view>> aliases, std::span<const NamedValue> overrides) {
    for (const auto name : row.field_names()) {
        if (std::ranges::find(excluded, name) != excluded.end()) continue;
        const auto spelling = std::ranges::find_if(aliases, [name](const auto& item) { return item.first == name; });
        const auto saved = spelling == aliases.end() ? name : spelling->second;
        const auto changed = std::ranges::find(overrides, name, &NamedValue::name);
        if (changed == overrides.end()) field(row, saved, name);
        else value(saved, changed->value, row);
    }
    for (const auto& changed : overrides) if (!row.has(changed.name)) value(changed.name, changed.value, row);
}

void PlacementOutput::component(const Record& row, bool show_fiducials) {
    check_children(row, {"Pattern", "UserFields", "AssemblyExclude", "HierarchyPath", "IntConRecords",
        "InternalConnections", "Component_CategoryTypes", "Suppliers"});
    const auto pattern = row.child("Pattern");
    check_children(pattern, {"Pads", "Shapes", "Holes", "Dimensions", "Model3D", "PadTerminal", "PadPoints",
        "PadMask_TopSegments", "PadMask_BotSegments", "Pattern_CategoryTypes", "PossibleNames"});
    const auto placement = pcb_placement_output(row, show_fiducials, notices, Format::asc);
    const auto shift = placement.shift;
    const bool shifted = shift.x != 0. || shift.y != 0.;
    auto refdes = row.text("RefDes");
    bool altered = false;
    for (auto& character : refdes) {
        if (character == u' ' || character == u'(' || character == u')' || character == u'"' ||
                character == u'\n' || character == u'\r' || character == u'\t') {
            character = u'!';
            altered = true;
        }
    }
    if (altered) notices.add("asc-token-sanitization", "PCB ASC replaces syntax and whitespace in unquoted reference designators.",
        row, "The authored reference designator remains available.");
    begin("Component");
    text_value(row.text("Name"), row);
    if (!refdes.empty()) out.bare_token(project(std::move(refdes), row));
    std::vector<NamedValue> positions;
    if (shifted) positions = {{"X", placement.position.x}, {"Y", placement.position.y}};
    if (shifted || placement.hide_markings) {
        for (const auto label : pcb_marking_labels) for (const auto side : pcb_marking_sides) {
            const auto prefix = pcb_marking_prefix(label, "_", side);
            if (shifted) fixed_marking(row, prefix, shift, positions);
            if (placement.hide_markings) positions.push_back({prefix + "Show", std::int64_t{2}});
        }
    }
    owned_fields(row, {"Name", "RefDes", "Group", "GroupId", "Layer", "ConnectedLayer", "Via", "ViaStyle", "Number", "ShieldGroup"}, {}, positions);
    value("Group", selection(row, "Group"), row);
    value("ConnectedLayer", selection(row, "Layer"), row);
    value("ViaStyle", selection(row, "Via"), row);
    value("Number", static_cast<std::int64_t>(row.ordinal()), row);
    if (optional_integer(row, "ShieldGroup", -1) != -1)
        notices.add("component-shield-group", "PCB ASC omits component shield-group membership.", row, "Other component settings remain.");
    value("Pattern", pattern.text("Name"), pattern);
    positions.clear();
    const auto type = placement.kind;
    if (shifted && type != 15 && type != 16)
        positions = {{"OriginX", pattern.number("OriginX") - shift.x}, {"OriginY", pattern.number("OriginY") - shift.y}};
    if (type != pattern.integer("Type")) positions.push_back({"Type", type});
    owned_fields(pattern, {"Name", "Datasheet", "RefDes", "Sided", "Pattern_Manufacturer", "PadTerminalCount"}, {}, positions);
    for (const auto name : {"Datasheet", "RefDes", "Pattern_Manufacturer"})
        if (pattern.has(name) && !pattern.text(name).empty())
            notices.add("placed-pattern-metadata", "PCB ASC omits independent footprint text metadata.", pattern, "Component metadata remains.");
    if (optional_boolean(pattern, "Sided", false))
        notices.add("placed-pattern-metadata", "PCB ASC omits independent footprint-sidedness metadata.", pattern, "Placed side remains.");

    terminals(pattern);
    points(pattern, "PadPoints", "PadPoints", "Type");
    paste(pattern, "PadMask_TopSegments");
    paste(pattern, "PadMask_BotSegments");
    const PcbPlacementConnections connections(row, shift);
    begin("Pads");
    std::size_t slot = 0;
    footprint_slots(pattern, "Pads", "Pad", [&](const Record& pad_row) {
        pad(pad_row, pattern, slot, pad_row.valid() ? connections.pad_group.at(slot - 1) : -1, shift);
        ++slot;
    });
    out.end();
    begin("Shapes");
    footprint_slots(pattern, "Shapes", "Shape", [&](const Record& shape) { drawing(shape, pattern, shift); });
    out.end();
    begin("Holes");
    footprint_slots(pattern, "Holes", "Hole", [&](const Record& hole_row) { hole(hole_row, shift); });
    out.end();
    dimensions(pattern, shift);
    model(pattern);

    const auto names = pcb_children(pattern, "PossibleNames", "PossibleName");
    begin("PossibleNames"); count(names.size());
    for (const auto& name : names)
        value("PossibleName", name.text("Name"), name);
    out.end_section();
    classifications(row, "Component_CategoryTypes", "Component_Type");
    classifications(pattern, "Pattern_CategoryTypes", "Pattern_Type");
    if (row.child_count("Suppliers")) {
        const auto supplier = row.child("Suppliers");
        if ((supplier.has("SourceLocator") && !supplier.text("SourceLocator").empty()) ||
                !pcb_children(supplier, "Prices", "Quote").empty())
            notices.add("supplier-details", "PCB ASC omits supplier source locators and price breaks.", supplier,
                "The selected supplier and currency remain.");
        begin("Suppliers"); owned_fields(supplier, {"SourceLocator"}); out.end();
    }
    begin("UserFields");
    for (const auto& user : pcb_children(row, "UserFields", "UserField")) {
        begin("UserField"); text_value(user.text("Name"), user); text_value(user.text("Value"), user);
        out.integer(user.integer("Type"));
        positions.clear();
        if (shifted) for (const auto side : pcb_marking_sides) fixed_marking(user, side, shift, positions);
        if (placement.hide_markings)
            for (const auto side : pcb_marking_sides) positions.push_back({std::string(side) + "Show", std::int64_t{2}});
        owned_fields(user, {"Name", "Value", "Type"}, {}, positions);
        out.end();
    }
    out.end();
    const auto steps = type == 15 || type == 16 ? std::vector<Record>{} : pcb_children(row, "HierarchyPath", "Item");
    const auto hidden = optional_integer(row, "HiddenId", -1);
    begin("Hidden_Path");
    count(steps.empty() || hidden < 0 ? 0 : steps.size() + 1);
    if (!steps.empty() && hidden >= 0) {
        for (const auto& step : steps) {
            const auto link = step.target("Block");
            value("pt", link ? link->integer("Id") : selection(step, "Block", "Id"), step);
        }
        value("pt", hidden, row);
    }
    out.end_section();
    const auto exclusions = pcb_children(row, "AssemblyExclude", "Item");
    begin("AssemblyExclude"); count(exclusions.size());
    for (const auto& excluded : exclusions) value("pt", selection(excluded, "Variant"), excluded);
    out.end_section();
    internal_connections(row, connections);
    out.end();
}

void PlacementOutput::pad(const Record& row, const Record& pattern, std::size_t key, std::int64_t connection, geometry::Point shift) {
    begin("Pad"); count(key);
    if (!row.valid()) {
        out.text(u""); out.text(u""); real(0.); real(0.);
        for (const auto name : {"Number", "NetNumber", "IntOwner"}) value(name, std::int64_t{-1}, pattern);
        begin("PadTerminals"); out.end();
        out.end();
        return;
    }
    check_children(row, {"PadPoints_New", "PadTerminal", "HideLayer", "BlindLayer", "CustomSpokes", "TeardropParams",
        "PadMask_TopSegments", "PadMask_BotSegments"});
    text_value(row.text("StringNumber"), row); text_value(row.text("Name"), row);
    real(row.number("X") - shift.x); real(row.number("Y") - shift.y);
    constexpr std::string_view excluded[]{"StringNumber", "Name", "X", "Y", "Id", "ShieldGroup", "Net", "DirectNet",
        "NetNumber", "InternalConnection", "EffectiveBlindLayers", "Index", "PadTerminalCount"};
    for (const auto name : row.field_names()) if (std::ranges::find(excluded, name) == std::end(excluded)) {
        const auto current = row.get(name);
        const auto saved = saved_pad_name(name);
        if ((name == "PadWidth_New" || name == "PadHeight_New") && std::holds_alternative<Null>(current))
            value(saved, -1., row);
        else value(saved, current, row);
    }
    value("Number", static_cast<std::int64_t>(key), row);
    field(row, "NetNumber");
    value("IntOwner", connection, row);
    terminals(row);
    points(row, "PadPoints_New", "PadPoints");
    paste(row, "PadMask_TopSegments");
    paste(row, "PadMask_BotSegments");
    for (const auto name : {"HideLayer", "BlindLayer"}) {
        begin(name);
        if (name == std::string_view("BlindLayer")) {
            const auto layers = row.get("EffectiveBlindLayers", Tuple{});
            for (const auto& layer : std::get<Tuple>(layers)) {
                const auto link = std::get_if<Record>(&layer);
                if (!link) throw ReferenceError("PCB ASC blind-span view requires copper positions");
                value("pt", static_cast<std::int64_t>(link->ordinal()), row);
            }
        } else for (const auto& item : pcb_children(row, name, "Item")) value("pt", selection(item, "Layer"), item);
        out.end();
    }
    begin("CustomSpokes");
    for (const auto& item : pcb_children(row, "CustomSpokes", "CustomSpoke")) {
        begin("CustomSpoke"); value("Layer", selection(item, "Layer"), item);
        fields(item, {"Type", "Spoke", "Width"}); out.end();
    }
    out.end();
    teardrops(row);
    if (row.has("Id")) notices.add("pad-persistent-key", "PCB ASC generates positional pad keys.", row,
        "Current pad relationships remain.", Severity::info);
    if (optional_integer(row, "ShieldGroup", -1) != -1)
        notices.add("pad-shield-group", "PCB ASC omits pad shield-group membership.", row, "Other pad settings remain.");
    out.end();
}

void PlacementOutput::teardrops(const Record& row) {
    if (!row.child_count("TeardropParams")) return;
    const auto parameters = row.child("TeardropParams");
    for (const auto& [saved, model] : teardrop_fields) {
        const auto field_name = unicode::to_utf8(model);
        if (parameters.has(field_name)) field(parameters, unicode::to_utf8(saved), field_name);
    }
}

void PlacementOutput::drawing(const Record& row, const Record& pattern, geometry::Point shift) {
    const bool live = row.valid();
    const auto& owner = live ? row : pattern;
    const auto items = pcb_children(row, "TextLine", "pt");
    begin("Shape");
    out.integer(live ? row.integer("Type") : 0);
    out.boolean(live && row.boolean("Locked"));
    out.integer(live ? row.integer("Layer") : 0);
    for (int i = 0; i < 6; ++i) real(0.);
    text_value(items.empty() ? std::u16string{} : items.front().text("Text"), owner);
    text_value(live ? row.text("FontName") : std::u16string{}, owner);
    out.boolean(!live || row.boolean("VectorFont"));
    for (const auto name : {"FontSize", "FontScale", "FontWidth", "TextAngle", "Width"}) real(live ? row.number(name) : 0.);
    out.integer(live ? row.integer("TextShow") : 0);
    out.end();
    if (!live) return;
    check_children(row, {"Points_New", "TextLine"});
    for (const auto name : {"TextHorz", "TextVert", "TextAlign", "LineSpacing", "AllLayers", "Group", "Width"})
        if (row.has(name)) field(row, name);
    if (row.has("MarkingGenerated")) field(row, "Marking_Generated", "MarkingGenerated");
    points(row, "Points_New", "Points", "pt", shift);
    begin("TextLines");
    for (const auto& line : items) value("TextLine", line.text("Text"), line);
    out.end();
    if (row.target("Pad")) notices.add("placed-drawing-pad", "PCB ASC omits a placed drawing pad association.", row, "Geometry remains.");
    if (optional_boolean(row, "FontMono", false))
        notices.add("pattern-font-monospace", "PCB ASC omits footprint monospace settings.", row, "Font, text and geometry remain.");
    if (optional_integer(row, "ShieldGroup", -1) != -1)
        notices.add("pattern-shield-group", "PCB ASC omits drawing shield-group membership.", row, "Other drawing settings remain.");
}

void PlacementOutput::hole(const Record& row, geometry::Point shift) {
    const bool live = row.valid();
    begin("Hole");
    out.boolean(live && row.boolean("Enabled"));
    out.boolean(live && row.boolean("Locked"));
    const bool move = live && row.boolean("Enabled");
    real(live ? row.number("X") - (move ? shift.x : 0.) : 0.);
    real(live ? row.number("Y") - (move ? shift.y : 0.) : 0.);
    for (const auto name : {"Diam", "HoleDiam"}) real(live ? row.number(name) : 0.);
    out.integer(live ? row.integer("Group") : -1);
    out.end();
}

void PlacementOutput::dimensions(const Record& pattern, geometry::Point shift) {
    begin("Dimensions");
    for (const auto& row : pcb_children(pattern, "Dimensions", "Dimension")) {
        check_children(row, {});
        begin("Dimension");
        // The named ASC projection uses the same ordinal views as the editor.
        // Unlike the library-file writer, ASC can retain unavailable selectors.
        std::vector<NamedValue> positions;
        if ((shift.x != 0. || shift.y != 0.) && row.boolean("Enabled"))
            for (const auto name : {"X1", "Y1", "X2", "Y2", "XD", "YD"})
                positions.push_back({name, row.number(name) - (name[0] == 'X' ? shift.x : shift.y)});
        owned_fields(row, {"Index", "Anchor1", "Anchor2", "Attachment1", "Attachment2",
            "AttachmentContainer1", "AttachmentContainer2", "FontMono"}, {}, positions);
        if (optional_boolean(row, "FontMono", false))
            notices.add("dimension-font-monospace", "PCB ASC omits dimension monospaced-font settings.", row,
                "Font, text and geometry remain.");
        if (std::holds_alternative<UnresolvedReference>(row.get("Attachment1")) ||
                std::holds_alternative<UnresolvedReference>(row.get("Attachment2")))
            notices.add("unresolved-dimension-attachment", "Dimension attachment is unavailable.", row,
                "The saved selector and coordinates remain in the output.");
        out.end();
    }
    out.end();
}

void PlacementOutput::terminals(const Record& row) {
    begin("PadTerminals");
    for (const auto& terminal : row.children("PadTerminal")) {
        begin("PadTerminal");
        for (const auto name : {"Type", "X", "Y", "Angle", "ShapeWidth", "ShapeHeight", "ShapeCorner"})
            if (terminal.has(name)) field(terminal, name);
        points(terminal, "ShapePoints", "ShapePoints");
        out.end();
    }
    out.end();
}

void PlacementOutput::points(const Record& row, std::string_view kind, std::string_view saved, std::string_view point,
                             geometry::Point shift) {
    if (!row.child_count(kind)) return;
    begin(saved);
    for (const auto& item : pcb_children(row, kind, "pt")) {
        begin(point); real(item.number("X") - shift.x); real(item.number("Y") - shift.y); out.end();
    }
    out.end();
}

void PlacementOutput::paste(const Record& row, std::string_view kind) {
    if (!row.child_count(kind)) return;
    begin(kind);
    for (const auto& segment : pcb_children(row, kind, "pt")) {
        begin("pt");
        for (const auto field : {"X1", "Y1", "X2", "Y2"}) real(segment.number(field));
        out.end();
    }
    out.end();
}

void PlacementOutput::model(const Record& pattern, bool cached) {
    begin("Model3D");
    const auto model = pattern.child_count("Model3D") ? pattern.child("Model3D") : Record{};
    static const auto defaults = pattern_import_prototype("Model3D");
    const auto& owner = model.valid() ? model : pattern;
    const auto current = [&](const NamedValue& setting) {
        return model.valid() ? model.get(setting.name, setting.value) : setting.value;
    };
    constexpr std::string_view tuple_fields[]{"Mirror", "NoSearch", "Units"};
    for (const auto& setting : defaults.values) {
        if (std::ranges::find(tuple_fields, setting.name) != std::end(tuple_fields)) continue;
        std::string_view saved = setting.name;
        if (saved == "IPC_XOff") saved = "IPC_X";
        else if (saved == "IPC_YOff") saved = "IPC_Y";
        else if (saved == "Type") saved = "ModelType";
        if (cached && saved == "KeepPins") {
            out.begin(saved); arguments(current(setting), owner); out.end();
        } else value(saved, current(setting), owner);
    }
    begin("pt");
    for (const auto kind : {"Rotate", "Offset", "Zoom"}) {
        const auto vector = model.valid() && model.child_count(kind) ? model.child(kind) : Record{};
        const auto root = std::ranges::find(defaults.children, kind, &ChildInit::name);
        for (const auto& axis : root->record.values)
            scalar(vector.valid() ? vector.get(axis.name, axis.value) : axis.value, owner);
    }
    for (const auto name : tuple_fields) {
        const auto setting = std::ranges::find(defaults.values, name, &NamedValue::name);
        scalar(current(*setting), owner);
    }
    out.end();
    out.end();
}

void PlacementOutput::classifications(const Record& owner, std::string_view kind, std::string_view saved, std::string_view collection) {
    const auto items = pcb_children(owner, kind, "CategoryType");
    begin(collection.empty() ? kind : collection); count(items.size());
    for (const auto& item : items) {
        begin(saved);
        text_value(item.text("Type"), item); text_value(item.text("SubType"), item);
        out.integer(item.integer("TypeIndex")); out.integer(item.integer("SubTypeIndex"));
        out.end();
    }
    out.end_section();
}

void PlacementOutput::internal_connections(const Record& component, const PcbPlacementConnections& connections) {
    const auto edge = [&](const auto& pair) { begin("pt"); count(pair.first + 1); count(pair.second + 1); out.end(); };
    begin("InternalConnection_Records");
    for (const auto& pair : connections.authored_pairs) edge(pair);
    out.end();
    begin("InternalConnections");
    for (const auto& group : connections.groups) {
        begin("IntCon");
        value("ConnectAll", group.connect_all.value_or(false), component);
        begin("PadNum");
        for (const auto pad : group.members) value("pt", static_cast<std::int64_t>(pad + 1), component);
        out.end();
        begin("Line");
        for (const auto& pair : connections.ratlines(group.members)) edge(pair);
        out.end();
        out.end();
    }
    out.end();
}
} // namespace diptrace::detail::pcb_asc
