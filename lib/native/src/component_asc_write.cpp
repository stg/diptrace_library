#include "asc_footprint_output.hpp"

#include <diptrace/component.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/symbol_model.hpp>

#include <algorithm>
#include <array>
#include <numbers>

namespace diptrace::component {
namespace {
using namespace diptrace::detail;
#include "generated/component_revisions.inc"

int output_revision(std::optional<int> version) {
    const auto supported = asc_write_versions();
    const auto selected = version.value_or(supported.back());
    if (std::find(supported.begin(), supported.end(), selected) == supported.end())
        throw UnsupportedFileError("component ASC output revision is not supported", "component", "asc", FormatVersion{selected}, "version");
    return selected;
}

bool current_profile(const std::optional<std::string>& application) {
    const auto supported = asc_application_versions();
    const auto selected = application ? std::string_view(*application) : supported.back();
    const auto found = std::find(supported.begin(), supported.end(), selected);
    if (found == supported.end())
        throw UnsupportedFileError("component ASC application profile is not supported", "component", "asc",
                                   FormatVersion{std::string(selected)}, "version");
    return component_asc_current_fields[static_cast<std::size_t>(found - supported.begin())];
}

class Encoder : private AscFootprintOutput {
    const int version_;

    void pin(const Record& row, const LibraryPadSlots& slots) {
        out.begin("Pin");
        count(row.ordinal());
        real(row.number("X") - frame.center.x);
        real(row.number("Y") - frame.center.y);
        fields(row, {"Enabled", "Locked", "ModelSig", "Type", "Orientation"});
        value("Number", Value{slots.pin(notices, row)}, row);
        fields(row, {"Length", "Name", "StringNumber", "ShowName", "PinNumXShift", "PinNumYShift"});
        field(row, "PinNamexShift", "PinNameXShift");
        fields(row, {"PinNameYShift", "ElectricType"});
        const auto original = row.number("NameFontSize");
        const auto size = current_fields ? original : round_integral(original);
        value("NameFontSize", size, row);
        fields(row, {"NameFontWidth", "NameFontScale"});
        value("SignalDelay", number(row, "SignalDelay", 0), row);
        value("Group", Value{local_position(notices, row, "Group", 0)}, row);
        fields(row, {"PinNumRotate", "PinNameRotate"});
        out.end();
        if (size != original) notices.add("fractional-font-size", "Destination pin font sizes are rounded to integral values.", row,
            "the source fractional size remains unchanged");
        if (boolean(row, "NameFontMono", false)) notices.add("monospaced-font", "ASC omits monospaced pin font selection.", row,
            "the source font selection remains unchanged");
    }

    void symbol_drawing(const Record& shape) {
        const auto kind = shape.integer("Type");
        const bool is_text = kind == 10;
        const auto family = is_text && shape.has("FontName") ? shape.text("FontName") : std::u16string{};
        const auto style = is_text ? library_text_style(shape, family, current_fields, false)
                                   : text::Style{6, -1, 1, false, true, {}};
        const auto lines = text_lines(shape);
        const auto angle = is_text ? number(shape, "TextAngle", 0) : 0.;
        const auto orientation = round_integral(angle / (std::numbers::pi / 2));
        if (!(orientation >= -0x1p63 && orientation < 0x1p63))
            throw std::invalid_argument("ASC symbol orientation is out of range");
        out.begin("Shape");
        count(shape.ordinal());
        fields(shape, {"Enabled", "Locked"});
        value("VectorFont", style.vector, shape);
        value("FontWidth", style.width, shape);
        value("FontScale", style.scale, shape);
        value("Orientation", static_cast<std::int64_t>(orientation), shape);
        field(shape, "Type");
        value("FontSize", style.size, shape);
        value("FontColor", is_text ? integer(shape, "FontColor", 0) : 0, shape);
        value("FontType", is_text ? integer(shape, "FontType", 0) : 0, shape);
        value("FontName", family, shape);
        out.begin("Name");
        out.text(lines.empty() ? std::u16string_view{} : std::u16string_view{lines.front()});
        out.end();
        value("Width", is_text ? .3 : number(shape, "PenWidth", .3), shape);
        const auto source = points(shape, "Points_New", true);
        if (is_text) {
            const auto box = text_bounds(shape, false, text::DrawingKind::symbol);
            const std::array corners{geometry::Point{box.left, box.top}, geometry::Point{box.right, box.bottom}};
            point_rows("Points", corners);
        } else point_rows("Points", source);
        value("TextAngle", angle, shape);
        for (const auto name : {"TextHorz", "TextVert", "TextAlign"})
            value(name, is_text ? integer(shape, name, 0) : 0, shape);
        value("LineSpacing", is_text ? number(shape, "LineSpacing", 1.2) : 1.2, shape);
        value("Group", Value{local_position(notices, shape, "Group", 0)}, shape);
        if (!source.empty()) point_rows("Points_New", source);
        if (!lines.empty()) {
            out.begin("TextLines");
            for (const auto& line : lines) { out.begin("pt"); out.text(line); out.end(); }
            out.end();
        }
        out.end();
        if (is_text) report_font_projection(notices, shape, current_fields, false);
    }

