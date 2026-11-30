#include "asc_footprint_input.hpp"

#include <algorithm>
#include <array>

namespace diptrace::detail {
namespace {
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
        } else if (name == u"Shapes" || name == u"Holes") {
            while (more()) {
                const auto row = probe.begin();
                if ((name == u"Shapes" && row == u"Shape" && probe.integer() > 0)
                    || (name == u"Holes" && row == u"Hole" && probe.boolean())) return true;
                probe.discard_record_body();
            }
            probe.end();
        } else if (name == u"Model3D") {
            while (more()) {
                if (probe.begin() == u"Model3DFile" && !probe.text().empty()) return true;
                probe.discard_record_body();
            }
            probe.end();
        } else {
            if ((name == u"Dimensions" || name == u"UserFields" || name == u"InternalConnections") && more()) return true;
            probe.discard_record_body();
        }
    }
    return false;
}
}

AscFootprintInput::AscFootprintInput(asc::Reader reader, std::shared_ptr<const Schema> schema,
                                    Prototype prototype, bool attached)
    : LibraryImport(std::move(schema), prototype), input(reader.with_dialect(asc::Dialect::library)), attached_(attached) {}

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
            pending.push_back({node, group, -1}); include_pad(node);
        } else pads.push_back(std::nullopt);
    }
    input.end();
    if (!attached_) pads.push_back(std::nullopt);
}
void AscFootprintInput::shape(std::optional<Node> collection) {
    const auto kind = input.integer(); const auto locked = input.boolean(); const auto layer = input.integer();
    for (int i = 0; i < 6; ++i) (void)real();
    const auto old_line = std::u16string(input.text()), family = std::u16string(input.text());
    const auto vector = input.boolean(); const auto size = real(), scale = real(), width = real(), angle = real(), pen = real();
    const auto show = input.integer(); input.end();
    const bool text = kind == 7;
    std::optional<Node> node;
    if (collection && kind > 0) {
        const std::array<NamedValue, 3> initial{{{"Type", kind}, {"Locked", locked}, {"Layer", layer}}};
        node = append(text ? "TextDrawing" : "LibraryPatternDrawing", collection, "Shape", initial);
    }
    if (node) {
        if (text) update("LibraryPatternDrawing", *node, {{"FontName", family}, {"VectorFont", vector}, {"FontSize", size}, {"FontScale", scale},
            {"FontWidth", width}, {"TextAngle", angle}, {"TextShow", show}});
        else update("LibraryPatternDrawing", *node, {{"Width", pen}});
    }
    Seen seen; std::int64_t group = -1;
    while (more()) {
        auto lookahead = input;
        const auto next = lookahead.begin();
        if (next == u"Shape") break;
        const auto name = open(&seen); const auto key = ascii(name);
        if (name == (attached_ ? u"Point" : u"Points")) discard_points();
        else if (name == u"Points_New") { if (node) points(*node, "Points_New"); else discard_points(); }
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
    shapes.push_back(node);
    if (node) {
        if (!seen.contains(u"Points_New")) (void)append("Points", *node, "Points_New");
        if (!seen.contains(u"TextLines")) {
            const auto lines = append("TextLines", *node, "TextLine");
            if (text || !old_line.empty()) (void)append("TextLine", lines, "pt", {{"Text", old_line}});
        }
        pending.push_back({*node, group, -1});
        if (!text) include(geometry::drawing_bounds(kind, polygon(*node, "Points_New")));
    }
}
void AscFootprintInput::read_shapes(std::optional<Node> pattern) {
    const auto collection = pattern ? std::optional{append("LibraryPatternDrawings", pattern, "Shapes")} : std::nullopt;
    while (more()) { input.begin(u"Shape"); shape(collection); }
    input.end();
}
void AscFootprintInput::read_holes(std::optional<Node> pattern) {
    const auto collection = pattern ? std::optional{append("LibraryHoles", pattern, "Holes")} : std::nullopt;
    while (more()) {
        input.begin(u"Hole"); const auto enabled = input.boolean(), locked = input.boolean();
        const auto x = real(), y = real(), diameter = real(), drill = real(); const auto group = input.integer(); input.end();
        std::optional<Node> node;
        if (collection && enabled) {
            node = append("LibraryHole", collection, "Hole", {{"Enabled", true}, {"Locked", locked}, {"X", x}, {"Y", y}, {"Diam", diameter}, {"HoleDiam", drill}});
            pending.push_back({*node, group, -1}); include(geometry::hole_bounds({x, y}, diameter));
        }
        holes.push_back(node);
    }
    input.end();
}
void AscFootprintInput::read_dimensions(std::optional<Node> pattern) {
    const auto collection = pattern ? std::optional{append("LibraryDimensions", pattern, "Dimensions")} : std::nullopt;
    while (more()) {
        input.begin(u"Dimension"); RecordInit draft{"LibraryDimension", {}, {}}; Seen seen;
        Endpoint first, second; bool enabled = true; std::int64_t group = -1;
        while (more()) {
            const auto name = open(&seen); const auto key = ascii(name);
            if (name == u"Group") group = input.integer();
            else if (key.size() > 1 && (key.back() == '1' || key.back() == '2') &&
                     (key.starts_with("Connected") || key.starts_with("Object") || key.starts_with("SubObject") || key.starts_with("Point"))) {
                auto& endpoint = key.back() == '1' ? first : second; const auto field = key.substr(0, key.size() - 1); const auto value = input.integer();
                if (field == "Connected") endpoint.mode = value; else if (field == "Object") endpoint.object = value;
                else if (field == "SubObject") endpoint.subobject = value; else if (field == "Point") endpoint.point = value; else error("unknown dimension selection field");
            } else {
                auto value = scalar("LibraryDimension", key);
                if (name == u"Enabled") enabled = std::get<bool>(value);
                put(draft, key, std::move(value));
            }
            input.end();
        }
        input.end(); required(seen, {u"Enabled"});
        if (collection && enabled) {
            const auto node = append_tree(draft, *collection, "Dimension"); dimensions.push_back(node);
            pending.push_back({node, group, -1}); endpoints.push_back({node, first, second});
        }
    }
    input.end();
}
void AscFootprintInput::read_groups(std::optional<Node> pattern) {
    const auto collection = pattern ? std::optional{append("PatternLocalGroups", pattern, "Pattern_Groups")} : std::nullopt;
    while (more()) {
        input.begin(u"pt"); const auto enabled = input.boolean(); (void)input.integer(); (void)real(); (void)real(); input.end();
        if (collection) groups.push_back(append("PatternLocalGroup", collection, "pt", {{"Enabled", enabled}}));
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
void AscFootprintInput::users(std::optional<Node> owner) {
    const auto collection = owner ? std::optional{append("UserFields", owner, "UserFields")} : std::nullopt;
    while (more()) {
        input.begin(u"UserField"); auto name = std::u16string(input.text()), value = std::u16string(input.text()); const auto type = input.integer(); input.end();
        if (collection) (void)append("UserField", collection, "UserField", {{"Name", std::move(name)}, {"Value", std::move(value)}, {"Type", type}});
    }
    input.end();
}
void AscFootprintInput::model(std::optional<Node> pattern) {
    const auto node = pattern ? std::optional{append("Model3D", pattern, "Model3D")} : std::nullopt;
    Seen seen;
    while (more()) {
        const auto name = open(&seen);
        if (name == u"pt") {
            for (const auto& [tag, type] : {std::pair{"Rotate", "ModelRotate"}, {"Offset", "ModelOffset"}, {"Zoom", "ModelZoom"}}) {
                const auto vector = node ? std::optional{append(type, node, tag)} : std::nullopt;
                for (const auto axis : {"X", "Y", "Z"}) field(type, vector, axis);
            }
            for (const auto field_name : {"Mirror", "NoSearch", "Units", "IPC_XOff", "IPC_YOff", "AutoHeight", "AutoColor", "Type", "KeepPins"}) field("Model3D", node, field_name);
        } else if (name == u"Model3DFile" || name == u"Model3DFile_Variable") field("Model3D", node, ascii(name));
        else error("unknown 3D model field");
        input.end();
    }
    input.end(); required(seen, {u"pt"});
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
        p = append("Pattern", parent, "Pattern", {{"Name", std::move(pattern_name)}, {"RefDes", std::move(refdes)}});
        category.emplace(Category{*p, {}, -1, {}});
    } else if (!pattern_name.empty() || occupied_attachment(input)) {
        p = append("Pattern", parent, "Pattern", {{"Name", std::move(pattern_name)}});
    }

    Seen seen;
    std::optional<RecordInit> old_points, new_points;
    struct Pair { Node node; std::int64_t first, second; };
    std::vector<Pair> pairs;
    while (more()) {
        const auto name = open(&seen);
        const auto key = ascii(name);
        if (name == u"Pads") read_pads(p);
        else if (name == u"Shapes") read_shapes(p);
        else if (name == u"Holes") read_holes(p);
        else if (name == u"Dimensions") read_dimensions(p);
        else if (name == u"Pattern_Groups") read_groups(p);
        else if (name == u"Layers") layers();
        else if (name == u"UserFields") users(p);
        else if (name == u"Model3D") model(p);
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
            if (name == u"Width" || name == u"Height" || name == u"PadWidth" || name == u"PadHeight") (void)real();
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
    bind_local_footprint(*this, *this, groups);
    for (const auto& endpoint : endpoints) {
        bind_library_endpoint(*this, endpoint.node, endpoint.first, "1", *this);
        bind_library_endpoint(*this, endpoint.node, endpoint.second, "2", *this);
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
    return category;
}

} // namespace diptrace::detail
