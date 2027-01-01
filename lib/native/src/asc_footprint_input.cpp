#include "asc_footprint_input.hpp"
#include "component_input.hpp"

#include <algorithm>
#include <array>

namespace diptrace::detail {
namespace {
FootprintModel3DFields read_footprint_model(asc::Reader& input) {
    FootprintModel3DFields model;
    std::set<std::u16string_view, std::less<>> seen;
    const auto real = [&] {
        const auto value = input.number();
        if (value.percent) throw asc::Error(input.position(), "standalone library numbers cannot be percentages");
        return value.value;
    };
    const auto vector = [&] { return FootprintModel3DFields::Vector{real(), real(), real()}; };
    while (input.next_kind() != asc::Kind::close) {
        const auto field = input.begin();
        if (!field || !seen.insert(*field).second) throw asc::Error(input.position(), "invalid 3D model field");
        if (field == u"pt") {
            model.rotation = vector();
            model.offset = vector();
            model.scale = vector();
            model.mirror = input.boolean();
            model.no_search = input.boolean();
            model.units = input.integer();
            model.ipc_offset = {real(), real()};
            model.height = real();
            model.color = input.integer();
            model.type = input.integer();
            model.keep_pins = input.boolean();
        } else if (field == u"Model3DFile") model.file = input.text();
        else if (field == u"Model3DFile_Variable") model.variable_file = input.text();
        else throw asc::Error(input.position(), "unknown 3D model field");
        input.end();
    }
    input.end();
    if (!seen.contains(u"pt")) throw asc::Error(input.position(), "missing ASC field: pt");
    return model;
}

// Derived extents, legacy pad copies and bare classification indices are
// outside the authored settings of an otherwise empty attachment.
bool customized_attachment_setting(std::u16string_view name, asc::Reader& probe) {
    constexpr std::u16string_view settings[]{
        u"Type", u"VariableParameter1", u"VariableParameter2", u"VariableParameter3",
        u"VariableParameter4", u"VariableParameter5", u"Number1", u"Number2", u"Spacing1", u"Spacing2", u"Spacing3",
        u"PatternOrientation", u"LockProperties", u"SurfacePad", u"PadHole", u"PadHoleH", u"PadHoleType",
        u"PadCorner", u"PadShape_X", u"PadShape_Y", u"OriginX", u"OriginY", u"Origin_Cross", u"Origin_Circle",
        u"Origin_Common", u"Origin_Courtyard", u"TopMask_State", u"BotMask_State", u"TopPaste_State", u"BotPaste_State",
        u"CustomSwell_New", u"CustomShrink_New", u"PadMask_Percent", u"PadMask_EdgeGap", u"PadMask_SegmentGap",
        u"PadMask_SegmentSide"
    };
    if (std::ranges::find(settings, name) == std::ranges::end(settings)) return false;
    std::string field(name.begin(), name.end());
    if (name.starts_with(u"Origin_")) field.erase(6, 1);
    const auto& blank = blank_component_footprint();
    if (const auto value = blank.get(field); std::holds_alternative<bool>(value))
        return probe.boolean() != std::get<bool>(value);
    const auto value = probe.number().value;
    return (name == u"Origin_Common" && value == 2 ? 1 : value) != blank.number(field);
}

bool populated_inactive_drawing(asc::Reader probe) {
    while (probe.next_kind() != asc::Kind::close) {
        const auto field = probe.begin();
        if (field == u"Shape") return false;
        if (field == u"Points_New") {
            while (probe.next_kind() != asc::Kind::close) {
                probe.begin(u"pt");
                const geometry::Point point{probe.number().value, probe.number().value};
                probe.end();
                if (point != geometry::Point{}) return true;
            }
            return false;
        }
        probe.discard_record_body();
    }
    return false;
}

// An unnamed attachment can still own a model, pads or other authored
// records. Probe the borrowed input before allocating an attachment.
bool occupied_attachment(asc::Reader probe) {
    const auto more = [&] { return probe.next_kind() != asc::Kind::close; };
    while (more()) {
        const auto name = probe.begin();
        if (name == u"Pads") {
            while (more()) {
                probe.begin(u"Pad");
                const auto slot = probe.integer();
                (void)probe.text();
                (void)probe.text();
                (void)probe.number();
                (void)probe.number();
                bool occupied = false;
                while (more()) {
                    if (probe.begin() == u"Number_New") occupied = probe.integer() == slot;
                    probe.discard_record_body();
                }
                probe.end();
                if (slot > 0 && occupied && more()) return true;
            }
            probe.end();
        } else if (name == u"Shapes" || name == u"Holes" || name == u"Pattern_Groups") {
            while (more()) {
                const auto row = probe.begin();
                if (name == u"Holes" && row == u"Hole") {
                    const auto enabled = probe.boolean(), locked = probe.boolean();
                    const geometry::Point position{probe.number().value, probe.number().value};
                    const auto diameter = probe.number().value, drill = probe.number().value;
                    if (has_library_hole_data(enabled, locked, position, diameter, drill)) return true;
                }
                if (name == u"Shapes" && row == u"Shape") {
                    const auto kind = probe.integer();
                    probe.discard_record_body();
                    if (kind > 0 || (kind == 0 && populated_inactive_drawing(probe))) return true;
                    continue;
                }
                if (name == u"Pattern_Groups" && row == u"pt" && probe.boolean()) return true;
                probe.discard_record_body();
            }
            probe.end();
        } else if (name == u"Model3D") {
            if (read_footprint_model(probe).configured()) return true;
        } else if (name == u"PossibleNames") {
            if (probe.count() != 0) return true;
            probe.end();
        } else if (name == u"Name_Description" || name == u"Name_Unique" || name == u"RecoveryCode"
                || name == u"Manufacturer" || name == u"Pattern_Manufacturer"
                || name == u"CategoryName" || name == u"Pattern_CategoryName") {
            if (!probe.text().empty()) return true;
            probe.end();
        } else if (name == u"RecoveryCode_Generator" || name == u"RecoveryCode_Model") {
            if (!probe.boolean()) return true;
            probe.end();
        } else if (name == u"PadWidth_New" || name == u"PadHeight_New" || name == u"PadShape_New") {
            if (probe.number().value != 0) return true;
            probe.end();
        } else {
            if ((name == u"Dimensions" || name == u"UserFields" || name == u"InternalConnections") && more()) return true;
            if (name && customized_attachment_setting(*name, probe)) return true;
            probe.discard_record_body();
        }
    }
    return false;
}
}

AscFootprintInput::AscFootprintInput(asc::Reader reader, std::shared_ptr<const Schema> schema,
                                    Prototype prototype, bool attached, const Diagnostics& diagnostics)
    : LibraryImport(std::move(schema), prototype), input(reader.with_dialect(asc::Dialect::library)),
      diagnostics_(diagnostics), attached_(attached) {}

[[noreturn]] void AscFootprintInput::error(std::string message) const { throw asc::Error(input.position(), std::move(message)); }
std::string AscFootprintInput::ascii(std::u16string_view name) {
    std::string result; result.reserve(name.size());
    for (const auto unit : name) result.push_back(static_cast<char>(unit));
    return result;
}
std::u16string_view AscFootprintInput::open(Seen* seen) {
    const auto name = input.begin();
    if (!name) error("expected another named record");
    if (seen && !seen->insert(*name).second) error("duplicate ASC field: " + ascii(*name));
    return *name;
}
bool AscFootprintInput::more() const { return input.next_kind() != asc::Kind::close; }
void AscFootprintInput::required(const Seen& seen, std::initializer_list<std::u16string_view> names) const {
    for (const auto name : names) if (!seen.contains(name)) error("missing ASC field: " + ascii(name));
}
double AscFootprintInput::real() {
    const auto value = input.number();
    if (value.percent) error("standalone library numbers cannot be percentages");
    return value.value;
}
Value AscFootprintInput::scalar(std::string_view type, std::string_view name) {
    const auto kind = definition(type, name).kind;
    switch (kind) {
    case FieldKind::boolean: return input.boolean();
    case FieldKind::integer: return input.integer();
    case FieldKind::number: return real();
    case FieldKind::text: return std::u16string(input.text());
    case FieldKind::integer_or_text:
        return input.next_kind() == asc::Kind::text ? Value{std::u16string(input.text())} : Value{input.integer()};
    default: error("ASC scalar has no current mapping: " + std::string(name));
    }
}
void AscFootprintInput::field(std::string_view type, std::optional<Node> node, std::string_view name) {
    auto value = scalar(type, name);
    if (node) update(type, *node, {{std::string(name), std::move(value)}});
}
void AscFootprintInput::put(RecordInit& record, std::string name, Value value) {
    for (auto& field : record.values) if (field.name == name) { field.value = std::move(value); return; }
    record.values.push_back({std::move(name), std::move(value)});
}
RecordInit AscFootprintInput::point_rows(bool counted) {
    const auto expected = counted ? std::optional<std::uint32_t>{input.count()} : std::nullopt;
    RecordInit result{"Points", {}, {}};
    while (more()) {
        input.begin(u"pt"); const auto x = real(), y = real(); input.end();
        result.children.push_back({"pt", {"Point", {{"X", x}, {"Y", y}}, {}}});
    }
    input.end();
    if (expected && *expected != result.children.size()) error("point count does not match rows");
    return result;
}
void AscFootprintInput::discard_points() { while (more()) { input.begin(u"pt"); (void)real(); (void)real(); input.end(); } input.end(); }
void AscFootprintInput::points(Node owner, std::string_view kind, bool counted) {
    const auto expected = counted ? std::optional<std::uint32_t>{input.count()} : std::nullopt;
    const auto collection = append("Points", owner, kind); std::size_t count = 0;
    while (more()) {
        input.begin(u"pt"); const auto x = real(), y = real(); input.end();
        (void)append("Point", collection, "pt", {{"X", x}, {"Y", y}}); ++count;
    }
    input.end();
    if (expected && *expected != count) error("point count does not match rows");
}
std::vector<ChildInit> AscFootprintInput::terminals() {
    const auto expected = input.count(); std::vector<ChildInit> result;
    while (more()) {
        input.begin(u"PadTerminal"); RecordInit terminal{"PadTerminal", {}, {}}; Seen seen;
        while (more()) {
            const auto name = open(&seen);
            if (name == u"ShapePoints") terminal.children.push_back({"ShapePoints", point_rows(true)});
            else { const auto key = ascii(name); put(terminal, key, scalar("PadTerminal", key)); input.end(); }
        }
        input.end(); required(seen, {u"ShapePoints"}); result.push_back({"PadTerminal", std::move(terminal)});
    }
    input.end();
    if (expected != result.size()) error("terminal count does not match rows");
    return result;
}
RecordInit AscFootprintInput::mask_segments() {
    const auto expected = input.count(); RecordInit result{"PasteSegments", {}, {}};
    while (more()) {
        input.begin(u"pt"); RecordInit segment{"PasteSegment", {}, {}};
        for (const auto name : {"X1", "Y1", "X2", "Y2"}) segment.values.push_back({name, real()});
        input.end(); result.children.push_back({"pt", std::move(segment)});
    }
    input.end();
    if (expected != result.children.size()) error("mask segment count does not match rows");
    return result;
}
std::vector<geometry::Point> AscFootprintInput::polygon(Node owner, std::string_view kind) {
    std::vector<geometry::Point> result;
    if (const auto list = child(owner, kind)) for (const auto point : children(*list, "pt"))
        result.push_back({number("Point", point, "X"), number("Point", point, "Y")});
    return result;
}
void AscFootprintInput::include_pad(Node node) {
    constexpr auto type = "LibraryPad";
    const auto outline = polygon(node, "PadPoints_New");
    geometry::Pad pad;
    pad.shape = integer(type, node, "PadShape_New"); pad.position = {number(type, node, "X"), number(type, node, "Y")};
    pad.width = number(type, node, "PadWidth_New"); pad.height = number(type, node, "PadHeight_New");
    pad.angle = number(type, node, "PadAngle"); pad.corner = number(type, node, "PadCorner");
    pad.surface = boolean(type, node, "SurfacePad"); pad.copper_offset = {number(type, node, "PadShape_X"), number(type, node, "PadShape_Y")};
    pad.polygon = outline; include(geometry::pad_bounds(pad));
}
void AscFootprintInput::read_pads(std::optional<Node> pattern) {
    const auto collection = pattern ? std::optional{append("LibraryPads", pattern, "Pads")} : std::nullopt;
    if (!attached_) pads.push_back(std::nullopt);
    while (more()) {
        input.begin(u"Pad"); const auto index = input.integer();
        if (index < 0 || static_cast<std::uint64_t>(index) != pads.size()) error("pad indices must be consecutive");
        RecordInit draft{"LibraryPad", {{"StringNumber", std::u16string(input.text())}, {"Name", std::u16string(input.text())}}, {}};
        put(draft, "X", real()); put(draft, "Y", real());
        std::optional<std::int64_t> active; std::int64_t group = -1;
        std::optional<RecordInit> legacy, modern; Seen seen;
        while (more()) {
            const auto name = open(&seen); const auto key = ascii(name);
            if (name == (attached_ ? u"Point" : u"Points") || name == u"PadPoints_New") {
                (name == u"PadPoints_New" ? modern : legacy) = point_rows(false);
            } else if (name == u"PadTerminalCount") {
                auto rows = terminals(); for (auto& row : rows) draft.children.push_back(std::move(row));
            } else if (name == u"PadMask_TopSegments" || name == u"PadMask_BotSegments") draft.children.push_back({key, mask_segments()});
            else {
                if (name == u"Number_New") active = input.integer();
                else if (name == u"Group") group = input.integer();
                else if (name == u"Number" || name == u"PadShape") (void)input.integer();
                else if (name == u"Inverted") (void)input.boolean();
                else if (name == u"PadWidth" || name == u"PadHeight" || name == u"CustomSwell" || name == u"CustomShrink") (void)real();
                else if (name == u"DisableTopMask" || name == u"DisableBottomMask" || name == u"DisableTopPaste" || name == u"DisableBottomPaste") {
                    (void)input.boolean(); auto state = input.integer();
                    if (more()) state = input.integer();
                    put(draft, key, state);
                } else put(draft, key, scalar("LibraryPad", key));
                input.end();
            }
        }
        input.end();
        required(seen, {u"Number_New", u"Number", u"Inverted", u"PadWidth", u"PadHeight", u"PadShape", u"CustomSwell", u"CustomShrink", attached_ ? u"Point" : u"Points", u"PadTerminalCount",
            u"DisableTopMask", u"DisableBottomMask", u"DisableTopPaste", u"DisableBottomPaste"});
        draft.children.push_back({"PadPoints_New", modern ? std::move(*modern) : std::move(*legacy)});
        for (const auto name : {"PadMask_TopSegments", "PadMask_BotSegments"})
            if (std::none_of(draft.children.begin(), draft.children.end(), [&](const auto& c) { return c.name == name; })) draft.children.push_back({name, {"PasteSegments", {}, {}}});
        if (collection && *active == index && (!attached_ || (index > 0 && more()))) {
            const auto node = append_tree(draft, *collection, "Pad"); pads.push_back(node);
            pending.push_back({node, group, -1, "LibraryPad"}); include_pad(node);
        } else pads.push_back(std::nullopt);
    }
    input.end();
    if (!attached_) pads.push_back(std::nullopt);
}
void AscFootprintInput::shape(std::optional<Node> collection, std::optional<geometry::Point> extent) {
    const auto kind = input.integer(); const auto locked = input.boolean(); const auto layer = input.integer();
    for (int i = 0; i < 6; ++i) (void)real();
    const auto old_line = std::u16string(input.text()), family = std::u16string(input.text());
    const auto vector = input.boolean(); const auto size = real(), scale = real(), width = real(), angle = real(), pen = real();
    const auto show = input.integer(); input.end();
    const bool text = kind == 7;
    std::optional<Node> node;
    if (collection && (kind > 0 || (kind == 0 && populated_inactive_drawing(input)))) {
        const std::array<NamedValue, 3> initial{{{"Type", kind}, {"Locked", locked}, {"Layer", layer}}};
        node = append(text ? "TextDrawing" : "LibraryPatternDrawing", collection, "Shape", initial);
    }
    if (node) {
        if (text) update("LibraryPatternDrawing", *node, {{"FontName", family}, {"VectorFont", vector}, {"FontSize", size}, {"FontScale", scale},
            {"FontWidth", width}, {"TextAngle", angle}, {"TextShow", show}});
        else update("LibraryPatternDrawing", *node, {{"Width", pen}});
    }
    const bool outline = kind == 8 || kind == 9;
    std::optional<asc::Reader> normalized_outline;
    std::optional<RecordInit> outline_points;
    Seen seen; std::int64_t group = -1;
    while (more()) {
        auto lookahead = input;
        const auto next = lookahead.begin();
        if (next == u"Shape") break;
        const auto name = open(&seen); const auto key = ascii(name);
        if (name == (attached_ ? u"Point" : u"Points")) {
            if (node && outline) normalized_outline = input;
            discard_points();
        } else if (name == u"Points_New") {
            if (!node) discard_points();
            else if (outline) {
                normalized_outline.reset();
                outline_points = point_rows(false);
            } else points(*node, "Points_New");
        }
        else if (name == u"TextLines") {
            const auto count = input.count(); const auto lines = node ? std::optional<Node>{append("TextLines", *node, "TextLine")} : std::nullopt;
            for (std::uint32_t i = 0; i < count; ++i) {
                input.begin(u"pt"); auto value = std::u16string(input.text()); input.end();
                if (lines && (text || count != 1 || !value.empty())) (void)append("TextLine", *lines, "pt", {{"Text", std::move(value)}});
            }
            input.end();
        } else {
            if (name == u"Group") group = input.integer();
            else {
                const auto value = scalar("LibraryPatternDrawing", key);
                const bool text_field = name == u"FontMono" || name == u"TextHorz" || name == u"TextVert" || name == u"TextAlign" || name == u"LineSpacing" || name == u"TextAngle";
                if (node && (name == u"AllLayers" || name == u"Layer" || (name == u"Width" && !text) || (text_field && text))) update("LibraryPatternDrawing", *node, {{key, value}});
                else if (!(text_field || name == u"Width" || name == u"AllLayers" || name == u"Layer")) error("unimplemented ASC drawing field: " + key);
            }
            input.end();
        }
    }
    shapes.push_back(kind > 0 ? node : std::nullopt);
    if (node) {
        // The older outline is relative to the stored footprint size.
        if (normalized_outline) {
            auto next = input;
            input = std::move(*normalized_outline);
            outline_points = point_rows(false);
            input = std::move(next);
            if (!outline_points->children.empty() && !extent) error("normalized outline requires a footprint width and height");
            for (auto& vertex : outline_points->children) {
                auto& coordinates = vertex.record.values;
                std::get<double>(coordinates[0].value) *= extent->x;
                std::get<double>(coordinates[1].value) *= extent->y;
            }
        }
        if (outline_points) (void)append_tree(*outline_points, *node, "Points_New");
        else if (!seen.contains(u"Points_New")) (void)append("Points", *node, "Points_New");
        if (!seen.contains(u"TextLines")) {
            const auto lines = append("TextLines", *node, "TextLine");
            if (text || !old_line.empty()) (void)append("TextLine", lines, "pt", {{"Text", old_line}});
        }
        pending.push_back({*node, group, -1, "LibraryPatternDrawing"});
        if (kind > 0 && !text) include(geometry::drawing_bounds(kind, polygon(*node, "Points_New")));
    }
}
void AscFootprintInput::read_shapes(std::optional<Node> pattern, std::optional<geometry::Point> extent) {
    const auto collection = pattern ? std::optional{append("LibraryPatternDrawings", pattern, "Shapes")} : std::nullopt;
    while (more()) { input.begin(u"Shape"); shape(collection, extent); }
    input.end();
}
void AscFootprintInput::read_holes(std::optional<Node> pattern) {
    const auto collection = pattern ? std::optional{append("LibraryHoles", pattern, "Holes")} : std::nullopt;
    while (more()) {
        input.begin(u"Hole"); const auto enabled = input.boolean(), locked = input.boolean();
        const auto x = real(), y = real(), diameter = real(), drill = real(); const auto group = input.integer(); input.end();
        std::optional<Node> node;
        if (collection && has_library_hole_data(enabled, locked, {x, y}, diameter, drill)) {
            node = append("LibraryHole", collection, "Hole", {{"Enabled", enabled}, {"Locked", locked}, {"X", x}, {"Y", y}, {"Diam", diameter}, {"HoleDiam", drill}});
            pending.push_back({*node, group, -1, "LibraryHole"});
            if (enabled) include(geometry::hole_bounds({x, y}, diameter));
        }
        holes.push_back(enabled ? node : std::nullopt);
    }
    input.end();
}
void AscFootprintInput::read_dimensions(std::optional<Node> pattern) {
    const auto collection = pattern ? std::optional{append("LibraryDimensions", pattern, "Dimensions")} : std::nullopt;
    while (more()) {
        input.begin(u"Dimension"); RecordInit draft{"LibraryDimension", {}, {}}; Seen seen;
        Endpoint first, second; std::int64_t group = -1;
        while (more()) {
            const auto name = open(&seen); const auto key = ascii(name);
            if (name == u"Group") group = input.integer();
            else if (key.size() > 1 && (key.back() == '1' || key.back() == '2') &&
                     (key.starts_with("Connected") || key.starts_with("Object") || key.starts_with("SubObject") || key.starts_with("Point"))) {
                auto& endpoint = key.back() == '1' ? first : second; const auto field = key.substr(0, key.size() - 1); const auto value = input.integer();
                if (field == "Connected") endpoint.mode = value; else if (field == "Object") endpoint.object = value;
                else if (field == "SubObject") endpoint.subobject = value; else if (field == "Point") endpoint.point = value; else error("unknown dimension selection field");
            } else put(draft, key, scalar("LibraryDimension", key));
            input.end();
        }
        input.end(); required(seen, {u"Enabled"});
        if (collection) {
            const auto node = append_tree(draft, *collection, "Dimension"); dimensions.push_back(node);
            pending.push_back({node, group, -1, "LibraryDimension"}); endpoints.push_back({node, first, second});
        }
    }
    input.end();
}
void AscFootprintInput::read_groups(std::optional<Node> pattern) {
    const auto collection = pattern ? std::optional{append("PatternLocalGroups", pattern, "Pattern_Groups")} : std::nullopt;
    while (more()) {
        input.begin(u"pt"); const auto enabled = input.boolean(); const auto key = input.integer();
        const geometry::Point position{real(), real()};
        input.end();
        if (collection) {
            const auto group = append("PatternLocalGroup", collection, "pt", {{"Enabled", enabled}});
            index_library_group(groups, key, group);
            group_positions.push_back({group, position.x, position.y});
        }
    }
    input.end();
}
void AscFootprintInput::layers(bool symbol) {
    while (more()) {
        input.begin(u"Layer"); Seen seen;
        while (more()) {
            const auto name = open(&seen);
            if (name == u"Enabled") { (void)input.boolean(); input.end(); }
            else if (name == u"Number") { (void)input.integer(); input.end(); }
            else if (name == u"Shapes" || (symbol ? name == u"Pins" : (name == u"Pads" || name == u"Holes"))) {
                while (more()) { input.begin(u"pt"); (void)input.integer(); input.end(); } input.end();
            } else error("unknown generated layer field");
        }
        input.end(); required(seen, {u"Enabled", u"Number"});
    }
    input.end();
}
void AscFootprintInput::users(std::optional<Node> owner, bool keep_empty) {
    const auto collection = owner && (keep_empty || more())
        ? std::optional{append("UserFields", owner, "UserFields")} : std::nullopt;
    while (more()) {
        input.begin(u"UserField"); auto name = std::u16string(input.text()), value = std::u16string(input.text()); const auto type = input.integer(); input.end();
        if (collection) (void)append("UserField", collection, "UserField", {{"Name", std::move(name)}, {"Value", std::move(value)}, {"Type", type}});
    }
    input.end();
}
void AscFootprintInput::classifications(std::optional<Node> owner, std::string_view kind, Category* category) {
    const auto collection = owner ? std::optional{append(category ? "LibraryClassifications" : "Classifications", owner, kind)} : std::nullopt;
    const auto count = input.count();
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto tag = open(); if (tag != u"CategoryTypeType" && tag != u"CategoryType") error("expected a classification row");
        auto type = std::u16string(input.text()), subtype = std::u16string(input.text());
        const auto type_key = input.integer(), subtype_key = input.integer(); input.end();
        if (!collection) continue;
        if (category) category->rows.push_back({append("LibraryClassification", collection, "CategoryType"),
            {std::move(type), std::move(subtype), type_key, subtype_key}});
        else (void)append("CategoryType", collection, "CategoryType",
            {{"Type", std::move(type)}, {"SubType", std::move(subtype)}, {"TypeIndex", type_key}, {"SubTypeIndex", subtype_key}});
    }
    input.end();
}
void AscFootprintInput::possible_names(std::optional<Node> pattern) {
    const auto collection = pattern ? std::optional{append("PossibleNames", pattern, "PossibleNames")} : std::nullopt;
    const auto count = input.count();
    for (std::uint32_t i = 0; i < count; ++i) {
        input.begin(u"PossibleName");
        auto name = std::u16string(input.text());
        input.end();
        if (collection) (void)append("PossibleName", collection, "PossibleName", {{"Name", std::move(name)}});
    }
    input.end();
}
void AscFootprintInput::suppliers(std::optional<Node> owner, bool retain_empty) {
    std::vector<NamedValue> supplier_values; Seen seen; bool any = false;
    while (more()) {
        const auto name = open(&seen);
        if (name != u"PartNumber" && name != u"Manufacturer" && name != u"Pattern" && name != u"Supplier" && name != u"Currency") error("unknown ASC supplier field");
        auto value = std::u16string(input.text()); input.end(); any |= !value.empty(); supplier_values.push_back({ascii(name), std::move(value)});
    }
    input.end(); if (owner && (any || retain_empty)) (void)append("Suppliers", owner, "Suppliers", supplier_values);
}

