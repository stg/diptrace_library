#include "binary_footprint_output.hpp"
#include "component_symbol_output.hpp"

#include <diptrace/component.hpp>
#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/symbol_model.hpp>

#include <algorithm>

namespace diptrace::component {
namespace {
using namespace diptrace::detail;
#include "generated/component_revisions.inc"

constexpr int eli_compact_symbol_members_since = 33;
constexpr int eli_compact_dimensions_since = 33;

class Encoder : private BinaryFootprintOutput {
    int version_;
    geometry::Point symbol_center_{};
    Document default_library_ = new_library();
    Record default_footprint_ = default_library_.create(new_pattern());

    bool saves_inactive_symbol_members() const { return version_ < eli_compact_symbol_members_since; }

    void internal_connections(const Record& pattern, const LibraryFootprintSlots& slots) {
        if (!pattern.child_count("InternalConnections")) { count(0); return; }
        const auto rows = pattern.child("InternalConnections").children("IntCon");
        const auto available = [](const Record& pair) {
            return !std::holds_alternative<UnresolvedReference>(pair.get("Pad1"))
                && !std::holds_alternative<UnresolvedReference>(pair.get("Pad2"));
        };
        count(static_cast<std::size_t>(std::count_if(rows.begin(), rows.end(), available)));
        for (const auto& pair : rows) {
            if (available(pair)) {
                out.integer(integral(Value{slots.position(pair.integer("X"))}));
                out.integer(integral(Value{slots.position(pair.integer("Y"))}));
            }
            else notice("unresolved-internal-connection", "An internal connection with an unavailable pad is omitted.", pair,
                "the source connection and missing selection remain editable");
        }
    }

    void footprint(const std::optional<Record>& attachment, const Record& part, geometry::Point symbol_center,
                   const LibraryFootprintSlots& slots) {
        const auto& pattern = attachment ? *attachment : default_footprint_;
        // An absent attachment has zero size, including the generated payloads
        // for secondary parts. An authored footprint uses its own body frame.
        // Calculate the compatibility size from the geometry the reader will
        // receive. Rounding the live envelope alone can change it on resave.
        const auto frame = footprint_frame(pattern);
        internal_connections(pattern, slots);
        integers(pattern, {"Type"});
        flags(pattern, {"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4"});
        integers(pattern, {"Number1", "Number2"});
        numbers(pattern, {"Spacing1", "Spacing2"});
        flags(pattern, {"VariableParameter5"});
        numbers(pattern, {"Spacing3"});
        flags(pattern, {"LockProperties"});
        integers(pattern, {"PatternOrientation"});
        out.number(attachment ? frame.width : 0.);
        out.number(attachment ? frame.height : 0.);
        numbers(pattern, {"PadWidth", "PadHeight"});
        integers(pattern, {"PadShape"});
        flags(pattern, {"SurfacePad"});
        numbers(pattern, {"PadHole", "PadHoleH"});
        integers(pattern, {"PadHoleType"});
        optional_text(pattern, "Name");
        out.number(position(pattern.number("OriginX"), true));
        out.number(position(pattern.number("OriginY"), false));
        out.number(part.number("Origin_X") - symbol_center.x);
        out.number(part.number("Origin_Y") - symbol_center.y);
        points(pattern, "PadPoints");
        flags(pattern, {"OriginCross", "OriginCircle"});
        integers(pattern, {"OriginCommon", "OriginCourtyard"});
        texts(pattern, {"Name_Description", "Name_Unique", "RecoveryCode"});
        flags(pattern, {"RecoveryCode_Generator", "RecoveryCode_Model"});
        texts(pattern, {"Pattern_Manufacturer"});
        numbers(pattern, {"PadCorner", "PadShape_X", "PadShape_Y"});
        terminals(pattern);
        integers(pattern, {"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State"});
        numbers(pattern, {"CustomSwell_New", "CustomShrink_New", "PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"});
        segments(pattern);
        const auto save_disabled_dimensions = version_ < eli_compact_dimensions_since;
        if (attachment) physical_arrays(pattern, save_disabled_dimensions, slots);
        else physical_arrays(pattern, save_disabled_dimensions);
        physical_groups(pattern);
        user_fields(pattern);
        model(pattern);
        integers(pattern, {"Mounting"});
        texts(pattern, {"Pattern_CategoryName"});
        integers(pattern, {"Pattern_CategoryIndex"});
        classifications(pattern, "Pattern_CategoryTypes");
        possible_names(pattern);

        for (const auto name : {"Datasheet", "RefDes"})
            if (pattern.has(name) && !pattern.text(name).empty())
                notice(name == std::string_view("Datasheet") ? "footprint-datasheet" : "footprint-default-reference",
                    "ELI omits this attached footprint property.", pattern, "the source property remains editable");
        report_library_omissions(notices, pattern, false);
    }

