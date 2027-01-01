#include "pcb_asc_placement.hpp"
#include "pcb_cached_group.hpp"
#include "pcb_dip_encoder.hpp"

#include <diptrace/detail/numeric.hpp>

#include <limits>

namespace diptrace::detail::pcb_asc {
namespace {

std::u16string first_line(const std::vector<Record>& lines) {
    return lines.empty() ? std::u16string{} : lines.front().text("Text");
}

} // namespace

// Generated selectors are scoped to one collection in this export.
struct PlacementOutput::CacheRows {
    std::vector<Record> records;
    std::vector<std::int64_t> positions;

    template<class Keep>
    CacheRows(const Record& owner, std::string_view collection, std::string_view kind, std::int64_t offset, Keep keep) {
        auto source = pcb_children(owner, collection, kind);
        positions.reserve(source.size());
        records.reserve(source.size());
        for (auto& row : source) {
            if (keep(row)) {
                positions.push_back(static_cast<std::int64_t>(records.size()) + offset);
                records.push_back(std::move(row));
            } else positions.push_back(-1);
        }
    }
};

Record PlacementOutput::cached_component(const Record& slot) {
    const auto definitions = slot.children("Definition");
    Record footprint;
    begin("Component");
    if (!definitions.empty()) {
        auto selected = slot.target("PinDefinition");
        if (!selected) {
            const auto first = std::ranges::find_if(definitions, [](const auto& row) { return row.child_count("Pattern") != 0; });
            if (first != definitions.end()) selected = *first;
        }
        if (!selected || !selected->child_count("Pattern"))
            throw ReferenceError("PCB ASC cached component needs a primary footprint at " + slot.path());
        const auto physical = selected->child("Pattern");
        const PcbCachePadLayout pads(physical, definitions);
        if (!definitions.front().child_count("Part"))
            throw std::invalid_argument("PCB ASC cache definition needs its symbol at " + definitions.front().path());
        const auto first = definitions.front().child("Part");
        const auto datasheet = std::get<std::u16string>(first.get("Datasheet", u""));
        for (const auto& definition : definitions) {
            if (!definition.child_count("Part"))
                throw std::invalid_argument("PCB ASC cache definition needs its symbol at " + definition.path());
            const auto part = definition.child("Part");
            cached_symbol(part, physical, pads);
            if (definition != *selected && definition.child_count("Pattern"))
                notices.add("cached-secondary-patterns", "PCB ASC carries one physical footprint per cached component.", definition,
                    "The footprint used for pin assignments is saved.");
            if (part != first && part.has("Datasheet")) {
                const auto secondary = part.text("Datasheet");
                notices.add("cached-secondary-datasheet", "PCB ASC carries one datasheet per cached component.", part,
                    "The first symbol's datasheet is saved.", secondary.empty() || secondary == datasheet ? Severity::info : Severity::warning);
            }
        }
        if (*selected != definitions.front())
            notices.add("cached-footprint-position", "PCB ASC saves the shared footprint alongside the first symbol.", physical,
                "Symbol order and pin assignments are retained.", Severity::info);
        const bool net_port = definitions.size() == 1 && first.integer("PartType") == 2;
        cached_footprint(physical, first, pads, net_port);
        footprint = physical;
    }
    out.end();
    if (const auto path = std::get<std::u16string>(slot.get("Model3DFile_Variable", u"")); !path.empty())
        notices.add("empty-slot-model-path", "PCB ASC omits the model path stored outside the footprint.", slot, {});
    return footprint;
}

PlacementOutput::CacheRows PlacementOutput::cached_groups(const Record& owner,
        std::string_view collection) {
    CacheRows current(owner, collection, "pt", 0, [](const auto& row) { return row.boolean("Enabled"); });
    if (current.records.size() != current.positions.size())
        notices.add("local-group-normalization", "PCB ASC omits inactive local groups.", owner,
            "Active group geometry and membership are retained.", Severity::info);
    return current;
}

void PlacementOutput::write_cached_groups(const CacheRows& current, std::string_view collection, std::string_view kind) {
    begin(collection);
    for (std::size_t index = 0; index < current.records.size(); ++index) {
        const auto& group = current.records[index];
        begin(kind); out.boolean(true); count(index);
        real(group.number("X")); real(group.number("Y")); out.end();
    }
    out.end();
}

std::int64_t PlacementOutput::cached_group_key(const Record& row, const CacheRows& groups) {
    const auto selection = row.get("Group");
    if (const auto* group = std::get_if<Record>(&selection)) {
        const auto key = groups.positions.at(group->ordinal());
        if (key < 0) notices.add("inactive-local-group", "PCB ASC leaves the inactive local group unassigned.", row,
            "The member's own data is saved.", Severity::info);
        return key;
    }
    if (!std::holds_alternative<UnresolvedReference>(selection)) return -1;
    const auto key = row.integer("UnresolvedGroupId");
    if (key < 0 || static_cast<std::uint64_t>(key) < groups.records.size())
        throw ReferenceError("PCB ASC might bind an unavailable local group to an unrelated record at " + row.path());
    const auto collection = row.parent();
    const auto owner = collection ? collection->parent() : std::nullopt;
    if (empty_cached_symbol_group(owner && owner->kind() == "Part", groups.positions.size(), key))
        notices.add("empty-cached-symbol-group", "Retained group zero for a symbol with no groups.", row,
            "No group assignment is required.", Severity::info);
    else notices.add("unresolved-local-reference", "PCB ASC retains an unavailable local group selection.", row,
        "Assign a current group to resolve the selection.");
    return key;
}

void PlacementOutput::cached_user_fields(const Record& owner, bool symbol) {
    begin("UserFields");
    for (const auto& row : pcb_children(owner, "UserFields", "UserField")) {
        begin("UserField");
        text_value(row.text("Name"), row); text_value(row.text("Value"), row); out.integer(row.integer("Type"));
        // ASC also has a three-value form for the default marking.
        if (symbol && (row.integer("Show") || row.integer("Align") || row.integer("Horz") || row.integer("Vert")
                || row.number("X") || row.number("Y") || row.number("Angle"))) {
            for (const auto name : {"Show", "Align", "Horz", "Vert"}) out.integer(row.integer(name));
            for (const auto name : {"X", "Y", "Angle"}) real(row.number(name));
        }
        out.end();
    }
    out.end();
}

void PlacementOutput::cached_lines(const std::vector<Record>& lines) {
    begin("TextLines");
    for (const auto& line : lines) value("TextLine", line.text("Text"), line);
    out.end();
}

void PlacementOutput::cached_pad_points(const Record& row, std::string_view collection, std::string_view saved) {
    if (row.valid() && row.child_count(collection)) points(row, collection, saved);
    else {
        begin(saved);
        out.end();
    }
}

void PlacementOutput::cached_symbol(const Record& part, const Record& pattern, const PcbCachePadLayout& layout) {
    begin("Part");
    text_value(part.text("Name"), part); text_value(part.text("RefDes"), part);
    fields(part, {"Enabled", "PartType", "PartName", "ShowNumbers", "Type", "Number1", "Number2", "Width", "Height"});
    if (part.has("Value")) field(part, "Value");
    field(part, "LockProperties");
    field(part, "OriginX", "Origin_X"); field(part, "OriginY", "Origin_Y");
    const auto groups = cached_groups(part, "Groups");
    const auto pads = pattern.child_count("Pads") ? pattern.child("Pads") : Record{};
    begin("Pins");
    for (const auto& pin : pcb_children(part, "Pins", "Pin")) {
        begin("Pin"); count(pin.ordinal()); real(pin.number("X")); real(pin.number("Y"));
        fields(pin, {"Enabled", "Locked", "ModelSig", "Type", "Orientation"});
        auto number = pin.integer("Number");
        const auto selection = pin.get("Pad");
        const bool normal = part.integer("PartType") == 0 && pin.boolean("Enabled");
        if (const auto* target = std::get_if<Record>(&selection)) {
            if (!normal || !pads.valid() || target->parent() != pads)
                throw ReferenceError("PCB ASC cached pin selects a pad outside the projected footprint at " + pin.path());
            number = layout.key(number);
        } else if (normal && layout.occupied(number)) {
            notices.add("unresolved-cached-pin", "PCB ASC omits a cached pin number that would select a pad.", pin,
                "The pin remains unassigned.");
            number = -1;
        } else if (std::holds_alternative<UnresolvedReference>(selection)) {
            notices.add("unresolved-cached-pin", "PCB ASC retains an unavailable cache pin assignment.", pin,
                "Assign a current pad to resolve the selection.");
        }
        value("Number", number, pin);
        fields(pin, {"Length", "Name", "StringNumber", "ShowName", "PinNumXShift", "PinNumYShift"});
        field(pin, "PinNamexShift", "PinNameXShift");
        fields(pin, {"PinNameYShift", "ElectricType", "NameFontSize", "NameFontWidth", "NameFontScale"});
        value("Group", cached_group_key(pin, groups), pin);
        fields(pin, {"PinNameRotate", "PinNumRotate"});
        if (optional_boolean(pin, "NameFontMono", false) || optional_number(pin, "SignalDelay", 0.) != 0.)
            notices.add("cached-pin-options", "PCB ASC omits cached pin monospace and signal-delay settings.", pin,
                "Pin geometry and assignments are retained.");
        out.end();
    }
    out.end();
    begin("Shapes");
    for (const auto& shape : pcb_children(part, "Shapes", "Shape")) {
        begin("Shape"); count(shape.ordinal());
        fields(shape, {"Enabled", "Locked", "VectorFont", "FontWidth", "FontScale"});
        field(shape, "Orientation", "TextAngle");
        fields(shape, {"Type", "FontSize", "FontColor", "FontType", "FontName"});
        const auto lines = pcb_children(shape, "TextLine", "pt");
        value("Name", first_line(lines), shape);
        field(shape, "Width", "PenWidth");
        fields(shape, {"TextHorz", "TextVert", "TextAlign", "LineSpacing"});
        cached_lines(lines);
        value("Group", cached_group_key(shape, groups), shape);
        points(shape, "Points_New", "Points");
        if (shape.boolean("ShowPart") || shape.boolean("MarkingGenerated") || optional_boolean(shape, "FontMono", false))
            notices.add("cached-symbol-drawing-options", "PCB ASC omits cached symbol drawing display and monospace options.", shape,
                "Drawing geometry and text are retained.");
        out.end();
    }
    out.end();
    cached_user_fields(part, true);
    fields(part, {"ModelType", "ModelString"});
    out.begin_text_block("ModelBody", record_prefix);
    for (const auto& line : pcb_children(part, "ModelBody", "Line")) text_value(line.text("Text"), line);
    out.end();
    write_cached_groups(groups, "Groups", "Group");
    fields(part, {"SubfolderIndex", "Verification"});
    if (part.has("Manufacturer")) field(part, "Manufacturer");
    field(part, "CategoryName", "Component_CategoryName"); field(part, "CategoryIndex", "Component_CategoryIndex");
    classifications(part, "Component_CategoryTypes", "CategoryType", "CategoryTypes");
    const auto supplier = part.child_count("Suppliers") ? part.child("Suppliers") : Record{};
    const auto prefix = record_prefix;
    record_prefix = {};
    begin("Suppliers");
    bool supplied_defaults = false;
    for (const auto name : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"}) {
        if (supplier.valid() && supplier.has(name)) field(supplier, name);
        else {
            value(name, u"", part);
            supplied_defaults = true;
        }
    }
    out.end();
    record_prefix = prefix;
    if (supplied_defaults)
        notices.add("pcb-asc-cache-supplier-defaults", "PCB ASC writes blank fields for unassigned cached supplier details.",
            part, "Existing supplier assignments remain available.", Severity::info);
    if (supplier.valid()) report_supplier_omissions(notices, supplier);
    out.end();
}

void PlacementOutput::cached_pad(const Record& pad, const Record& pattern, std::size_t key, const CacheRows& groups) {
    const auto signed_key = static_cast<std::int64_t>(key);
    const bool present = pad.valid();
    const auto& owner = present ? pad : pattern;
    const auto write = [&](std::string_view name, std::string_view source = {}) {
        if (present) {
            field(pad, name, source);
            return;
        }
        // A reserved slot has the same wire fields, with the construction defaults.
        static const auto defaults = pattern_import_prototype("LibraryPad");
        const auto member = source.empty() ? name : source;
        const auto found = std::ranges::find(defaults.values, member, &NamedValue::name);
        if (found == defaults.values.end()) throw std::logic_error("missing default for PCB ASC cached pad field");
        value(name, found->value, pattern);
    };
    begin("Pad"); count(key);
    for (const auto name : {"StringNumber", "Name"}) text_value(present ? pad.text(name) : std::u16string{}, owner);
    for (const auto axis : {"X", "Y"}) real(present ? pad.number(axis) : 0.);
    value("Number", present ? signed_key : -1, owner);
    write("Locked"); write("Sided");
    if (present) terminals(pad);
    else {
        begin("PadTerminals"); out.end();
    }
    write("TopMask_State", "DisableTopMask"); write("BotMask_State", "DisableBottomMask");
    write("TopPaste_State", "DisableTopPaste"); write("BotPaste_State", "DisableBottomPaste");
    for (const auto name : {"CustomSwell_New", "CustomShrink_New", "PadMask_Percent", "PadMask_EdgeGap",
            "PadMask_SegmentGap", "PadMask_SegmentSide"}) write(name);
    paste(pad, "PadMask_TopSegments", true);
    paste(pad, "PadMask_BotSegments", true);
    write("CustomSwell", "CustomSwell_New"); write("CustomShrink", "CustomShrink_New");
    write("PadWidth", "PadWidth_New"); write("PadHeight", "PadHeight_New");
    for (const auto name : {"PadHole", "PadHoleH", "PadHoleType"}) write(name);
    value("Group", present ? cached_group_key(pad, groups) : -1, owner);
    for (const auto name : {"PadCorner", "PadShape_X", "PadShape_Y", "PadAngle", "SurfacePad"}) write(name);
    write("PadShape", "PadShape_New"); write("Standard");
    cached_pad_points(pad, "PadPoints_New", "Point");
    if (present && pad.has("Id"))
        notices.add("pad-persistent-key", "PCB ASC generates positional pad keys.", pad,
            "Current pad relationships are retained.", Severity::info);
    out.end();
}

void PlacementOutput::cached_drawing(const Record& row, const Record& pattern, const CacheRows& groups) {
    const bool active = row.valid();
    const auto lines = pcb_children(row, "TextLine", "pt");
    begin("Shape");
    out.integer(active ? row.integer("Type") : 0);
    out.boolean(active && row.boolean("Locked"));
    out.integer(active ? row.integer("Layer") : 0);
    for (int i = 0; i < 6; ++i) real(0.);
    text_value(first_line(lines), active ? row : pattern);
    text_value(active ? row.text("FontName") : std::u16string{}, active ? row : pattern);
    out.boolean(active && row.boolean("VectorFont"));
    for (const auto name : {"FontSize", "FontScale", "FontWidth"}) real(active ? row.number(name) : 0.);
    const auto actual = active ? row.number("TextAngle") : 0.;
    const auto angle = round_integral(actual);
    if (angle < std::numeric_limits<std::int32_t>::min() || angle > std::numeric_limits<std::int32_t>::max())
        throw std::invalid_argument("PCB ASC cached drawing angle is outside the integer range at " + row.path());
    out.integer(static_cast<std::int64_t>(angle));
    real(active ? row.number("Width") : 0.);
    out.integer(active ? row.integer("TextShow") : 0);
    out.end();
    if (!active) {
        // The editor writes a neutral text record for an unused drawing slot.
        value("TextHorz", std::int64_t{0}, pattern);
        value("TextVert", std::int64_t{0}, pattern);
        value("TextAlign", std::int64_t{-1}, pattern);
        value("LineSpacing", 1.2, pattern);
        begin("TextLines"); value("TextLine", std::u16string{}, pattern); out.end();
        value("AllLayers", false, pattern);
        value("Group", std::int64_t{-1}, pattern);
        return;
    }
    if (actual != angle) {
        const bool text = row.integer("Type") == 7;
        notices.add(text ? "cached-text-angle" : "cached-drawing-angle",
            "PCB ASC writes whole radians in the cached footprint drawing angle slot.", row,
            "The full angle remains in the document.", text ? Severity::warning : Severity::info);
    }
    fields(row, {"TextHorz", "TextVert", "TextAlign", "LineSpacing"});
    cached_lines(lines);
    field(row, "AllLayers");
    value("Group", cached_group_key(row, groups), row);
    points(row, "Points_New", "Point");
    if (!std::holds_alternative<Null>(row.get("Pad")) || optional_boolean(row, "FontMono", false) || optional_integer(row, "ShieldGroup", -1) != -1)
        notices.add("cached-footprint-drawing-options", "PCB ASC omits cached footprint drawing pad, shield and monospace options.", row,
            "Drawing geometry and text are retained.");
}

void PlacementOutput::cached_dimensions(const Record& pattern, const CacheRows& groups,
        const CacheRows& shapes, const CacheRows& holes, const PcbCachePadLayout& pads) {
    begin("Dimensions");
    for (const auto& row : pcb_children(pattern, "Dimensions", "Dimension")) {
        const auto endpoint = [&](std::string_view side) {
            const std::string suffix(side);
            const auto mode = row.integer("Connected" + suffix);
            if (std::holds_alternative<Record>(row.get("Attachment" + suffix))) {
                auto object = row.integer("Object" + suffix);
                auto subobject = row.integer("SubObject" + suffix);
                if (mode == 0) subobject = pads.key(subobject);
                else if (mode == 1) subobject = shapes.positions.at(static_cast<std::size_t>(subobject - 1));
                else if (mode == 2) subobject = holes.positions.at(static_cast<std::size_t>(subobject - 1));
                else if (mode == 3) object = pads.key(object);
                return std::array{mode, object, subobject, row.integer("Point" + suffix)};
            }
            if (mode >= 0) {
                if (mode > 3) {
                    notices.add("unresolved-dimension-attachment", "PCB ASC retains an unavailable cached dimension mode.", row,
                        "The selector and coordinates are saved.");
                    return std::array{mode, row.integer("Object" + suffix), row.integer("SubObject" + suffix), row.integer("Point" + suffix)};
                }
                if (row.boolean("Enabled") && row.integer("Type") == 3)
                    throw ReferenceError("PCB ASC cached radius dimension needs a resolved endpoint at " + row.path());
                notices.add("unresolved-dimension-attachment", "PCB ASC leaves an unavailable cached dimension endpoint free.", row,
                    "The coordinates are saved and the source selection remains unchanged.");
            }
            return std::array<std::int64_t, 4>{-1, 0, 0, 0};
        };
        begin("Dimension");
        owned_fields(row, {"Index", "Anchor1", "Anchor2", "Attachment1", "Attachment2", "AttachmentContainer1",
            "AttachmentContainer2", "Connected1", "Connected2", "Object1", "Object2", "SubObject1", "SubObject2",
            "Point1", "Point2", "Group", "GroupId", "UnresolvedGroupId", "FontMono"});
        for (const std::string side : {"1", "2"}) {
            const auto keys = endpoint(side);
            std::size_t index = 0;
            for (const auto key : {"Connected", "Object", "SubObject", "Point"}) value(key + side, keys[index++], row);
        }
        value("Group", cached_group_key(row, groups), row);
        if (optional_boolean(row, "FontMono", false))
            notices.add("dimension-font-monospace", "PCB ASC omits cached dimension monospace settings.", row,
                "The font, text and geometry are retained.");
        out.end();
    }
    out.end();
}

void PlacementOutput::cached_footprint(const Record& pattern, const Record& first, const PcbCachePadLayout& pads, bool net_port) {
    begin("Pattern"); text_value(pattern.text("Name"), pattern);
    field(pattern, "Type");
    value("Datasheet", first.get("Datasheet", u""), first);
    fields(pattern, {"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4",
        "Number1", "Number2", "Spacing1", "Spacing2", "VariableParameter5", "Spacing3", "LockProperties",
        "PatternOrientation", "Width", "Height", "OriginCross", "OriginCircle", "OriginCommon", "OriginCourtyard",
        "Name_Description", "Name_Unique", "RecoveryCode", "RecoveryCode_Generator", "RecoveryCode_Model"});
    field(pattern, "Manufacturer", "Pattern_Manufacturer");
    fields(pattern, {"PadCorner", "PadShape_X", "PadShape_Y", "PadWidth", "PadHeight", "PadShape", "PadHole",
        "PadHoleH", "PadHoleType", "SurfacePad"});
    terminals(pattern);
    fields(pattern, {"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State", "CustomSwell_New",
        "CustomShrink_New", "PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"});
    paste(pattern, "PadMask_TopSegments", true);
    paste(pattern, "PadMask_BotSegments", true);
    fields(pattern, {"OriginX", "OriginY"});
    cached_pad_points(pattern, "PadPoints", "PadPoints");
    if (optional_boolean(pattern, "Sided", false) || !std::get<std::u16string>(pattern.get("Value", u"")).empty()
            || !std::get<std::u16string>(pattern.get("Datasheet", u"")).empty() || !std::get<std::u16string>(pattern.get("RefDes", u"")).empty())
        notices.add("cached-pattern-metadata", "PCB ASC omits independent cached footprint metadata.", pattern,
            "The primary symbol metadata and footprint geometry are saved.");
    const auto groups = cached_groups(pattern, "Pattern_Groups");
    begin("InternalConnections");
    for (const auto& pair : pcb_children(pattern, "InternalConnections", "IntCon")) {
        if (!pair.target("Pad1") || !pair.target("Pad2"))
            throw ReferenceError("PCB ASC cached internal connection requires two current pads at " + pair.path());
        begin("IntCon"); out.integer(pads.key(pair.integer("X"))); out.integer(pads.key(pair.integer("Y"))); out.end();
    }
    out.end();
    const CacheRows shapes(pattern, "Shapes", "Shape", 1, [](const auto& row) { return row.integer("Type") > 0; });
    const CacheRows holes(pattern, "Holes", "Hole", 1, [](const auto& row) { return row.boolean("Enabled"); });
    // A symbol-only net port has empty physical tables. A padless ordinary
    // component still uses the two reserved positions in each table.
    const bool physical_tables = !net_port || !pattern.text("Name").empty() || pads.saved_size() > 2
        || !shapes.records.empty() || !holes.records.empty();
    begin("Pads");
    if (physical_tables)
        pads.visit(pattern, [&](const Record& pad, std::size_t key) { cached_pad(pad, pattern, key, groups); });
    out.end();
    const auto draw = [&](const auto& shape) { cached_drawing(shape, pattern, groups); };
    begin("Shapes");
    if (physical_tables) {
        draw(Record{});
        for (const auto& shape : shapes.records) draw(shape);
        draw(Record{});
    }
    out.end();
    const auto hole = [&](const Record& row) {
        begin("Hole"); out.boolean(row.valid()); out.boolean(row.valid() && row.boolean("Locked"));
        for (const auto name : {"X", "Y", "Diam", "HoleDiam"}) real(row.valid() ? row.number(name) : 0.);
        out.integer(row.valid() ? cached_group_key(row, groups) : -1);
        out.end();
    };
    begin("Holes");
    if (physical_tables) {
        hole(Record{});
        for (const auto& row : holes.records) hole(row);
        hole(Record{});
    }
    out.end();
    if (shapes.records.size() != shapes.positions.size() || holes.records.size() != holes.positions.size())
        notices.add("inactive-library-records", "PCB ASC omits inactive cached holes and drawings.", pattern,
            "Active geometry and its attachments are retained.", Severity::info);
    cached_dimensions(pattern, groups, shapes, holes, pads);
    cached_user_fields(pattern, false);
    write_cached_groups(groups, "Pattern_Groups", "Pattern_Group");
    model(pattern, true);
    field(pattern, "Mounting");
    field(pattern, "CategoryName", "Pattern_CategoryName"); field(pattern, "CategoryIndex", "Pattern_CategoryIndex");
    classifications(pattern, "Pattern_CategoryTypes", "CategoryType", "CategoryTypes");
    const auto names = pcb_children(pattern, "PossibleNames", "PossibleName");
    begin("PossibleNames"); count(names.size());
    for (const auto& name : names) field(name, "PossibleName", "Name");
    out.end_section();
    out.end();
}

} // namespace diptrace::detail::pcb_asc
