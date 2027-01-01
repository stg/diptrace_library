#include "schematic_asc_encoder.hpp"
#include "schematic_angles.hpp"

#include <diptrace/detail/numeric.hpp>

#include <algorithm>
#include <numbers>

namespace diptrace::detail {
namespace {

constexpr double radian_turn = 2. * std::numbers::pi;
constexpr std::int64_t zero = 0, unused = -1;

double caption_angle(double angle) {
    return static_cast<double>(quarter_turns(angle, radian_turn)) * (radian_turn / 4.);
}

} // namespace

void SchematicAscEncoder::receiver_text(std::u16string text, const Record& record) {
    if (text.find(u'!') != std::u16string::npos)
        notices.add("asc-reader-text-normalization", "The receiving application reads literal exclamation marks as spaces here.",
                    record, "ASC and the library retain these marks. Use binary or XML to avoid receiver normalization.");
    text_value(std::move(text), record);
}

void SchematicAscEncoder::symbol_user_fields(const Record& part, bool cached) {
    begin("UserFields");
    for (const auto& user : schematic_children(part, "UserFields", "UserField")) {
        auto name = cached ? user.text("Name") : placed_user_field_name(user);
        begin("UserField");
        if (cached) {
            text_value(std::move(name), user);
            text_value(user.text("Value"), user);
        } else {
            receiver_text(std::move(name), user);
            receiver_text(user.text("Value"), user);
        }
        for (const auto field_name : {"Type", "Show", "Align", "Horz", "Vert", "X", "Y"})
            scalar(user.get(field_name), user);
        real(caption_angle(user.number("Angle")));
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::placed_classifications(const Record& part) {
    classification_rows(part, "Component_CategoryTypes", "Component_CategoryTypes", "Component_Type");
}

void SchematicAscEncoder::placed_suppliers(const Record& part) {
    const auto supplier = part.child("Suppliers");
    if ((supplier.has("SourceLocator") && !supplier.text("SourceLocator").empty())
        || (supplier.child_count("Prices") && supplier.child("Prices").child_count("Quote")))
        notices.add("supplier-details", "ASC omits the supplier source locator and prices.", supplier,
                    "The current model retains the supplier details.");

    out.begin("Suppliers");
    for (const auto name : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"}) optional_text(supplier, name);
    if (!supplier.has("MainSupplier"))
        notices.add("supplier-preference-default", "An absent main-supplier preference uses the export default.",
            supplier, "The default is represented in the output.", Severity::info);
    value("MainSupplier", optional_boolean(supplier, "MainSupplier", options_.default_main_supplier), supplier);
    out.end();
}

void SchematicAscEncoder::placed_pins(const Record& part, const SchematicKeyPlan& keys) {
    out.begin("Pins");
    const auto pins = records_.children(part, "Pins", "Pin");
    const bool assigns_pads = part.boolean("Enabled") && part.integer("PartType") == 0;
    std::optional<std::size_t> pad_count;
    for (std::size_t index = 0; index != pins.size(); ++index) {
        const auto& pin = pins[index];
        if (optional_boolean(pin, "NameFontMono", false))
            notices.add("monospaced-font", "ASC omits monospaced pin names.", pin,
                        "The source font selection remains unchanged.");
        out.begin("Pin");
        count(index);
        real(pin.number("X")); real(pin.number("Y"));
        fields(pin, {"Enabled", "Type", "Orientation"});
        bool unbound_pad;
        auto number = output_pin_number(pin, keys, &unbound_pad);
        if (unbound_pad && number > 0 && assigns_pads && pin.boolean("Enabled")) {
            if (!pad_count) pad_count = records_.children(records_.footprint(part), "Pads", "Pad").size();
            number = output_unavailable_pad_number(pin, number, *pad_count, notices);
        }
        value("Number", number, pin);
        auto net = pin.get("Net");
        if (const auto* owner = std::get_if<Record>(&net); owner && records_.omits(*owner)) net = Null{};
        value("NetNumber", output_key(keys.nets, net), pin);
        fields(pin, {"Length", "Name"});
        optional_text(pin, "StringNumber");
        fields(pin, {"FConnect", "ShowName", "PinNumXShift", "PinNumYShift", "PinNameXShift", "PinNameYShift",
            "ElectricType", "Hidden", "Locked", "ModelSig", "NoConnect", "NameFontSize", "NameFontWidth",
            "NameFontScale", "NetName", "SignalDelay", "Group", "PinNameRotate", "PinNumRotate"});
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::placed_drawing(std::size_t index, const Record& part, const Record* source,
                                         const SchematicCaption* caption, bool hidden, const std::u16string* family) {
    const auto& owner = source ? *source : part;
    const bool existing_decoration = source && (!caption || !caption->new_decoration);
    const auto decoration = [&](std::string_view field, Value fallback) {
        value(field, existing_decoration ? source->get(field, std::move(fallback)) : std::move(fallback), owner);
    };
    const auto original_angle = caption ? caption->angle : source->number("TextAngle");
    const auto turns = quarter_turns(original_angle, radian_turn);
    const auto angle = static_cast<double>(turns) * (radian_turn / 4.);
    if (original_angle != angle)
        notices.add("schematic-angle-normalization", "Symbol drawing angles use quarter turns in ASC output.", owner,
                    "The model retains its authored angle.", Severity::info);
    if (!caption) report_font_projection(notices, *source, true, false);
    if (caption && caption->style.monospaced)
        notices.add("monospaced-font", "ASC omits monospaced generated captions.", owner,
                    "The source font selection remains unchanged.");

    const auto points = source ? std::optional{source->child("Points_New")} : std::nullopt;
    const auto lines = source ? std::optional{source->child("TextLine")} : std::nullopt;
    const bool generated = caption || source->boolean("MarkingGenerated");
    auto font_name = caption ? caption->style.font_name : source->text("FontName");
    if (generated && family) font_name = *family;
    std::u16string name;
    if (caption) name = caption->text;
    else if (lines->child_count("pt")) name = lines->child("pt").text("Text");
    out.begin("Shape");
    count(index);
    value("Enabled", caption || (!hidden && source->boolean("Enabled")), owner);
    value("Orientation", turns, owner);
    value("Type", caption ? std::int64_t{10} : hidden ? zero : source->integer("Type"), owner);
    value("FontSize", caption ? Value{caption->style.font_size} : source->get("FontSize"), owner);
    decoration("FontColor", caption ? caption->style.font_color : zero);
    value("FontType", caption ? caption->kind : source->integer("FontType"), owner);
    value("FontName", font_name, owner);
    value("Name", name, owner);
    decoration("PenWidth", caption ? caption->style.pen_width : 1.);
    if (caption) {
        const std::array<std::u16string_view, 1> text_lines{name};
        auto style = marking_metrics(caption->style);
        style.family = font_name;
        style.monospaced = false;
        const auto sign = [](std::int64_t alignment) { return (alignment > 0) - (alignment < 0); };
        const auto spacing = existing_decoration ? source->number("LineSpacing") : 1.;
        compatibility_box(text_layout().bounds({caption->anchor, text_lines, style, angle,
            spacing, sign(caption->horizontal), sign(caption->vertical)}, text::DrawingKind::symbol));
    } else if (hidden) point_rows("Points", *points);
    else {
        auto style = library_text_style(*source, font_name, true, false);
        compatibility_points(*source, *points, angle, &style);
    }
    value("TextAngle", angle, owner);
    value("TextHorz", caption ? caption->horizontal : source->integer("TextHorz"), owner);
    value("TextVert", caption ? caption->vertical : source->integer("TextVert"), owner);
    decoration("TextAlign", unused);
    decoration("LineSpacing", 1.);
    decoration("Group", unused);
    value("ShowPart", caption ? Value{caption->show_part} : source->get("ShowPart", false), owner);
    value("MarkingGenerated", generated, owner);
    if (caption) {
        out.begin("TextLine"); value("pt", name, owner); out.end();
        out.begin("Points_New");
        point(caption->anchor.x, caption->anchor.y);
        if (points) for (std::size_t i = 1; i < points->child_count("pt"); ++i) {
            const auto vertex = points->child("pt", i);
            point(vertex.number("X"), vertex.number("Y"));
        }
        out.end();
    } else {
        if (lines->child_count("pt")) drawing_lines(*lines, false);
        if (points->child_count("pt")) point_rows("Points_New", *points);
    }
    decoration("Locked", false);
    value("VectorFont", caption ? Value{caption->style.vector} : source->get("VectorFont"), owner);
    value("FontWidth", caption ? Value{caption->style.font_width} : source->get("FontWidth"), owner);
    value("FontScale", caption ? Value{caption->style.font_scale} : source->get("FontScale"), owner);
    out.end();
}

void SchematicAscEncoder::placed_drawings(const Record& part, const SchematicMarkingLayout& layout) {
    out.begin("Shapes");
    const auto shapes = schematic_children(part, "Shapes", "Shape");
    // Generate the caption from the dimensions and marking settings this
    // ASC file will store, so reopening does not move it after rounding.
    const SchematicMarkingPrecision precision{round_four_decimals, round_four_decimals, false};
    const auto plan = layout.project(part, shapes, precision);
    auto caption = plan.captions.begin();
    std::size_t ordinal = 0;
    for (std::size_t index = 0; index < shapes.size() || caption != plan.captions.end(); ++index) {
        const auto* projected = caption != plan.captions.end() && caption->slot == index ? &*caption++ : nullptr;
        const auto* source = index < shapes.size() ? &shapes[index] : nullptr;
        const auto hidden = std::ranges::binary_search(plan.hidden, index);
        if (options_.compact_inactive && !projected && source && (hidden || !source->boolean("Enabled"))) {
            records_.omit_projected_drawing(*source);
            continue;
        }
        placed_drawing(ordinal++, part, source, projected, hidden, layout.family_override());
    }
    out.end();
}

void SchematicAscEncoder::placed_symbols(const Record& design, const SchematicKeyPlan& keys,
                                         const schematic::MarkingStyle& style) {
    const SchematicMarkingLayout layout(design, style, options_.marking_style.has_value(), text_layout(), user_fields_);
    out.begin("Components");
    for (const auto& part : records_.children(design, "Components", "Part")) {
        const auto turns = quarter_turns(part.number("Angle"), 360.);
        const auto angle = 90 * turns;
        if (part.number("Angle") != static_cast<double>(angle))
            notices.add("schematic-angle-normalization", "Placements use quarter turns in ASC output.", part,
                        "The model retains its authored angle.", Severity::info);
        out.begin("Part");
        receiver_text(part.text("Name"), part);
        receiver_text(part.text("RefDes"), part);
        fields(part, {"Enabled", "Selected"});
        out.begin("Value"); receiver_text(std::get<std::u16string>(part.get("Value", u"")), part); out.end();
        fields(part, {"BaseName", "BaseRefDes", "X", "Y", "Type"});
        value("Number1", output_hierarchy_page(part, keys, page_count_, "ASC"), part);
        field(part, "Number2");
        value("Page", output_ordinal(part, "Sheet", "Page", page_count_, "ASC"), part);
        value("Orientation", turns, part);
        value("Group", output_key(keys.groups, part.get("GroupRef")), part);
        value("Number", keys.parts.at(part), part);
        fields(part, {"Width", "Height"});
        value("ShowText", zero, part); value("TextAlign", zero, part);
        fields(part, {"PartNumber", "PartType"});
        out.begin("PartName"); receiver_text(part.text("PartName"), part); out.end();
        fields(part, {"PartDescriptor", "AllowParts"});
        value("ShowText2", zero, part); value("TextAlign2", zero, part);
        field(part, "ShowNumbers");
        for (const auto name : {"TextPosX", "TextPosY", "TextPosX2", "TextPosY2"}) value(name, zero, part);
        fields(part, {"PartString", "HiddenId"});
        symbol_user_fields(part, false);
        value("FieldIndex1", unused, part); value("FieldIndex2", unused, part);
        field(part, "Locked");
        value("Angle", angle, part);
        const auto filename = part.text("LibPath");
        const auto variable = variable_path(part.text("LibPath_Variable"), filename, part.boolean("Enabled"));
        value("LibPath", filename, part);
        value("LibPath_Variable", variable.find_first_not_of(u" \t\r\n") == std::u16string::npos ? filename : variable, part);
        field(part, "ModelType");
        out.begin("ModelString"); receiver_text(part.text("ModelString"), part); out.end();
        fields(part, {"LockProperties", "Origin_X", "Origin_Y"});
        out.begin_text_block("ModelBody");
        for (const auto& line : schematic_children(part, "ModelBody", "Line")) receiver_text(line.text("Text"), line);
        out.end();
        optional_text(part, "Datasheet");
        fields(part, {"HorzFlip", "VertFlip", "ShowOrigin"});
        value("PageHiddenId", output_page_hidden_id(part, keys), part);
        out.begin("Manufacturer"); receiver_text(part.text("Manufacturer"), part); out.end();
        fields(part, {"Component_CategoryName", "Component_CategoryIndex"});
        placed_classifications(part);
        fields(part, {"CustomMarkingFont", "MarkingFontSize", "MarkingFontAll"});
        for (const auto name : {"ShowRefDes", "ShowName", "ShowValue", "ShowManufacturer", "ShowDatasheet"}) {
            auto marking = std::get<Tuple>(part.get(name));
            marking.back() = caption_angle(std::get<double>(marking.back()));
            value(name, std::move(marking), part);
        }
        placed_suppliers(part);
        placed_pins(part, keys);
        placed_drawings(part, layout);
        placed_footprint(part);
        out.end();
    }
    out.end();
}

} // namespace diptrace::detail