    static std::optional<geometry::Bounds> projected_symbol_text(const Record& shape, const void* encoder) {
        return static_cast<const Encoder*>(encoder)->text_bounds(shape, false, text::DrawingKind::symbol);
    }

    static std::u16string projected_pin_name(const Record& pin, const void* encoder) {
        return static_cast<const Encoder*>(encoder)->project(pin.text("Name"), pin);
    }

    void symbol_groups(const Record& part) {
        const SymbolLayoutProjection projection{{frame.center, round_four_decimals}, current_fields, false,
            projected_symbol_text, projected_pin_name, this};
        out.begin("Groups");
        if (part.child_count("Groups")) for (const auto& group : part.child("Groups").children("pt")) {
            const auto bounds = symbol_group_bounds(group, layout, projection);
            const auto center = bounds ? bounds->center() : geometry::Point{0, 0};
            out.begin("pt");
            out.boolean(group.boolean("Enabled"));
            count(group.ordinal());
            real(center.x); real(center.y);
            out.end();
        }
        out.end();
    }

    void symbol_layers(const Record& part) {
        out.begin("Layers");
        for (std::int64_t index : {0, 1}) {
            out.begin("Layer");
            value("Enabled", true, part);
            value("Number", index, part);
            for (const auto name : {"Pins", "Shapes"}) { out.begin(name); out.end(); }
            out.end();
        }
        out.end();
    }

    void part_record(const Record& part, const Record& owner, bool primary, std::int64_t folder, const LibraryPadSlots& slots) {
        frame.center = symbol_body_bounds(part).value_or(geometry::Bounds{0, 0, 0, 0}).center();
        const auto body = symbol_body_bounds(part, {frame.center, round_four_decimals});
        out.begin("Part");
        text_value(owner.text("Name"), owner);
        text_value(owner.text("RefDes"), owner);
        fields(part, {"Enabled", "PartType", "PartName", "ShowNumbers", "Type", "Number1", "Number2"});
        value("Width", body ? body->width() : 0., part);
        value("Height", body ? body->height() : 0., part);
        optional_text(part, "Value");
        field(part, "LockProperties");
        value("OriginX", part.number("Origin_X") - frame.center.x, part);
        value("OriginY", part.number("Origin_Y") - frame.center.y, part);
        field(owner, "Datasheet");
        fields(part, {"ModelType", "ModelString"});
        out.begin_text_block("ModelBody");
        if (part.child_count("ModelBody")) for (const auto& line : part.child("ModelBody").children("Line"))
            text_value(line.text("Text"), line);
        out.end();
        field(owner, "Manufacturer");
        field(owner, "CategoryName", "Component_CategoryName");
        field(owner, "CategoryIndex", "Component_CategoryIndex");
        classifications(owner, "Component_CategoryTypes", "CategoryType", primary);
        value("SubfolderIndex", Value{folder}, owner);
        verification(part);
        suppliers(owner, primary);
        if (primary && owner.child_count("Suppliers")) report_supplier_omissions(notices, owner.child("Suppliers"));
        out.begin("Pins");
        if (part.child_count("Pins")) for (const auto& row : part.child("Pins").children("Pin")) pin(row, slots);
        out.end();
        out.begin("Shapes");
        if (part.child_count("Shapes")) for (const auto& row : part.child("Shapes").children("Shape")) symbol_drawing(row);
        out.end();
        symbol_groups(part);
        symbol_layers(part);
        user_fields(owner, primary);
        out.end();
    }

    void internal_connections(const Record& value, const LibraryPadSlots& slots) {
        out.begin("InternalConnections");
        if (value.child_count("InternalConnections"))
            for (const auto& pair : value.child("InternalConnections").children("IntCon")) {
                if (std::holds_alternative<UnresolvedReference>(pair.get("Pad1"))
                        || std::holds_alternative<UnresolvedReference>(pair.get("Pad2"))) {
                    notices.add("unresolved-internal-connection", "An internal connection with an unavailable pad is omitted.", pair,
                        "the source connection and missing selection remain editable");
                    continue;
                }
                out.begin("IntCon");
                out.integer(slots.position(pair.integer("X")));
                out.integer(slots.position(pair.integer("Y")));
                out.end();
            }
        out.end();
    }

