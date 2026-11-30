#include "component_input.hpp"

#include <diptrace/component.hpp>
#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/binary_footprint_input.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/symbol_model.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace diptrace::component {
namespace {
using namespace diptrace::detail;
#include "generated/component_revisions.inc"

constexpr std::string_view entry_type = "LibraryComponent";
constexpr std::string_view part_type = "LibraryPart";
constexpr std::string_view pin_type = "LibraryPin";
constexpr std::string_view shape_type = "LibrarySymbolDrawing";
constexpr std::string_view footprint_type = "Pattern";

void include_symbol_bounds(std::optional<geometry::Bounds>& bounds, std::optional<geometry::Bounds> extra) {
    if (extra) bounds = bounds ? bounds->united(*extra) : extra;
}

class Decoder : private BinaryFootprintInput {
    int version_;
    const Diagnostics& diagnostics_;
    std::optional<Node> catalogue_;
    ComponentSlots folders_;

    void notice(std::string_view rule, std::string_view message, std::int64_t key) {
        if (auto* report = diagnostics_.report)
            report->notices.push_back({std::string(rule), "eli", std::string(message) + " " + std::to_string(key), {},
                "The original selector remains available in the model.", Severity::warning, Operation::import_,
                diagnostics_.file, diagnostics_.label});
    }
    std::optional<Node> collection(std::optional<Node> owner, std::string_view type, std::string_view kind) {
        if (!owner) return {};
        return append(type, owner, kind);
    }
    void bind_position(Node source, std::string_view type, std::string_view role, std::int64_t key,
                       const ComponentSlots& slots, std::int64_t lowest = 0, bool preserve_inactive = true) {
        if (bind_component_slot(*this, source, type, role, key, slots, lowest, preserve_inactive))
            notice("unresolved-local-reference", role, key);
    }
    void read_footprint_parameters(std::optional<Node> footprint, std::optional<Node> part, std::u16string* name_probe = nullptr) {
        integers(footprint_type, footprint, {"Type"});
        flags(footprint_type, footprint, {"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4"});
        integers(footprint_type, footprint, {"Number1", "Number2"});
        numbers(footprint_type, footprint, {"Spacing1", "Spacing2"});
        flags(footprint_type, footprint, {"VariableParameter5"});
        numbers(footprint_type, footprint, {"Spacing3"});
        flags(footprint_type, footprint, {"LockProperties"});
        integers(footprint_type, footprint, {"PatternOrientation"});
        source_size = {input.number(), input.number()};
        numbers(footprint_type, footprint, {"PadWidth", "PadHeight"});
        integers(footprint_type, footprint, {"PadShape"});
        flags(footprint_type, footprint, {"SurfacePad"});
        numbers(footprint_type, footprint, {"PadHole", "PadHoleH"});
        integers(footprint_type, footprint, {"PadHoleType"});
        auto name = text();
        if (name_probe) { *name_probe = std::move(name); return; }
        if (footprint) update(footprint_type, *footprint, {{"Name", std::move(name)}});
        numbers(footprint_type, footprint, {"OriginX", "OriginY"});
        numbers(part_type, part, {"Origin_X", "Origin_Y"});
        (void)points(footprint, "PadPoints");
        if (!features.physical_geometry) {
            for (const auto kind : {"PadMask_TopSegments", "PadMask_BotSegments"})
                (void)collection(footprint, "PasteSegments", kind);
            return;
        }
        flags(footprint_type, footprint, {"OriginCross", "OriginCircle"});
        const auto origin = input.integer();
        if (footprint) update(footprint_type, *footprint, {{"OriginCommon", std::int64_t{origin == 2 ? 1 : origin}}});
        integers(footprint_type, footprint, {"OriginCourtyard"});
        texts(footprint_type, footprint, {"Name_Description", "Name_Unique", "RecoveryCode"});
        flags(footprint_type, footprint, {"RecoveryCode_Generator", "RecoveryCode_Model"});
        texts(footprint_type, footprint, {"Pattern_Manufacturer"});
        numbers(footprint_type, footprint, {"PadCorner", "PadShape_X", "PadShape_Y"});
        terminals(footprint);
        integers(footprint_type, footprint, {"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State"});
        numbers(footprint_type, footprint, {"CustomSwell_New", "CustomShrink_New",
            "PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"});
        segments(footprint);
    }
    ComponentSlots read_groups(std::optional<Node> owner, std::string_view kind, unsigned legacy_members, bool filter_disabled) {
        const auto group_collection = collection(owner, "PatternLocalGroups", kind);
        const auto count = input.count("groups");
        ComponentSlots groups;
        if (features.physical_geometry && group_collection) groups.resize(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            const bool enabled = input.boolean();
            (void)input.integer();
            if (features.physical_geometry) {
                (void)input.number(); (void)input.number();
                if (group_collection && (enabled || !filter_disabled))
                    groups[i] = append("PatternLocalGroup", group_collection, "pt", {{"Enabled", enabled}});
            } else for (unsigned j = 0; j < legacy_members; ++j) {
                const auto members = input.count("obsolete group members");
                (void)input.take(static_cast<std::size_t>(members) * 3);
            }
        }
        return groups;
    }
    bool read_users(std::optional<Node> owner) {
        const auto fields = collection(owner, "UserFields", "UserFields");
        const auto count = input.count("user fields");
        for (std::uint32_t i = 0; i < count; ++i) {
            auto name = text(), value = text();
            const auto type = input.integer();
            if (fields) (void)append("UserField", fields, "UserField",
                {{"Name", std::move(name)}, {"Value", std::move(value)}, {"Type", std::int64_t{type}}});
        }
        return count != 0;
    }
    void read_classifications(std::optional<Node> owner, std::string_view kind, bool logical, std::optional<Node> category = {}) {
        const auto rows = collection(owner, logical ? "LibraryClassifications" : "Classifications", kind);
        if (version_ < eli_catalogues_since) return;
        const auto count = input.count("classifications");
        for (std::uint32_t i = 0; i < count; ++i) {
            auto name = text(), subtype = text();
            const auto key = input.integer(), subkey = input.integer();
            if (!rows) continue;
            if (logical) {
                const auto row = append("LibraryClassification", rows, "CategoryType");
                const auto chosen = select_catalogue_entry(*this, row, "TypeDefinition", category, "Type", key, std::move(name));
                (void)select_catalogue_entry(*this, row, "SubTypeDefinition", chosen, "Subtype", subkey, std::move(subtype));
            } else (void)append("CategoryType", rows, "CategoryType", {{"Type", std::move(name)},
                {"SubType", std::move(subtype)}, {"TypeIndex", std::int64_t{key}}, {"SubTypeIndex", std::int64_t{subkey}}});
        }
    }
    bool read_footprint(std::optional<Node> footprint, std::optional<Node> part) {
        const auto connections = collection(footprint, "InternalConnections", "InternalConnections");
        const auto connection_count = input.count("internal pad connections");
        std::vector<std::pair<Node, std::array<std::int32_t, 2>>> pairs;
        if (connections) pairs.reserve(connection_count);
        for (std::uint32_t i = 0; i < connection_count; ++i) {
            const std::array keys{input.integer(), input.integer()};
            if (connections) pairs.emplace_back(append("PatternInternalConnection", connections, "IntCon"), keys);
        }
        read_footprint_parameters(footprint, part);
        const auto occupied = read_pads(footprint);
        const auto graphics = read_footprint_graphics(footprint);
        const auto groups = read_groups(footprint, "Pattern_Groups", 3, false);
        const auto fields = read_users(footprint);
        const auto model = read_library_model(footprint);
        if (version_ >= eli_catalogues_since) {
            integers(footprint_type, footprint, {"Mounting"});
            texts(footprint_type, footprint, {"Pattern_CategoryName"});
            integers(footprint_type, footprint, {"Pattern_CategoryIndex"});
        }
        read_classifications(footprint, "Pattern_CategoryTypes", false);
        const auto names = collection(footprint, "PossibleNames", "PossibleNames");
        if (version_ >= eli_catalogues_since) for (auto count = input.count("possible names"); count; --count) {
            auto name = text();
            if (names) (void)append("PossibleName", names, "PossibleName", {{"Name", std::move(name)}});
        }
        if (footprint) {
            std::vector<Node> enabled_groups;
            enabled_groups.reserve(groups.size());
            for (const auto group : groups) enabled_groups.push_back(group.value());
            bind_local_footprint(*this, *this, enabled_groups);
            for (const auto& [pair, keys] : pairs) {
                bind_position(pair, "PatternInternalConnection", "Pad1", keys[0], pads);
                bind_position(pair, "PatternInternalConnection", "Pad2", keys[1], pads);
            }
            center_library_footprint(*this, *footprint, *this);
        }
        return occupied || graphics || fields || model || connection_count != 0;
    }
    void read_attachment(Node owner, Node part, bool primary) {
        if (!primary) { (void)read_footprint({}, part); return; }
        clear();
        const auto start = input;
        const auto links = input.count("internal pad connections");
        bool meaningful = links != 0;
        if (!meaningful) {
            std::u16string name;
            read_footprint_parameters({}, {}, &name);
            meaningful = !name.empty();
        }
        input = start;
        // Only an unnamed attachment without connections needs a body probe.
        // The cursor is borrowed. No temporary records or payload copies exist.
        if (!meaningful && !read_footprint({}, part)) return;
        input = start;
        (void)read_footprint(append(footprint_type, owner, "Pattern"), part);
    }
    void read_part_header(Node entry, Node part, bool primary) {
        flags(part_type, part, {"Enabled"});
        integers(part_type, part, {"PartType"});
        texts(part_type, part, {"PartName"});
        integers(part_type, part, {"ShowNumbers", "Type", "Number1", "Number2"});
        (void)input.number(); (void)input.number(); // Body size is derived from current geometry.
        texts(entry_type, primary ? std::optional<Node>{entry} : std::nullopt, {"Name", "RefDes"});
        texts(part_type, part, {"Value"});
        flags(part_type, part, {"LockProperties"});
    }
    struct GroupLink { Node source; std::string_view type; std::int32_t slot; };
    struct Symbol {
        std::vector<GroupLink> groups;
        std::optional<geometry::Bounds> bounds;
    };
    void read_pins(Node part, Symbol& symbol) {
        const auto pins = append("LibraryPins", part, "Pins");
        const auto count = input.count("symbol pins");
        for (std::uint32_t i = 0; i < count; ++i) {
            const bool enabled = input.boolean();
            const auto type = input.integer(), orientation = input.integer(), pad = input.integer();
            const auto x = input.number(), y = input.number();
            std::optional<Node> pin;
            if (enabled) {
                const std::array fields{NamedValue{"Type", std::int64_t{type}},
                    NamedValue{"Orientation", std::int64_t{orientation}}, NamedValue{"X", x}, NamedValue{"Y", y}};
                pin = append(pin_type, pins, "Pin", fields);
            }
            numbers(pin_type, pin, {"Length"});
            texts(pin_type, pin, {"Name", "StringNumber"});
            flags(pin_type, pin, {"ShowName"});
            numbers(pin_type, pin, {"PinNumXShift", "PinNumYShift", "PinNameXShift", "PinNameYShift"});
            if (version_ >= eli_pin_label_rotation_since) integers(pin_type, pin, {"PinNumRotate", "PinNameRotate"});
            integers(pin_type, pin, {"ElectricType"});
            flags(pin_type, pin, {"Locked"});
            texts(pin_type, pin, {"ModelSig"});
            integers(pin_type, pin, {"NameFontSize"});
            numbers(pin_type, pin, {"NameFontWidth", "NameFontScale"});
            const auto delay = version_ >= eli_pin_signal_delay_since ? input.number() : 0.;
            const auto group = features.physical_geometry ? input.integer() : -1;
            if (features.extended_fonts) {
                flags(pin_type, pin, {"NameFontMono"});
                numbers(pin_type, pin, {"NameFontSize"});
            }
            if (pin) {
                update(pin_type, *pin, {{"SignalDelay", delay}});
                bind_position(*pin, pin_type, "Pad", pad, pads, 1);
                if (group >= 0) symbol.groups.push_back({*pin, pin_type, group});
                include_symbol_bounds(symbol.bounds, geometry::Bounds{x, y, x, y});
            }
        }
    }
    void read_drawings(Node part, Symbol& symbol) {
        const auto drawings = append("LibrarySymbolDrawings", part, "Shapes");
        for (auto count = input.count("symbol drawings"); count; --count) {
            const auto enabled = input.boolean();
            const auto orientation = features.physical_geometry ? 0 : input.integer();
            std::int64_t type = input.integer();
            auto font_size = static_cast<double>(input.integer());
            const auto color = input.color();
            const auto font_type = input.integer();
            auto font = text();
            std::u16string old_line;
            if (!features.physical_geometry) old_line = text();
            const auto pen = input.number();
            auto vertices = points({}, {}, enabled);
            const auto locked = input.boolean(), vector_font = input.boolean();
            const auto font_width = input.number(), font_scale = input.number();
            const auto angle = features.physical_geometry ? input.number() : orientation * std::numbers::pi / 2.;
            const auto horizontal = features.physical_geometry ? input.integer() : -1;
            const auto vertical = features.physical_geometry ? input.integer() : -1;
            const auto align = features.physical_geometry ? input.integer() : -1;
            const auto spacing = features.physical_geometry ? input.number() : 1.2;
            const bool is_text = type == 10;
            std::optional<Node> shape, lines;
            if (enabled) {
                if (!features.physical_geometry) expand_legacy_symbol_drawing(type, vertices, orientation);
                shape = append(shape_type, drawings, "Shape", {{"Type", type}, {"Enabled", true}, {"Locked", locked}});
                const auto points_node = append("Points", shape, "Points_New");
                for (const auto point : vertices) (void)append("Point", points_node, "pt", {{"X", point.x}, {"Y", point.y}});
                include_symbol_bounds(symbol.bounds, symbol_drawing_bounds(type, vertices));
                lines = append("TextLines", shape, "TextLine");
            }
            const auto line_count = features.physical_geometry ? input.count("symbol text lines") : 1u;
            for (std::uint32_t i = 0; i < line_count; ++i) {
                auto value = features.physical_geometry ? text() : std::move(old_line);
                if (lines && (is_text || line_count != 1 || !value.empty()))
                    (void)append("TextLine", lines, "pt", {{"Text", std::move(value)}});
            }
            const auto group = features.physical_geometry ? input.integer() : -1;
            const auto mono = features.extended_fonts && input.boolean();
            if (features.extended_fonts) font_size = input.number();
            if (!shape) continue;
            if (group >= 0) symbol.groups.push_back({*shape, shape_type, group});
            if (is_text) update(shape_type, *shape, {{"FontSize", font_size}, {"FontColor", std::int64_t{color}},
                {"UserField", std::int64_t{font_type}}, {"FontName", std::move(font)}, {"VectorFont", vector_font},
                {"FontWidth", font_width}, {"FontScale", font_scale}, {"FontMono", mono}, {"TextAngle", angle},
                {"TextHorz", std::int64_t{horizontal}}, {"TextVert", std::int64_t{vertical}},
                {"TextAlign", std::int64_t{align}}, {"LineSpacing", spacing}});
            else update(shape_type, *shape, {{"PenWidth", pen}});
        }
    }
    void read_metadata(Node entry, Node part, const Symbol& symbol, bool primary) {
        const auto owner = primary ? std::optional<Node>{entry} : std::nullopt;
        const auto groups = read_groups(part, "Groups", 2, true);
        for (const auto& member : symbol.groups) bind_position(member.source, member.type, "Group", member.slot, groups, 0, false);
        (void)read_users(owner);
        integers(part_type, part, {"ModelType"});
        update(part_type, part, {{"ModelString", text(3)}});
        const auto lines = append("ModelBody", part, "ModelBody");
        for (auto count = input.count("simulation model lines"); count; --count)
            (void)append("ModelLine", lines, "Line", {{"Text", text(3)}});
        const auto folder = input.integer();
        if (owner) bind_position(entry, entry_type, "Folder", folder, folders_);
        Tuple verification(7, Value{false});
        const auto count = input.count("verification states");
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto checked = input.boolean();
            if (i < verification.size()) verification[i] = checked;
        }
        update(part_type, part, {{"Verification", std::move(verification)}});
        auto datasheet = text(3);
        if (owner) update(entry_type, entry, {{"Datasheet", std::move(datasheet)}});
        std::optional<Node> category;
        if (version_ >= eli_catalogues_since) {
            texts(entry_type, owner, {"Manufacturer"});
            auto label = text();
            const auto key = input.integer();
            if (owner) category = select_catalogue_entry(*this, entry, "Category", catalogue_, "Category", key, std::move(label), entry_type);
        }
        read_classifications(owner, "Component_CategoryTypes", true, category);
        const auto supplier = collection(owner, "Suppliers", "Suppliers");
        if (version_ >= eli_supplier_details_since)
            texts("Suppliers", supplier, {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"});
        else if (supplier) update("Suppliers", *supplier, {{"PartNumber", u""}, {"Manufacturer", u""}, {"Pattern", u""},
            {"Supplier", u""}, {"Currency", u""}});
    }

public:
    Decoder(std::span<const std::uint8_t> bytes, std::size_t body_offset, int version, const EliInputContext& context)
        : BinaryFootprintInput(schema(), component_import_prototype, bytes,
              {version >= eli_unicode_text_since, version >= eli_physical_geometry_since,
               version >= eli_pad_mask_states_since, version >= eli_keep_pins_since,
               version >= eli_variable_filename_since, version >= eli_drawing_pad_links_since,
               version >= eli_extended_fonts_since, true}, context.ansi_decoder),
          version_(version), diagnostics_(context.diagnostics) { (void)input.take(body_offset); }

    Document decode() {
        auto name = text(), hint = text();
        if (features.extended_fonts) (void)input.take(4);
        const auto root = append("ComponentDocument");
        const auto library = append("ComponentLibrary", root, "Library", {{"Name", std::move(name)}, {"Hint", std::move(hint)}});
        catalogue_ = version_ >= eli_catalogues_since ? read_categories(input, output, library) : append("Categories", library, "Categories");
        const auto folders = append("Subfolders", library, "Subfolders");
        for (auto count = input.count("library folders"); count; --count)
            folders_.push_back(append("LibrarySubfolder", folders, "Folder", {{"Name", text()}}));
        const auto entries = append("LibraryComponents", library, "Components");
        for (auto count = input.count("library components"); count; --count) {
            const auto entry = append(entry_type, entries, "Component");
            const auto parts = append("LibraryParts", entry, "Parts");
            const auto part_count = input.count("component parts");
            if (part_count == 0) throw wire::ReadError(input.position(), "component requires a part");
            for (std::uint32_t i = 0; i < part_count; ++i) {
                const auto part = append(part_type, parts, "Part");
                read_part_header(entry, part, i == 0);
                read_attachment(entry, part, i == 0);
                Symbol symbol;
                read_pins(part, symbol);
                read_drawings(part, symbol);
                read_metadata(entry, part, symbol, i == 0);
                center_library_symbol(*this, part, symbol.bounds);
            }
        }
        if (input.remaining()) throw wire::ReadError(input.position(), "unconsumed ELI bytes");
        return finish();
    }
};
} // namespace

std::span<const int> eli_read_versions() { return eli_input_versions; }

Document read_eli(std::span<const std::uint8_t> bytes, const EliInputContext& context) {
    try {
        const auto header = require_binary_header(bytes, Format::eli);
        const auto version = *header.version;
        if (std::find(eli_read_versions().begin(), eli_read_versions().end(), version) == eli_read_versions().end())
            throw UnsupportedFileError("ELI revision is not supported by this native adapter", "component", "eli", FormatVersion{version}, "version");
        return Decoder(bytes, header.body_offset, version, context).decode();
    } catch (const std::exception& error) {
        if (auto* report = context.diagnostics.report)
            report->notices.push_back({"import-failed", "eli", error.what(), {}, "", Severity::error, Operation::import_,
                context.diagnostics.file, context.diagnostics.label});
        throw;
    }
}
} // namespace diptrace::component
