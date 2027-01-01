#include "schematic_asc_encoder.hpp"
#include "schematic_angles.hpp"
#include "schematic_xml_library.hpp"

#include <numbers>

namespace diptrace::detail {
namespace {

std::size_t group_count(const Record& part) {
    return part.child_count("Groups") ? part.child("Groups").child_count("pt") : 0;
}

} // namespace

void SchematicAscEncoder::cached_pins(const Record& part, const SchematicKeyPlan& keys, std::span<const Record> pads,
                                     bool owns_footprint) {
    begin("Pins");
    const auto groups = group_count(part);
    const auto pins = schematic_children(part, "Pins", "Pin");
    const bool assigns_pads = part.boolean("Enabled") && part.integer("PartType") == 0;
    for (std::size_t i = 0; i != pins.size(); ++i) {
        const auto& pin = pins[i];
        bool unbound_pad;
        auto number = output_pin_number(pin, keys, &unbound_pad);
        const auto selection = pin.get("Pad");
        if (!owns_footprint) {
            if (!std::holds_alternative<Null>(selection))
                notices.add("cached-secondary-pad-assignment", "ASC omits the cached secondary symbol's pad binding.",
                            pin, "The pin number remains a literal in the output.");
        } else if (assigns_pads && pin.boolean("Enabled")) {
            if (const auto* target = std::get_if<Record>(&selection)) {
                const auto index = static_cast<std::size_t>(number);
                if (!selects_interior_schematic_pad(number, pads.size()) || pads[index].text("StringNumber") != target->text("StringNumber")
                        || pads[index].follows_ordinal("Number_New") != target->follows_ordinal("Number_New"))
                    throw ReferenceError("ASC cached footprint cannot represent the pin's pad at " + pin.path());
            } else if (unbound_pad) number = output_unavailable_pad_number(pin, number, pads.size(), notices);
        }
        begin("Pin");
        count(i);
        real(pin.number("X")); real(pin.number("Y"));
        fields(pin, {"Enabled", "Locked", "ModelSig", "Type", "Orientation"});
        value("Number", number, pin);
        fields(pin, {"Length", "Name"});
        optional_text(pin, "StringNumber");
        fields(pin, {"ShowName", "PinNumXShift", "PinNumYShift"});
        field(pin, "PinNamexShift", "PinNameXShift");
        fields(pin, {"PinNameYShift", "ElectricType", "NameFontSize", "NameFontWidth", "NameFontScale"});
        value("Group", output_ordinal(pin, "GroupRef", "Group", groups, "ASC cache"), pin);
        fields(pin, {"PinNameRotate", "PinNumRotate"});
        out.end();
        if (optional_boolean(pin, "NameFontMono", false))
            notices.add("monospaced-font", "ASC omits monospaced cached pin names.", pin,
                        "The source font selection remains unchanged.");
        if (optional_number(pin, "SignalDelay", 0.) != 0.)
            notices.add("cached-pin-delay", "ASC omits the cached pin's signal delay.", pin,
                        "The source pin retains its delay.");
    }
    out.end();
}

void SchematicAscEncoder::cached_drawings(const Record& part) {
    const auto groups = group_count(part);
    begin("Shapes");
    const auto shapes = schematic_children(part, "Shapes", "Shape");
    for (std::size_t i = 0; i != shapes.size(); ++i) {
        const auto& drawing = shapes[i];
        constexpr auto full_turn = 2. * std::numbers::pi;
        const auto original = drawing.number("TextAngle");
        const auto turns = quarter_turns(original, full_turn);
        const auto angle = static_cast<double>(turns) * (full_turn / 4.);
        if (original != angle)
            notices.add("schematic-angle-normalization", "Cached symbol text uses quarter turns in ASC output.", drawing,
                        "The model retains its authored angle.", Severity::info);
        report_font_projection(notices, drawing, true, false);
        const auto points = drawing.child("Points_New"), lines = drawing.child("TextLine");
        begin("Shape");
        count(i);
        fields(drawing, {"Enabled", "Locked", "VectorFont", "FontWidth", "FontScale"});
        value("Orientation", turns, drawing);
        fields(drawing, {"Type", "FontSize", "FontColor", "FontType", "FontName"});
        value("Name", lines.child_count("pt") ? lines.child("pt").text("Text") : std::u16string{}, drawing);
        field(drawing, "Width", "PenWidth");
        compatibility_points(drawing, points, angle);
        value("TextAngle", angle, drawing);
        fields(drawing, {"TextHorz", "TextVert", "TextAlign", "LineSpacing"});
        value("Group", output_ordinal(drawing, "GroupRef", "Group", groups, "ASC cache"), drawing);
        if (lines.child_count("pt")) drawing_lines(lines, false);
        if (points.child_count("pt")) point_rows("Points_New", points);
        out.begin("ShowPart"); out.boolean(optional_boolean(drawing, "ShowPart", false)); out.end();
        out.begin("MarkingGenerated"); out.boolean(drawing.boolean("MarkingGenerated")); out.end();
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::cached_part(const Record& part, const SchematicKeyPlan& keys, std::span<const Record> pads,
                                     bool owns_footprint) {
    begin("Part");
    text_value(part.text("Name"), part);
    text_value(part.text("RefDes"), part);
    fields(part, {"Enabled", "PartType", "PartName", "ShowNumbers", "Type"});
    value("Number1", output_ordinal(part, "HierarchyPage", "Number1", page_count_, "ASC cache"), part);
    fields(part, {"Number2", "Width", "Height"});
    optional_text(part, "Value");
    field(part, "LockProperties");
    field(part, "OriginX", "Origin_X");
    field(part, "OriginY", "Origin_Y");
    cached_pins(part, keys, pads, owns_footprint);
    cached_drawings(part);
    symbol_user_fields(part, true);
    fields(part, {"ModelType", "ModelString"});
    out.begin_text_block("ModelBody", record_prefix);
    for (const auto& line : schematic_children(part, "ModelBody", "Line")) text_value(line.text("Text"), line);
    out.end();
    fields(part, {"SubfolderIndex", "Verification"});
    optional_text(part, "Manufacturer");
    field(part, "CategoryName", "Component_CategoryName");
    field(part, "CategoryIndex", "Component_CategoryIndex");
    classification_rows(part, "Component_CategoryTypes", "CategoryTypes", "CategoryType");
    local_groups(part, "Groups");
    out.begin("Suppliers");
    const auto supplier = part.child("Suppliers");
    for (const auto name : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"}) {
        out.begin(name);
        text_value(std::get<std::u16string>(supplier.get(name, u"")), supplier);
        out.end();
    }
    out.end();
    report_supplier_omissions(notices, supplier);
    if (!std::get<std::u16string>(part.get("Datasheet", u"")).empty())
        notices.add("cached-symbol-datasheet", "ASC omits the cached symbol's datasheet.", part,
                    "The cached link stays in the model.");
    out.end();
}

void SchematicAscEncoder::library_cache(const Record& schematic, const SchematicKeyPlan& keys) {
    const auto cache = schematic.child_count("CacheLib") ? std::optional{schematic.child("CacheLib")} : std::nullopt;
    const auto slots = cache ? schematic_children(*cache, "Slots", "Slot") : std::vector<Record>{};
    const auto links = schematic_children(schematic, "DesignCache_Links", "Link");
    out.begin("DesignCache_Links");
    count(links.size());
    for (const auto& link : links) value("Link", output_ordinal(link, "Slot", "SlotIndex", slots.size(), "ASC cache"), link);
    out.end_section();
    out.begin("CacheLib");
    record_prefix = "cl_";
    categories(cache ? *cache : schematic);
    const auto folders = cache ? schematic_children(*cache, "Subfolders", "Folder") : std::vector<Record>{};
    begin("Subfolders");
    count(folders.size());
    for (const auto& folder : folders) value("Subfolder", folder.get("Name"), folder);
    out.end_section();
    begin("Components");
    for (const auto& slot : slots) {
        const auto definitions = slot.children("Definition");
        if (definitions.empty()) throw std::invalid_argument("ASC requires an embedded definition at " + slot.path());
        const auto primary = definitions.front().child("Pattern");
        const auto pads = schematic_children(primary, "Pads", "Pad");
        begin("Component");
        for (const auto& definition : definitions) {
            const auto part = definition.child("Part");
            const bool owns_footprint = definition == definitions.front();
            if (options_.diagnostics.report && !owns_footprint) {
                const auto pattern = definition.child("Pattern");
                if (!is_default_secondary_schematic_footprint(pattern)) {
                    if (is_unattached_schematic_pattern(pattern, UnattachedPatternContext::secondary))
                        notices.add("cached-secondary-empty-footprint", "ASC rebuilds the empty footprint of this symbol variant.",
                                    pattern, "Reopening initializes an unattached footprint.", Severity::info);
                    else
                        notices.add("cached-footprint-variants", "ASC omits the independent cached footprint of this symbol variant.",
                                    pattern, "The separate footprint remains in the model.");
                }
            }
            cached_part(part, keys, pads, owns_footprint);
        }
        footprint(primary, true, true);
        out.end();
    }
    out.begin("Design_Cache_specific");
    for (const auto& slot : slots) {
        const auto path = slot.text("LibPath");
        const auto variable = variable_path(std::get<std::u16string>(slot.get("VariablePath", u"")), path);
        begin("pt");
        text_value(path, slot);
        text_value(variable.find_first_not_of(u' ') == std::u16string::npos ? path : variable, slot);
        out.end();
    }
    out.end();
    out.end();
    record_prefix = {};
    out.end();
    if (cache && options_.diagnostics.report) records_.report_omitted_resources(schematic, notices, options_.encoding);
}

} // namespace diptrace::detail