    void attachment_record(const Record& p, bool present, const LibraryPadSlots& slots) {
        frame = present ? library_asc_frame(p) : LibraryFrame{};
        out.begin("Pattern");
        text_value(p.text("Name"), p);
        fields(p, {"Type", "VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4"});
        internal_connections(p, slots);
        fields(p, {"Number1", "Number2", "Spacing1", "Spacing2", "VariableParameter5", "Spacing3", "LockProperties", "PatternOrientation"});
        value("Width", present ? frame.width : 0., p);
        value("Height", present ? frame.height : 0., p);
        fields(p, {"PadWidth", "PadHeight", "PadShape", "SurfacePad", "PadHole", "PadHoleH", "PadHoleType"});
        const auto contour = points(p, "PadPoints");
        point_rows("PadPoints", contour);
        point_rows("PadPoints_New", contour);
        field(p, "PadShape_New", "PadShape");
        value("PadAngle", 0., p);
        fields(p, {"PadShape_X", "PadShape_Y", "PadCorner"});
        field(p, "PadWidth_New", "PadWidth");
        field(p, "PadHeight_New", "PadHeight");
        pad_terminals(p);
        fields(p, {"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State", "CustomSwell_New", "CustomShrink_New",
            "PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"});
        mask_segments(p);
        value("OriginX", p.number("OriginX") - frame.center.x, p);
        value("OriginY", p.number("OriginY") - frame.center.y, p);
        for (const auto suffix : {"Cross", "Circle", "Common", "Courtyard"})
            field(p, std::string("Origin_") + suffix, std::string("Origin") + suffix);
        fields(p, {"Name_Description", "Name_Unique", "RecoveryCode", "RecoveryCode_Generator", "RecoveryCode_Model"});
        field(p, "Manufacturer", "Pattern_Manufacturer");
        groups(p);
        pads(p, slots);
        drawings(p);
        holes(p);
        layers(p, slots);
        user_fields(p);
        dimensions(p, slots);
        model(p);
        field(p, "Mounting");
        field(p, "CategoryName", "Pattern_CategoryName");
        field(p, "CategoryIndex", "Pattern_CategoryIndex");
        classifications(p, "Pattern_CategoryTypes", "CategoryType");
        possible_names(p);
        out.end();
        for (const auto name : {"Datasheet", "RefDes"})
            if (p.has(name) && !p.text(name).empty())
                notices.add(name == std::string_view("Datasheet") ? "footprint-datasheet" : "footprint-default-reference",
                            "ASC omits this attached footprint property.", p, "the source property remains editable");
        report_library_omissions(notices, p, false);
    }

public:
    Encoder(const AscOutputContext& options, std::ostream* stream)
        : AscFootprintOutput(options, current_profile(options.target_application), true, stream),
          version_(output_revision(options.version)) {}

    std::u16string encode(const Document& document) {
        if (document.schema() != schema()) throw std::invalid_argument("ASC output requires the component authoring schema");
        document.validate();
        const auto library = document.root().child("Library");
        out.begin("Source");
        out.text(u"DipTrace-ElementLibrary");
        out.integer(version_);
        out.end();
        out.begin("Library");
        fields(library, {"Name", "Hint"});
        out.begin("Subfolders");
        const auto folder_count = library.child_count("Subfolders") ? library.child("Subfolders").child_count("Folder") : 0;
        if (library.child_count("Subfolders")) for (const auto& folder : library.child("Subfolders").children("Folder")) {
            out.begin("Subfolder"); text_value(folder.text("Name"), folder); out.end();
        }
        out.end();
        categories(library);
        out.begin("Components");
        if (library.child_count("Components")) for (const auto& entry : library.child("Components").children("Component")) {
            out.begin("Component");
            const auto folder = local_position(notices, entry, "Folder", 0, folder_count);
            const bool has_footprint = entry.child_count("Pattern") != 0;
            const auto pattern = has_footprint ? entry.child("Pattern") : empty_footprint();
            const LibraryPadSlots slots(entry, pattern.child_count("Pads") ? pattern.child("Pads").child_count("Pad") : 0);
            bool primary = true;
            for (const auto& part : entry.child("Parts").children("Part")) {
                part_record(part, entry, primary, folder, slots);
                primary = false;
            }
            attachment_record(pattern, has_footprint, slots);
            out.end();
        }
        out.end();
        out.end();
        out.library_end();
        return finish_output();
    }
};
} // namespace

std::span<const int> asc_write_versions() { return component_asc_output_versions; }
std::span<const std::string_view> asc_application_versions() { return component_asc_applications; }

static std::u16string render_asc(const Document& document, const AscOutputContext& context, std::ostream* stream) {
    try { return Encoder(context, stream).encode(document); }
    catch (const std::exception& error) {
        if (auto* report = context.diagnostics.report)
            report->notices.push_back({"export-failed", "asc", error.what(), {}, "Discard any incomplete output.",
                Severity::error, Operation::export_, context.diagnostics.file, context.diagnostics.label});
        throw;
    }
}
std::u16string write_asc(const Document& document, const AscOutputContext& context) {
    return render_asc(document, context, nullptr);
}
void write_asc_to(std::ostream& stream, const Document& document, const AscOutputContext& context) {
    (void)render_asc(document, context, &stream);
}
} // namespace diptrace::component
