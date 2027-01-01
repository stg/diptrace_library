#include "schematic_asc_input.hpp"
#include "schematic_schema.hpp"
#include "schematic_symbol_import.hpp"

#include <algorithm>
#include <array>

namespace diptrace::detail::schematic_asc {
namespace {
using asc::Kind;

struct PadDefaults {
    std::array<std::int64_t, 4> masks{};
    double swell = -1000., shrink = -1000.;
    bool operator==(const PadDefaults&) const = default;
};

constexpr std::array<std::u16string_view, 4> pattern_masks{
    u"TopMask_State", u"BotMask_State", u"TopPaste_State", u"BotPaste_State"};

PadDefaults pad_defaults(Fields& fields, const Reader& owner) {
    PadDefaults defaults;
    std::size_t index = 0;
    for (auto name : pattern_masks) {
        auto field = require(fields, name, owner);
        defaults.masks[index++] = field.integer();
        field.end();
    }
    auto swell = require(fields, u"CustomSwell_New", owner), shrink = require(fields, u"CustomShrink_New", owner);
    defaults.swell = number(swell);
    defaults.shrink = number(shrink);
    swell.end();
    shrink.end();
    return defaults;
}

Fields cached_pad_fields(Reader& input, PadDefaults& defaults) {
    Fields fields, shared;
    while (input.next_kind() == Kind::open) {
        const auto name = *input.begin();
        if (name == u"Number") {
            (void)input.integer();
            input.end();
            continue;
        }
        if (name == u"CustomSwell_New" || name == u"CustomShrink_New") {
            // The last occurrence belongs to the footprint. An earlier
            // occurrence belongs to the individual pad.
            auto earlier = shared.extract(name);
            if (!earlier.empty() && !fields.insert(std::move(earlier)).inserted)
                throw asc::Error(input.position(), "duplicate schematic ASC pad field");
            shared.emplace(name, input);
        } else if (auto& owner = std::ranges::find(pattern_masks, name) == pattern_masks.end() ? fields : shared;
                   !owner.emplace(name, input).second) {
            throw asc::Error(input.position(), "duplicate schematic ASC pad field");
        }
        input.discard_record_body();
    }
    defaults = pad_defaults(shared, input);
    rename_field(fields, u"Point", u"Points");
    return fields;
}
}

void bind_local_group(LibraryImport& rows, Node record, std::string_view type,
                      std::span<const Node> groups, std::int64_t key, bool interior) {
    if (!interior || key < 0) {
        if (key != -1) rows.update(type, record, {{"GroupRef", key}});
    } else if (static_cast<std::uint64_t>(key) < groups.size()) {
        rows.resolve(record, "GroupRef", groups[static_cast<std::size_t>(key)]);
    } else {
        rows.update(type, record, {{"GroupRef", unresolved(key)}});
    }
}

Node Input::footprint(Reader input, Node owner, bool cached) {
    auto values = positional(input, "Pattern", {"Name"});
    auto fields = index_fields(input);
    input.end();
    auto connections = require(fields, u"InternalConnections", input);
    auto users = require(fields, u"UserFields", input);
    auto groups = require(fields, u"Pattern_Groups", input);
    auto pads = require(fields, u"Pads", input), shapes = require(fields, u"Shapes", input);
    auto holes = require(fields, u"Holes", input), dimensions = require(fields, u"Dimensions", input);
    auto model = require(fields, u"Model3D", input);
    auto terminals = require(fields, u"PadTerminalCount", input);
    auto top = take(fields, u"PadMask_TopSegments"), bottom = take(fields, u"PadMask_BotSegments");
    auto points = take(fields, u"PadPoints");
    if (cached) {
        rename_field(fields, u"CategoryName", u"Pattern_CategoryName");
        rename_field(fields, u"CategoryIndex", u"Pattern_CategoryIndex");
        rename_field(fields, u"CategoryTypes", u"Pattern_CategoryTypes");
    }
    auto categories = require(fields, u"Pattern_CategoryTypes", input), names = require(fields, u"PossibleNames", input);
    if (auto datasheet = take(fields, u"Datasheet")) {
        auto value = datasheet->text();
        datasheet->end();
        if (!value.empty()) values.push_back({"Datasheet", std::move(value)});
    }
    named("Pattern", std::move(fields), values);
    const auto pattern = rows_.append("Pattern", owner, "Pattern", values);

    const auto entries = rows_.append("InternalConnections", pattern, "InternalConnections");
    while (connections.next_kind() == Kind::open) {
        connections.begin(u"IntCon");
        const auto first = connections.integer(), second = connections.integer();
        connections.end();
        (void)rows_.append("InternalConnection", entries, "IntCon", {{"Pad1", first}, {"Pad2", second}});
    }
    connections.end();
    const auto user_fields = rows_.append("UserFields", pattern, "UserFields");
    while (users.next_kind() == Kind::open) {
        users.begin(u"UserField");
        const auto fields = positional(users, "UserField", {"Name", "Value", "Type"});
        users.end();
        (void)rows_.append("UserField", user_fields, "UserField", fields);
    }
    users.end();
    const auto local = local_groups(groups, pattern, "Pattern_Groups");

    footprint_points(pattern, "PadPoints", points);
    footprint_terminals(terminals, pattern);
    paste_segments(pattern, "PadMask_TopSegments", top);
    paste_segments(pattern, "PadMask_BotSegments", bottom);
    LocalFootprint slots;
    footprint_pads(pads, pattern, slots, local, cached);
    bind_schematic_internal_pads(rows_, pattern);
    footprint_drawings(shapes, pattern, slots, local);
    footprint_holes(holes, pattern, slots, local);
    footprint_dimensions(dimensions, pattern, slots, local);
    footprint_model(model, pattern);
    category_rows(categories, pattern, "Pattern_CategoryTypes", u"Pattern_Type");
    const auto possible = rows_.append("PossibleNames", pattern, "PossibleNames");
    for (auto count = names.count(); count; --count) {
        names.begin(u"PossibleName");
        const auto name = names.text();
        names.end();
        (void)rows_.append("PossibleName", possible, "PossibleName", {{"Name", name}});
    }
    names.end();
    return pattern;
}

std::vector<Node> Input::local_groups(Reader input, Node owner, std::string_view kind) {
    const auto collection = rows_.append("LocalGroups", owner, kind);
    std::vector<Node> groups;
    while (input.next_kind() == Kind::open) {
        input.begin(u"pt");
        const auto fields = positional(input, "LocalGroup", {"Enabled", "Id", "X", "Y"});
        input.end();
        groups.push_back(rows_.append("LocalGroup", collection, "pt", fields));
    }
    input.end();
    return groups;
}

void Input::footprint_points(Node owner, std::string_view kind, std::optional<Reader> input, bool counted) {
    std::optional<Node> collection;
    if (kind != "PadPoints_New") collection = rows_.append("Points", owner, kind);
    if (!input) return;
    const auto expected = counted ? std::optional{input->count()} : std::nullopt;
    std::size_t count = 0;
    while (input->next_kind() == Kind::open) {
        input->begin(u"pt");
        const auto x = number(*input), y = number(*input);
        input->end();
        if (!collection) collection = rows_.append("Points", owner, kind);
        (void)rows_.append("Point", *collection, "pt", {{"X", x}, {"Y", y}});
        ++count;
    }
    input->end();
    if (expected && *expected != count) throw asc::Error(input->position(), "ASC footprint point count mismatch");
}

void Input::footprint_terminals(Reader input, Node owner) {
    for (auto count = input.count(); count; --count) {
        input.begin(u"PadTerminal");
        auto fields = index_fields(input);
        auto points = require(fields, u"ShapePoints", input);
        Values values;
        named("PadTerminal", std::move(fields), values);
        input.end();
        const auto terminal = rows_.append("PadTerminal", owner, "PadTerminal", values);
        footprint_points(terminal, "ShapePoints", points, true);
    }
    input.end();
}

void Input::paste_segments(Node owner, std::string_view kind, std::optional<Reader> input) {
    const auto list = rows_.append("PasteSegments", owner, kind);
    if (!input) return;
    for (auto count = input->count(); count; --count) {
        input->begin(u"pt");
        const auto x1 = number(*input), y1 = number(*input), x2 = number(*input), y2 = number(*input);
        input->end();
        (void)rows_.append("PasteSegment", list, "pt", {{"X1", x1}, {"Y1", y1}, {"X2", x2}, {"Y2", y2}});
    }
    input->end();
}

void Input::footprint_pads(Reader input, Node pattern, LocalFootprint& slots, std::span<const Node> groups, bool cached) {
    const auto collection = rows_.append("Pads", pattern, "Pads");
    const auto append_boundary = [&] {
        // Placed ASC omits the boundary rows, and reopening rebuilds them.
        (void)rows_.append_tree(cleared_schematic_pad_slot(), collection, "Pad");
        slots.pads.push_back(std::nullopt);
    };
    if (!cached) append_boundary();
    std::optional<PadDefaults> footprint_defaults;
    while (input.next_kind() == Kind::open) {
        input.begin(u"Pad");
        const auto slot = input.integer();
        if (!cached && (!std::in_range<std::size_t>(slot) || static_cast<std::size_t>(slot) != slots.pads.size()))
            throw asc::Error(input.position(), "noncontiguous placed ASC pad slots");
        auto values = positional(input, "Pad", {"StringNumber", "Name", "X", "Y"});
        PadDefaults defaults;
        auto fields = cached ? cached_pad_fields(input, defaults) : index_fields(input);
        if (cached) {
            if (footprint_defaults && *footprint_defaults != defaults)
                throw asc::Error(input.position(), "conflicting cached ASC footprint pad defaults");
            footprint_defaults = defaults;
        }
        const auto group = integer(fields, u"Group");
        (void)integer(fields, u"Number");
        (void)integer(fields, u"PadShape");
        if (auto flag = take(fields, u"Inverted")) {
            (void)flag->boolean();
            flag->end();
        }
        for (auto name : {u"PadWidth", u"PadHeight", u"CustomSwell", u"CustomShrink"})
            if (auto field = take(fields, name)) {
                (void)number(*field);
                field->end();
            }
        for (const auto& [tag, name] : {std::pair{u"DisableTopMask", "DisableTopMask"},
                {u"DisableBottomMask", "DisableBottomMask"}, {u"DisableTopPaste", "DisableTopPaste"},
                {u"DisableBottomPaste", "DisableBottomPaste"}}) {
            auto field = require(fields, tag, input);
            (void)field.boolean();
            auto state = field.integer();
            if (field.next_kind() == Kind::atom) state = field.integer();
            field.end();
            values.push_back({name, state});
        }
        auto old_points = take(fields, u"Points"), points = take(fields, u"PadPoints_New");
        auto terminals = require(fields, u"PadTerminalCount", input);
        auto top = take(fields, u"PadMask_TopSegments"), bottom = take(fields, u"PadMask_BotSegments");
        named("Pad", std::move(fields), values);
        input.end();
        const auto pad = rows_.append("Pad", collection, "Pad", values);
        const bool interior = !cached || (!slots.pads.empty() && input.next_kind() == Kind::open);
        slots.pads.push_back(interior ? std::optional{pad} : std::nullopt);
        bind_local_group(rows_, pad, "Pad", groups, group, interior);
        footprint_points(pad, "PadPoints_New", points ? points : old_points);
        footprint_terminals(terminals, pad);
        paste_segments(pad, "PadMask_TopSegments", top);
        paste_segments(pad, "PadMask_BotSegments", bottom);
    }
    input.end();
    if (!cached) {
        append_boundary();
        return;
    }
    const auto defaults = footprint_defaults.value_or(PadDefaults{});
    rows_.update("Pattern", pattern, {{"TopMask_State", defaults.masks[0]}, {"BotMask_State", defaults.masks[1]},
        {"TopPaste_State", defaults.masks[2]}, {"BotPaste_State", defaults.masks[3]},
        {"CustomSwell_New", defaults.swell}, {"CustomShrink_New", defaults.shrink}});
}

void Input::footprint_drawing_lines(Node shape, std::optional<Reader> lines, std::optional<Reader> alternate,
                                    std::optional<std::u16string_view> fallback) {
    const auto list = rows_.append("TextLines", shape, "TextLine");
    if (!lines && !alternate) {
        if (fallback) (void)rows_.append("TextLine", list, "pt", {{"Text", *fallback}});
        return;
    }
    auto input = lines ? *lines : *alternate;
    if (lines && alternate) throw asc::Error(input.position(), "duplicate ASC footprint drawing text");
    const auto expected = input.next_kind() == Kind::atom ? std::optional{input.count()} : std::nullopt;
    std::size_t count = 0;
    while (input.next_kind() == Kind::open) {
        input.begin(alternate && !expected ? u"TextLine" : u"pt");
        const auto text = input.text();
        input.end();
        (void)rows_.append("TextLine", list, "pt", {{"Text", text}});
        ++count;
    }
    input.end();
    if (expected && *expected != count) throw asc::Error(input.position(), "ASC footprint drawing text count mismatch");
}

void Input::footprint_drawings(Reader input, Node pattern, LocalFootprint& slots, std::span<const Node> groups) {
    const auto collection = rows_.append("PatternDrawings", pattern, "Shapes");
    while (input.next_kind() == Kind::open) {
        input.begin(u"Shape");
        const auto kind = input.integer();
        const auto locked = input.boolean();
        (void)input.integer(); // The named Layer carries the physical layer.
        for (int i = 0; i < 6; ++i) (void)number(input);
        const auto line = input.text(), font = input.text();
        const auto vector = input.boolean();
        const auto size = number(input), scale = number(input), font_width = number(input);
        (void)number(input); // TextAngle is stored in the current drawing fields.
        const auto old_width = number(input);
        const auto show = input.integer();
        input.end();
        auto fields = index_fields(input, u"Shape");
        fields.erase(u"Points");
        fields.erase(u"Point");
        const auto group = integer(fields, u"Group");
        auto points = take(fields, u"Points_New");
        auto lines = take(fields, u"TextLine"), alternate = take(fields, u"TextLines");
        Values values{{"Type", kind}, {"Locked", locked}, {"FontName", font}, {"VectorFont", vector},
                      {"FontSize", size}, {"FontScale", scale}, {"FontWidth", font_width}, {"TextShow", show}};
        if (!fields.contains(u"Width")) values.push_back({"Width", old_width});
        named("PatternDrawing", std::move(fields), values);
        const auto shape = rows_.append("PatternDrawing", collection, "Shape", values);
        const auto interior = !slots.shapes.empty() && input.next_kind() == Kind::open;
        slots.shapes.push_back(interior && kind > 0 ? std::optional{shape} : std::nullopt);
        bind_local_group(rows_, shape, "PatternDrawing", groups, group, interior);
        footprint_points(shape, "Points_New", points);
        // The compatibility header supplies an empty placeholder for geometric drawings.
        const auto fallback = kind == 7 || !line.empty() ? std::optional<std::u16string_view>{line} : std::nullopt;
        footprint_drawing_lines(shape, lines, alternate, fallback);
    }
    input.end();
}

void Input::footprint_holes(Reader input, Node pattern, LocalFootprint& slots, std::span<const Node> groups) {
    const auto collection = rows_.append("Holes", pattern, "Holes");
    while (input.next_kind() == Kind::open) {
        input.begin(u"Hole");
        const auto enabled = input.boolean(), locked = input.boolean();
        const auto x = number(input), y = number(input), diameter = number(input), drill = number(input);
        const auto group = input.integer();
        input.end();
        const auto hole = rows_.append("Hole", collection, "Hole", {{"Enabled", enabled}, {"Locked", locked},
            {"X", x}, {"Y", y}, {"Diam", diameter}, {"HoleDiam", drill}});
        const auto interior = !slots.holes.empty() && input.next_kind() == Kind::open;
        slots.holes.push_back(interior && enabled ? std::optional{hole} : std::nullopt);
        bind_local_group(rows_, hole, "Hole", groups, group, interior);
    }
    input.end();
}

void Input::footprint_dimensions(Reader input, Node pattern, const LocalFootprint& slots, std::span<const Node> groups) {
    const auto collection = rows_.append("Dimensions", pattern, "Dimensions");
    while (input.next_kind() == Kind::open) {
        input.begin(u"Dimension");
        if (input.next_kind() == Kind::atom) (void)input.integer();
        auto fields = index_fields(input);
        const auto group = integer(fields, u"Group");
        const LibraryEndpoint first{integer(fields, u"Connected1"), integer(fields, u"Object1", 0),
            integer(fields, u"SubObject1", 0), integer(fields, u"Point1", 0)};
        const LibraryEndpoint second{integer(fields, u"Connected2"), integer(fields, u"Object2", 0),
            integer(fields, u"SubObject2", 0), integer(fields, u"Point2", 0)};
        Values values{{"Anchor1", Null{}}, {"Anchor2", Null{}}};
        if (!fields.contains(u"FontMono")) values.push_back({"FontMono", false});
        named("Dimension", std::move(fields), values);
        input.end();
        const auto dimension = rows_.append("Dimension", collection, "Dimension", values);
        bind_local_group(rows_, dimension, "Dimension", groups, group);
        const auto enabled = rows_.boolean("Dimension", dimension, "Enabled");
        bind_library_endpoint(rows_, dimension, first, "1", slots, "Dimension", "PatternDrawing", enabled);
        bind_library_endpoint(rows_, dimension, second, "2", slots, "Dimension", "PatternDrawing", enabled);
    }
    input.end();
}

void Input::footprint_model(Reader input, Node pattern) {
    auto fields = index_fields(input);
    auto tuple = require(fields, u"pt", input);
    for (const auto& [name, field] : fields)
        if (name != u"Model3DFile" && name != u"Model3DFile_Variable")
            throw asc::Error(field.position(), "unexpected schematic ASC 3D model property");
    Values values;
    named("Model3D", std::move(fields), values);
    input.end();
    const auto model = rows_.append("Model3D", pattern, "Model3D", values);
    for (const auto& [tag, type] : {std::pair{"Rotate", "ModelRotate"}, {"Offset", "ModelOffset"}, {"Zoom", "ModelZoom"}}) {
        const auto x = number(tuple), y = number(tuple), z = number(tuple);
        (void)rows_.append(type, model, tag, {{"X", x}, {"Y", y}, {"Z", z}});
    }
    const auto placement = positional(tuple, "Model3D", {"Mirror", "NoSearch", "Units", "IPC_XOff", "IPC_YOff",
        "AutoHeight", "AutoColor", "Type", "KeepPins"});
    tuple.end();
    rows_.update("Model3D", model, placement);
}

} // namespace diptrace::detail::schematic_asc