    void pins(const Record& part, const LibraryFootprintSlots& slots, std::size_t group_count) {
        const auto rows = component_symbol_members(part, "Pins", "Pin", saves_inactive_symbol_members(), notices);
        count(rows.size());
        for (const auto& pin : rows) {
            const auto coordinates = library_pin_in_symbol_frame(
                {pin.number("X"), pin.number("Y")}, pin.boolean("Enabled"), symbol_center_);
            flags(pin, {"Enabled"});
            integers(pin, {"Type", "Orientation"});
            out.integer(integral(Value{slots.pin(notices, pin)}));
            out.number(coordinates.x);
            out.number(coordinates.y);
            numbers(pin, {"Length"});
            texts(pin, {"Name", "StringNumber"});
            flags(pin, {"ShowName"});
            numbers(pin, {"PinNumXShift", "PinNumYShift", "PinNameXShift", "PinNameYShift"});
            integers(pin, {"PinNumRotate", "PinNameRotate", "ElectricType"});
            flags(pin, {"Locked"});
            texts(pin, {"ModelSig"});
            const auto size = pin.number("NameFontSize"), rounded = round_integral(size);
            out.integer(integral(Value{rounded}));
            numbers(pin, {"NameFontWidth", "NameFontScale"});
            out.number(number(pin, "SignalDelay", 0));
            out.integer(link(pin, "Group", 0, group_count));
            const auto mono = boolean(pin, "NameFontMono", false);
            if (extended_fonts) {
                out.boolean(mono);
                out.number(size);
            } else {
                if (size != rounded) notice("fractional-font-size", "Destination pin font sizes are rounded to integral values.", pin,
                    "the source fractional size remains unchanged");
                if (mono) notice("monospaced-font", "Destination omits monospaced pin font selection.", pin,
                    "the source font selection remains unchanged");
            }
        }
    }

    void drawings(const Record& part, std::size_t group_count) {
        const auto rows = component_symbol_members(part, "Shapes", "Shape", saves_inactive_symbol_members(), notices);
        count(rows.size());
        for (const auto& shape : rows) {
            const bool is_text = shape.integer("Type") == 10;
            const auto size = is_text ? number(shape, "FontSize", 6) : 6.;
            flags(shape, {"Enabled"});
            integers(shape, {"Type"});
            out.integer(integral(Value{round_integral(size)}));
            color(integer(shape, "FontColor", 0), shape);
            out.integer(integral(Value{is_text ? integer(shape, "FontType", 0) : 0}));
            out.text(shape.has("FontName") ? shape.text("FontName") : std::u16string{});
            out.number(is_text ? .3 : number(shape, "PenWidth", .3));
            const auto vertices = shape.child_count("Points_New")
                ? shape.child("Points_New").children("pt") : std::vector<Record>{};
            count(vertices.size());
            for (const auto& vertex : vertices) {
                out.number(vertex.number("X") - symbol_center_.x);
                out.number(vertex.number("Y") - symbol_center_.y);
            }
            flags(shape, {"Locked"});
            out.boolean(!is_text || boolean(shape, "VectorFont", true));
            out.number(is_text ? number(shape, "FontWidth", -1) : -1.);
            out.number(is_text ? number(shape, "FontScale", 1) : 1.);
            out.number(is_text ? number(shape, "TextAngle", 0) : 0.);
            for (const auto name : {"TextHorz", "TextVert", "TextAlign"})
                out.integer(integral(Value{is_text ? integer(shape, name, 0) : 0}));
            out.number(is_text ? number(shape, "LineSpacing", 1.2) : 1.2);
            text_lines(shape);
            out.integer(link(shape, "Group", 0, group_count));
            if (is_text) report_font_projection(notices, shape, extended_fonts, extended_fonts);
            if (extended_fonts) {
                out.boolean(is_text && boolean(shape, "FontMono", false));
                out.number(size);
            }
        }
    }

    void symbol_groups(const Record& part) {
        const auto rows = part.child_count("Groups") ? std::optional{part.child("Groups")} : std::nullopt;
        count(rows ? rows->child_count("pt") : 0);
        if (!rows) return;
        for (const auto& group : rows->children("pt")) {
            out.boolean(group.boolean("Enabled"));
            out.integer(integral(Value{static_cast<std::int64_t>(group.ordinal())}));
            const auto bounds = symbol_group_bounds(group, layout,
                {.fractional_fonts = extended_fonts, .monospaced = extended_fonts});
            const auto p = bounds ? bounds->center() : symbol_center_;
            out.number(p.x - symbol_center_.x);
            out.number(p.y - symbol_center_.y);
        }
    }

    void metadata(const Record& part, const Record& component, bool primary, bool shares_entry_header, std::int64_t folder) {
        symbol_groups(part);
        user_fields(component_symbol_user_fields_owner(notices, part, component, primary));
        integers(part, {"ModelType"});
        texts(part, {"ModelString"});
        const auto body = part.child_count("ModelBody") ? std::optional{part.child("ModelBody")} : std::nullopt;
        count(body ? body->child_count("Line") : 0);
        if (body) for (const auto& line : body->children("Line")) texts(line, {"Text"});
        out.integer(integral(Value{folder}));
        verification(part);
        out.text(component_symbol_description(part, component, "Datasheet", primary, shares_entry_header));
        out.text(component_symbol_description(part, component, "Manufacturer", primary, shares_entry_header));
        out.text(primary ? component.text("Component_CategoryName") : std::u16string{});
        out.integer(integral(primary ? component.get("Component_CategoryIndex") : Value{std::int64_t{-1}}));
        if (primary) classifications(component, "Component_CategoryTypes"); else count(0);
        const auto supplier_record = primary && component.child_count("Suppliers")
            ? std::optional{component.child("Suppliers")} : std::nullopt;
        if (supplier_record) report_supplier_omissions(notices, *supplier_record);
        supplier(supplier_record);
    }

