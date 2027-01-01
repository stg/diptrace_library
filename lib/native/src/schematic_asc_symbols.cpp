#include "schematic_asc_input.hpp"
#include "schematic_angles.hpp"
#include "schematic_symbol_import.hpp"

#include <algorithm>
#include <numbers>

namespace diptrace::detail::schematic_asc {
namespace {

void restore_marking_angles(Values& fields) {
    constexpr std::string_view markings[]{"ShowRefDes", "ShowName", "ShowValue", "ShowManufacturer", "ShowDatasheet"};
    constexpr auto full_turn = 2. * std::numbers::pi;
    for (auto& field : fields) {
        if (std::ranges::find(markings, field.name) == std::end(markings)) continue;
        auto& angle = std::get<double>(std::get<Tuple>(field.value).back());
        const auto exact = static_cast<double>(quarter_turns(angle, full_turn)) * (full_turn / 4.);
        // ASC prints these quarter turns to four places. Restore only that
        // spelling so other explicit angles remain available in the model.
        if (angle == round_four_decimals(exact)) angle = exact;
    }
}

} // namespace

void Input::placed_symbols(Reader input, Node schematic) {
    const auto collection = rows_.append("Components", schematic, "Components");
    while (input.next_kind() == asc::Kind::open) {
        input.begin(u"Part");
        auto values = positional(input, "Part", {"Name", "RefDes"});
        auto fields = index_fields(input);
        const auto key = integer(fields, u"Number");
        const auto page = integer(fields, u"Page", 0), group = integer(fields, u"Group");
        const auto number1 = integer(fields, u"Number1", 0);
        for (auto name : {u"Orientation", u"ShowText", u"TextAlign", u"ShowText2", u"TextAlign2",
                          u"FieldIndex1", u"FieldIndex2"})
            (void)integer(fields, name);
        for (auto name : {u"TextPosX", u"TextPosY", u"TextPosX2", u"TextPosY2"})
            if (auto field = take(fields, name)) {
                (void)number(*field);
                field->end();
            }
        auto pins = require(fields, u"Pins", input), drawings = require(fields, u"Shapes", input);
        auto users = require(fields, u"UserFields", input), body = require(fields, u"ModelBody", input);
        auto categories = require(fields, u"Component_CategoryTypes", input);
        auto supplier = require(fields, u"Suppliers", input);
        auto physical = require(fields, u"Pattern", input);
        values.push_back({"Sheet", unresolved(page)});
        values.push_back({"HierarchyPage", number1});
        named("Part", std::move(fields), values);
        restore_marking_angles(values);
        input.end();
        const auto part = rows_.append("Part", collection, "Part", values);
        bind_layout(part, "Part", page, group);
        symbol_user_fields(users, part);
        model_body(body, part);
        classifications(categories, part);
        suppliers(supplier, part);
        part_keys_.remember(key, parts_.size());
        parts_.push_back({part, placed_pins(pins, part)});
        const auto pattern = footprint(physical, part);
        bind_pin_pads(part, pattern, true);
        symbol_drawings(drawings, part);
        normalize_placed_user_field_names(rows_, part);
        normalize_placed_caption_text(rows_, part);
    }
    input.end();
    const PlacedPartLookup part_target = [this](std::int64_t key) -> std::optional<Node> {
        if (const auto index = part_keys_.find(key)) return parts_[*index].object;
        return {};
    };
    for (const auto& part : parts_)
        bind_imported_hierarchy_block(rows_, part.object, false, pages_, part_target);
}

void Input::bind_pin_pads(Node part, Node pattern, bool placed) {
    bind_schematic_pin_pads(rows_, part, pattern, placed, nullptr,
        diagnostics_.report ? &unavailable_pin_pads_ : nullptr);
}

std::vector<Input::PlacedPin> Input::placed_pins(Reader input, Node part) {
    const auto collection = rows_.append("Pins", part, "Pins");
    std::vector<PlacedPin> pins;
    while (input.next_kind() == asc::Kind::open) {
        input.begin(u"Pin");
        (void)input.integer(); // The containing pin order supplies the position.
        auto values = positional(input, "Pin", {"X", "Y"});
        auto fields = index_fields(input);
        const auto pad = integer(fields, u"Number"), net = integer(fields, u"NetNumber");
        values.push_back({"Pad", pad});
        rename_field(fields, u"PinNamexShift", u"PinNameXShift");
        named("Pin", std::move(fields), values);
        input.end();
        const auto pin = rows_.append("Pin", collection, "Pin", values);
        pins.push_back({pin, net, {}});
    }
    input.end();
    return pins;
}

Input::PlacedPin* Input::placed_pin(std::int64_t part, std::int64_t pin) {
    const auto index = part_keys_.find(part);
    if (!index || pin < 0) return nullptr;
    auto& pins = parts_[*index].pins;
    return static_cast<std::uint64_t>(pin) < pins.size() ? &pins[static_cast<std::size_t>(pin)] : nullptr;
}

void Input::symbol_drawings(Reader input, Node part, std::span<const Node> groups, bool cached) {
    const auto collection = rows_.append("SymbolDrawings", part, "Shapes");
    while (input.next_kind() == asc::Kind::open) {
        input.begin(u"Shape");
        if (input.next_kind() == asc::Kind::atom) (void)input.integer();
        auto fields = index_fields(input);
        const auto name = text(fields, u"Name");
        (void)integer(fields, u"Orientation");
        fields.erase(u"Points");
        auto points = take(fields, u"Points_New");
        auto lines = drawing_text(fields, input);
        const auto group = integer(fields, u"Group");
        if (cached) rename_field(fields, u"Width", u"PenWidth");
        Values values{{"UserField", integer(fields, u"FontType", 0)}};
        if (!cached) values.push_back({"GroupRef", group});
        named("SymbolDrawing", std::move(fields), values);
        input.end();
        const auto shape = rows_.append("SymbolDrawing", collection, "Shape", values);
        if (cached) bind_local_group(rows_, shape, "SymbolDrawing", groups, group);
        (void)drawing_points(shape, points, false);
        drawing_lines(shape, lines, name);
    }
    input.end();
}

void Input::symbol_user_fields(Reader input, Node part) {
    const auto collection = rows_.append("ComponentUserFields", part, "UserFields");
    while (input.next_kind() == asc::Kind::open) {
        input.begin(u"UserField");
        auto values = positional(input, "ComponentUserField", {"Name", "Value", "Type"});
        if (input.next_kind() != asc::Kind::close) {
            auto marking = positional(input, "ComponentUserField", {"Show", "Align", "Horz", "Vert", "X", "Y", "Angle"});
            for (auto& field : marking) values.push_back(std::move(field));
        }
        input.end();
        (void)rows_.append("ComponentUserField", collection, "UserField", values);
    }
    input.end();
}

void Input::model_body(Reader input, Node part) {
    const auto collection = rows_.append("ModelBody", part, "ModelBody");
    if (input.next_kind() == asc::Kind::text) {
        while (input.next_kind() == asc::Kind::text)
            (void)rows_.append("ModelLine", collection, "Line", {{"Text", input.text()}});
    } else {
        while (input.next_kind() == asc::Kind::open) {
            input.begin(u"Line");
            const auto line = input.text();
            input.end();
            (void)rows_.append("ModelLine", collection, "Line", {{"Text", line}});
        }
    }
    input.end();
}

void Input::classifications(Reader input, Node part) {
    category_rows(input, part, "Component_CategoryTypes", u"Component_Type");
}

void Input::category_rows(Reader input, Node owner, std::string_view kind, std::u16string_view tag) {
    const auto collection = rows_.append("Classifications", owner, kind);
    const auto count = input.count();
    for (std::uint32_t i = 0; i != count; ++i) {
        const auto name = input.begin();
        if (name != tag && name != u"CategoryType")
            throw asc::Error(input.position(), "unknown schematic classification row");
        const auto values = positional(input, "CategoryType", {"Type", "SubType", "TypeIndex", "SubTypeIndex"});
        input.end();
        (void)rows_.append("CategoryType", collection, "CategoryType", values);
    }
    input.end();
}

void Input::suppliers(Reader input, Node part) {
    auto fields = index_fields(input);
    input.end();
    Values values{{"SourceLocator", u""}};
    named("Suppliers", std::move(fields), values);
    const auto supplier = rows_.append("Suppliers", part, "Suppliers", values);
    (void)rows_.append("Prices", supplier, "Prices");
}

} // namespace diptrace::detail::schematic_asc