void AscFootprintInput::resolve_category(Category& request, std::optional<Node> catalogue, std::string_view type) {
    const auto category = select_catalogue_entry(*this, request.owner, "Category", catalogue, "Category", request.key, std::move(request.name), type);
    for (auto& [node, keys] : request.rows) {
        const auto selected = select_catalogue_entry(*this, node, "TypeDefinition", category, "Type", keys.type_key, std::move(keys.type));
        (void)select_catalogue_entry(*this, node, "SubTypeDefinition", selected, "Subtype", keys.subtype_key, std::move(keys.subtype));
    }
}

std::optional<AscFootprintInput::Category> AscFootprintInput::footprint(Node parent) {
    LocalFootprint::clear();
    groups.clear();
    endpoints.clear();
    auto pattern_name = std::u16string(input.text());
    std::optional<Node> p;
    std::optional<Category> category;
    if (!attached_) {
        auto refdes = std::u16string(input.text());
        p = append("Pattern", parent, "Pattern", {{"Name", std::move(pattern_name)}});
        if (!refdes.empty()) update("Pattern", *p, {{"RefDes", std::move(refdes)}});
        category.emplace(Category{*p, {}, -1, {}});
    } else if (!pattern_name.empty() || occupied_attachment(input)) {
        p = append("Pattern", parent, "Pattern", {{"Name", std::move(pattern_name)}});
    }

    Seen seen;
    std::optional<RecordInit> old_points, new_points;
    geometry::Point saved_extent{};
    struct Pair { Node node; std::int64_t first, second; };
    std::vector<Pair> pairs;
    while (more()) {
        const auto name = open(&seen);
        const auto key = ascii(name);
        if (name == u"Pads") read_pads(p);
        else if (name == u"Shapes") read_shapes(p, seen.contains(u"Width") && seen.contains(u"Height")
            ? std::optional{saved_extent} : std::nullopt);
        else if (name == u"Holes") read_holes(p);
        else if (name == u"Dimensions") read_dimensions(p);
        else if (name == u"Pattern_Groups") read_groups(p);
        else if (name == u"Layers") layers();
        else if (name == u"UserFields") users(p);
        else if (name == u"Model3D") {
            const auto model = read_footprint_model(input);
            if (p) append_footprint_model(*this, *p, model);
        }
        else if (name == u"CategoryTypes") classifications(p, "Pattern_CategoryTypes", category ? &*category : nullptr);
        else if (name == u"PossibleNames") possible_names(p);
        else if (name == u"Suppliers" && !attached_) suppliers(p);
        else if (name == u"InternalConnections" && attached_) {
            const auto collection = p ? std::optional{append("InternalConnections", p, "InternalConnections")} : std::nullopt;
            while (more()) {
                input.begin(u"IntCon");
                const auto x = input.integer(), y = input.integer();
                input.end();
                if (collection) pairs.push_back({append("PatternInternalConnection", collection, "IntCon"), x, y});
            }
            input.end();
        } else if (name == u"PadTerminalCount") {
            const auto rows = terminals();
            if (p) for (const auto& row : rows) (void)append_tree(row.record, *p, row.name);
        } else if (name == u"PadPoints" || name == u"PadPoints_New") {
            (name == u"PadPoints" ? old_points : new_points) = point_rows(false);
        } else if (name == u"PadMask_TopSegments" || name == u"PadMask_BotSegments") {
            const auto rows = mask_segments();
            if (p) (void)append_tree(rows, *p, key);
        } else {
            if (name == u"Width") saved_extent.x = real();
            else if (name == u"Height") saved_extent.y = real();
            else if (name == u"PadWidth" || name == u"PadHeight") (void)real();
            else if (name == u"PadShape") (void)input.integer();
            else if (name == u"PadAngle") { if (real() != 0) error("nonzero ASC default-pad angle has no current mapping"); }
            else if (name == u"PadShape_New") field("Pattern", p, "PadShape");
            else if (name == u"PadWidth_New") field("Pattern", p, "PadWidth");
            else if (name == u"PadHeight_New") field("Pattern", p, "PadHeight");
            else if (name == u"Manufacturer") field("Pattern", p, "Pattern_Manufacturer");
            else if (name == u"CategoryName") {
                if (category) category->name = input.text();
                else field("Pattern", p, "Pattern_CategoryName");
            } else if (name == u"CategoryIndex") {
                if (category) category->key = input.integer();
                else field("Pattern", p, "Pattern_CategoryIndex");
            } else if (name == u"Datasheet" && !attached_) {
                auto value = std::u16string(input.text());
                if (!value.empty()) update("Pattern", *p, {{"Datasheet", std::move(value)}});
            } else if (name == u"Verification" && !attached_) {
                Tuple flags;
                for (int i = 0; i < 4; ++i) flags.emplace_back(input.boolean());
                update("Pattern", *p, {{"Verification", std::move(flags)}});
            } else if (attached_ && (name == u"Origin_Cross" || name == u"Origin_Circle"
                    || name == u"Origin_Common" || name == u"Origin_Courtyard")) {
                field("Pattern", p, "Origin" + key.substr(7));
            } else field("Pattern", p, key);
            input.end();
        }
    }
    input.end();
    required(seen, {u"Pads", u"Shapes", u"Holes", u"Dimensions", u"Pattern_Groups", u"Layers", u"UserFields", u"Model3D", u"CategoryTypes",
        u"CategoryName", u"CategoryIndex", u"PadShape", u"PadWidth", u"PadHeight", u"PadShape_New", u"PadWidth_New",
        u"PadHeight_New", u"PadAngle", u"PadTerminalCount"});
    if (attached_) required(seen, {u"Origin_Cross", u"Origin_Circle", u"Origin_Common", u"Origin_Courtyard"});
    else required(seen, {u"Verification"});
    if (!p) return {};

    const RecordInit no_points{"Points", {}, {}};
    (void)append_tree(new_points ? *new_points : old_points ? *old_points : no_points, *p, "PadPoints");
    for (const auto tag : {"PadMask_TopSegments", "PadMask_BotSegments"}) if (!child(*p, tag)) (void)append("PasteSegments", p, tag);
    if (!child(*p, "PossibleNames")) (void)append("PossibleNames", p, "PossibleNames");
    if (!child(*p, "InternalConnections")) (void)append("InternalConnections", p, "InternalConnections");
    if (integer("Pattern", *p, "OriginCommon") == 2) update("Pattern", *p, {{"OriginCommon", std::int64_t{1}}});
    bind_local_footprint(*this, *this, groups, diagnostics_, "asc");
    for (const auto& endpoint : endpoints) {
        bind_library_endpoint(*this, endpoint.node, endpoint.first, "1", *this, "LibraryDimension", "LibraryPatternDrawing");
        bind_library_endpoint(*this, endpoint.node, endpoint.second, "2", *this, "LibraryDimension", "LibraryPatternDrawing");
    }
    for (const auto& pair : pairs) {
        for (const auto& [role, key] : {std::pair{"Pad1", pair.first}, std::pair{"Pad2", pair.second}}) {
            if (key < 0) continue;
            if (static_cast<std::uint64_t>(key) < pads.size() && pads[static_cast<std::size_t>(key)])
                resolve(pair.node, role, *pads[static_cast<std::size_t>(key)]);
            else update("PatternInternalConnection", pair.node, {{role, UnresolvedReference{{{"Index", key}}}}});
        }
    }
    center_library_footprint(*this, *p, *this);
    if (attached_ && is_unallocated_component_footprint(*this, *p, saved_extent))
        unallocated_footprints.push_back(*p);
    return category;
}

} // namespace diptrace::detail