    void symbol_part(const Record& entry, const Record& part, bool primary, std::int64_t folder, const LibraryFootprintSlots& slots) {
        const auto bounds = symbol_body_bounds(part);
        const auto symbol_center = bounds ? bounds->center() : geometry::Point{0, 0};
        const auto saved_body = symbol_body_bounds(part, {symbol_center, round_four_decimals});
        flags(part, {"Enabled"});
        integers(part, {"PartType"});
        texts(part, {"PartName"});
        integers(part, {"ShowNumbers", "Type", "Number1", "Number2"});
        out.number(saved_body ? saved_body->width() : 0.);
        out.number(saved_body ? saved_body->height() : 0.);
        const auto [name, refdes, shares_entry_header] = component_symbol_header(notices, part, entry, primary);
        report_primary_symbol_description(notices, part, primary);
        out.text(name);
        out.text(refdes);
        texts(part, {"Value"});
        flags(part, {"LockProperties"});
        const auto attachment = primary && entry.child_count("Pattern")
            ? std::optional{entry.child("Pattern")} : std::nullopt;
        footprint(attachment, part, symbol_center, slots);
        symbol_center_ = symbol_center;
        const auto group_count = part.child_count("Groups") ? part.child("Groups").child_count("pt") : 0;
        pins(part, slots, group_count);
        drawings(part, group_count);
        metadata(part, entry, primary, shares_entry_header, folder);
    }

public:
    Encoder(int version, const EliOutputContext& context, std::ostream* stream)
        : BinaryFootprintOutput(context.diagnostics, "eli", context.text_layout.get(),
              version >= eli_drawing_pad_links_since, version >= eli_extended_fonts_since, stream), version_(version) {}

    std::vector<std::uint8_t> encode(const Document& document) {
        if (document.schema() != schema()) throw std::invalid_argument("ELI output requires the component authoring schema");
        document.validate();
        const auto library = document.root().child("Library");
        write_binary_header(out, Format::eli, version_);
        texts(library, {"Name", "Hint"});
        if (extended_fonts) write_revision_token();
        if (library.child_count("Categories")) write_categories(out, library.child("Categories")); else count(0);
        const auto folders = library.child_count("Subfolders") ? std::optional{library.child("Subfolders")} : std::nullopt;
        const auto folder_count = folders ? folders->child_count("Folder") : 0;
        count(folder_count);
        if (folders) for (const auto& folder : folders->children("Folder")) texts(folder, {"Name"});
        const auto entries = library.child_count("Components") ? std::optional{library.child("Components")} : std::nullopt;
        count(entries ? entries->child_count("Component") : 0);
        if (entries) for (const auto& entry : entries->children("Component")) {
            const auto pattern = entry.child_count("Pattern") ? std::optional{entry.child("Pattern")} : std::nullopt;
            // Two slots are reserved for the boundary rows.
            const LibraryFootprintSlots slots(pattern.value_or(Record{}), entry,
                {.max_slots = max_array_count - 2, .inactive_pins = saves_inactive_symbol_members(),
                 .inactive_dimensions = version_ < eli_compact_dimensions_since});
            const auto parts = entry.child("Parts");
            count(parts.child_count("Part"));
            bool primary = true;
            for (const auto& part : parts.children("Part")) {
                symbol_part(entry, part, primary, component_symbol_folder(notices, entry, part, primary, folder_count),
                    slots);
                primary = false;
            }
        }
        return std::move(out).finish();
    }
};
} // namespace

std::span<const int> eli_write_versions() { return eli_output_versions; }
int eli_default_write_version() noexcept { return eli_default_output_version; }

static std::vector<std::uint8_t> encode_eli(const Document& document, const EliOutputContext& context, std::ostream* stream) {
    try {
        const auto version = context.version.value_or(eli_default_write_version());
        const auto versions = eli_write_versions();
        if (std::find(versions.begin(), versions.end(), version) == versions.end())
            throw UnsupportedFileError("ELI output revision is not supported", "component", "eli", FormatVersion{version}, "version");
        return Encoder(version, context, stream).encode(document);
    } catch (const std::exception& error) {
        if (auto* report = context.diagnostics.report)
            report->notices.push_back({"export-failed", "eli", error.what(), {}, "output was not produced", Severity::error,
                Operation::export_, context.diagnostics.file, context.diagnostics.label});
        throw;
    }
}

std::vector<std::uint8_t> write_eli(const Document& document, const EliOutputContext& context) {
    return encode_eli(document, context, nullptr);
}

void write_eli_to(std::ostream& stream, const Document& document, const EliOutputContext& context) {
    (void)encode_eli(document, context, &stream);
}
} // namespace diptrace::component
