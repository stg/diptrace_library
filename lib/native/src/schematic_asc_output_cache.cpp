#include "schematic_asc_encoder.hpp"
#include "schematic_angles.hpp"

#include <numbers>

namespace diptrace::detail {
namespace {

std::size_t group_count(const Record& part) {
    return part.child_count("Groups") ? part.child("Groups").child_count("pt") : 0;
}

bool same_local_target(Record left, Record right, const Record& left_root, const Record& right_root) {
    for (;;) {
        if (left == left_root || right == right_root) return left == left_root && right == right_root;
        if (left.kind() != right.kind() || left.ordinal() != right.ordinal()) return false;
        const auto left_parent = left.parent(), right_parent = right.parent();
        if (!left_parent || !right_parent) return false;
        left = *left_parent;
        right = *right_parent;
    }
}

bool same_footprint_rows(const Record& left, const Record& right, const Record& left_root, const Record& right_root) {
    if (left.type() != right.type() || left.kind() != right.kind()) return false;
    const auto fields = left.field_names();
    if (fields != right.field_names()) return false;
    for (const auto field : fields) {
        const auto a = left.get(field), b = right.get(field);
        if (a == b) continue;
        const auto* first = std::get_if<Record>(&a);
        const auto* second = std::get_if<Record>(&b);
        if (!first || !second || !same_local_target(*first, *second, left_root, right_root)) return false;
    }
    const auto a = left.children(), b = right.children();
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i != a.size(); ++i)
        if (!same_footprint_rows(a[i], b[i], left_root, right_root)) return false;
    return true;
}

void check_cached_pin_pads(const Record& part, const std::vector<Record>& pads) {
    if (!part.boolean("Enabled") || part.integer("PartType") != 0) return;
    for (const auto& pin : schematic_children(part, "Pins", "Pin")) {
        if (!pin.boolean("Enabled")) continue;
        const auto target = pin.get("Pad");
        const auto number = pin.integer("Number");
        const bool retained = pads.size() > 2 && number > 0 && static_cast<std::uint64_t>(number) < pads.size() - 1;
        if (const auto* pad = std::get_if<Record>(&target)) {
            const auto index = static_cast<std::size_t>(number);
            if (!retained || pads[index].text("StringNumber") != pad->text("StringNumber")
                    || pads[index].follows_ordinal("Number_New") != pad->follows_ordinal("Number_New"))
                throw ReferenceError("ASC shared cache footprint cannot represent the variant's pad at " + pin.path());
        } else if (retained && std::holds_alternative<UnresolvedReference>(target)) {
            throw ReferenceError("ASC shared cache footprint would bind an unavailable pad at " + pin.path());
        }
    }
}

} // namespace

void SchematicAscEncoder::cached_pins(const Record& part, const SchematicKeyPlan& keys) {
    begin("Pins");
    const auto groups = group_count(part);
    const auto pins = schematic_children(part, "Pins", "Pin");
    for (std::size_t i = 0; i != pins.size(); ++i) {
        const auto& pin = pins[i];
        begin("Pin");
        count(i);
        real(pin.number("X")); real(pin.number("Y"));
        fields(pin, {"Enabled", "Locked", "ModelSig", "Type", "Orientation"});
        value("Number", output_pin_number(pin, keys), pin);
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

void SchematicAscEncoder::cached_part(const Record& part, const SchematicKeyPlan& keys) {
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
    cached_pins(part, keys);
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
    for (const auto& [field_name, rule] : {std::pair{"ModelNote", "cached-model-note"}, {"Datasheet", "cached-symbol-datasheet"}})
        if (!std::get<std::u16string>(part.get(field_name, u"")).empty())
            notices.add(rule, "ASC omits this cached symbol field.", part, "The value stays in the model.");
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
            check_cached_pin_pads(part, pads);
            if (options_.diagnostics.report && definition != definitions.front()) {
                const auto pattern = definition.child("Pattern");
                if (!same_footprint_rows(primary, pattern, primary, pattern))
                    notices.add("cached-footprint-variants", "ASC shares the first cached footprint across symbol variants.",
                                pattern, "The separate footprint remains in the model.");
            }
            cached_part(part, keys);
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
    if (cache && options_.diagnostics.report) report_omitted_schematic_resources(*cache, notices);
}

} // namespace diptrace::detail
