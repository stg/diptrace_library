#include "component_input.hpp"

#include <diptrace/component.hpp>
#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/binary_footprint_input.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/eli_compatibility.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/symbol_model.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <type_traits>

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
    std::vector<Node> unallocated_footprints_;
    LegacyFootprintGrid* grid_{};
    bool include_frames_{};
    std::vector<EliSymbolDrawingLayout>* drawing_layouts_{};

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
                       const ComponentSlots& slots) {
        if (bind_component_slot(*this, source, type, role, key, slots))
            notice("unresolved-local-reference", role, key);
    }
    bool read_footprint_text(std::optional<Node> footprint, std::string_view field) {
        auto value = text();
        const auto present = !value.empty();
        if (footprint) update(footprint_type, *footprint, {{std::string(field), std::move(value)}});
        return present;
    }
    template <auto Read>
    void read_footprint_settings(std::optional<Node> footprint, bool* customized,
                                 std::initializer_list<std::string_view> names) {
        values.clear();
        for (const auto name : names) {
            const auto saved = (input.*Read)();
            using Scalar = std::remove_cv_t<decltype(saved)>;
            if (footprint) {
                if constexpr (std::is_same_v<Scalar, std::int32_t>)
                    values.emplace_back(field(footprint_type, name), std::int64_t{saved});
                else values.emplace_back(field(footprint_type, name), saved);
            } else if (customized && !*customized) {
                const auto& blank = blank_component_footprint();
                if constexpr (std::is_same_v<Scalar, bool>)
                    *customized = saved != blank.boolean(name);
                else if constexpr (std::is_same_v<Scalar, double>)
                    *customized = saved != wire::number_ticks(blank.number(name)) / 10'000.;
                else *customized = saved != blank.number(name);
            }
        }
        if (footprint) output.update(*footprint, values);
    }
    bool read_footprint_parameters(std::optional<Node> footprint, std::optional<Node> part,
                                  std::u16string* name_probe = nullptr, bool probe_settings = false) {
        bool customized = false;
        auto* settings = probe_settings ? &customized : nullptr;
        const auto integers = [&](std::initializer_list<std::string_view> fields) {
            read_footprint_settings<&wire::Reader::integer>(footprint, settings, fields);
        };
        const auto numbers = [&](std::initializer_list<std::string_view> fields) {
            read_footprint_settings<&wire::Reader::number>(footprint, settings, fields);
        };
        const auto flags = [&](std::initializer_list<std::string_view> fields) {
            read_footprint_settings<&wire::Reader::boolean>(footprint, settings, fields);
        };
        integers({"Type"});
        flags({"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4"});
        integers({"Number1", "Number2"});
        numbers({"Spacing1", "Spacing2"});
        flags({"VariableParameter5"});
        numbers({"Spacing3"});
        flags({"LockProperties"});
        integers({"PatternOrientation"});
        source_size = {input.number(), input.number()};
        numbers({"PadWidth", "PadHeight"});
        integers({"PadShape"});
        flags({"SurfacePad"});
        numbers({"PadHole", "PadHoleH"});
        integers({"PadHoleType"});
        auto name = text();
        if (name_probe) { *name_probe = std::move(name); return false; }
        if (footprint) update(footprint_type, *footprint, {{"Name", std::move(name)}});
        numbers({"OriginX", "OriginY"});
        BinaryFootprintInput::numbers(part_type, part, {"Origin_X", "Origin_Y"});
        (void)points(footprint, "PadPoints");
        if (!features.physical_geometry) {
            for (const auto kind : {"PadMask_TopSegments", "PadMask_BotSegments"})
                (void)collection(footprint, "PasteSegments", kind);
            return customized;
        }
        flags({"OriginCross", "OriginCircle"});
        const auto origin = input.integer();
        const std::int64_t common = origin == 2 ? 1 : origin;
        if (footprint) update(footprint_type, *footprint, {{"OriginCommon", common}});
        if (settings && !*settings) *settings = common != blank_component_footprint().integer("OriginCommon");
        integers({"OriginCourtyard"});
        bool metadata = false;
        for (const auto field : {"Name_Description", "Name_Unique", "RecoveryCode"})
            metadata |= read_footprint_text(footprint, field);
        for (const auto field : {"RecoveryCode_Generator", "RecoveryCode_Model"}) {
            const auto enabled = input.boolean();
            if (footprint) update(footprint_type, *footprint, {{field, enabled}});
            metadata |= !enabled;
        }
        metadata |= read_footprint_text(footprint, "Pattern_Manufacturer");
        numbers({"PadCorner", "PadShape_X", "PadShape_Y"});
        terminals(footprint);
        integers({"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State"});
        numbers({"CustomSwell_New", "CustomShrink_New",
            "PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"});
        segments(footprint);
        return metadata || customized;
    }
    LibraryGroupKeys read_symbol_groups(Node part) {
        const auto group_collection = append("PatternLocalGroups", part, "Groups");
        const auto count = input.count("groups");
        LibraryGroupKeys groups;
        for (std::uint32_t i = 0; i < count; ++i) {
            const bool enabled = input.boolean();
            const auto key = input.integer();
            if (features.physical_geometry) {
                (void)input.number(); (void)input.number();
                std::optional<Node> group;
                if (enabled) group = append("PatternLocalGroup", group_collection, "pt", {{"Enabled", true}});
                index_library_group(groups, key, group);
            } else for (unsigned j = 0; j < 2; ++j) {
                const auto members = input.count("obsolete group members");
                (void)input.take(static_cast<std::size_t>(members) * 3);
            }
        }
        return groups;
    }
    bool read_users(std::optional<Node> owner, bool keep_empty = true) {
        const auto count = input.count("user fields");
        const auto fields = owner && (keep_empty || count != 0)
            ? collection(owner, "UserFields", "UserFields") : std::nullopt;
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
    bool read_footprint(std::optional<Node> footprint, Node part, std::size_t component_ordinal, bool probe_settings = false) {
        const auto connections = collection(footprint, "InternalConnections", "InternalConnections");
        const auto connection_count = input.count("internal pad connections");
        std::vector<std::pair<Node, std::array<std::int32_t, 2>>> pairs;
        if (connections) pairs.reserve(connection_count);
        for (std::uint32_t i = 0; i < connection_count; ++i) {
            const std::array keys{input.integer(), input.integer()};
            if (connections) pairs.emplace_back(append("PatternInternalConnection", connections, "IntCon"), keys);
        }
        auto metadata = read_footprint_parameters(footprint, part, nullptr, probe_settings);
        const auto occupied = read_pads(footprint);
        std::vector<LegacyDrawingMidpoint> midpoints;
        const auto graphics = read_footprint_graphics(footprint, grid_ && footprint ? &midpoints : nullptr);
        const auto groups = read_physical_groups(footprint, 3, diagnostics_, "eli");
        const auto fields = read_users(footprint);
        const auto model = read_library_model(footprint);
        if (version_ >= eli_catalogues_since) {
            integers(footprint_type, footprint, {"Mounting"});
            metadata |= read_footprint_text(footprint, "Pattern_CategoryName");
            integers(footprint_type, footprint, {"Pattern_CategoryIndex"});
        }
        read_classifications(footprint, "Pattern_CategoryTypes", false);
        const auto names = collection(footprint, "PossibleNames", "PossibleNames");
        const auto name_count = version_ >= eli_catalogues_since ? input.count("possible names") : 0;
        for (auto count = name_count; count; --count) {
            auto name = text();
            if (names) (void)append("PossibleName", names, "PossibleName", {{"Name", std::move(name)}});
        }
        if (footprint) {
            if (grid_) {
                const auto path = "/Library[1]/Components[1]/Component[" + std::to_string(component_ordinal) + "]/Pattern[1]";
                const geometry::Point origin{number(footprint_type, *footprint, "OriginX"),
                    number(footprint_type, *footprint, "OriginY")};
                record_legacy_footprint_grid(path, origin, source_size, midpoints, *grid_);
                if (include_frames_)
                    grid_->drawing_frames.emplace(path, LegacyFootprintFrame{source_size, origin,
                        body ? body->center() : geometry::Point{}});
            }
            for (const auto& [pair, keys] : pairs) {
                bind_position(pair, "PatternInternalConnection", "Pad1", keys[0], pads);
                bind_position(pair, "PatternInternalConnection", "Pad2", keys[1], pads);
            }
            center_library_footprint(*this, *footprint, *this);
        }
        return occupied || graphics || groups || fields || model || metadata || connection_count != 0 || name_count != 0;
    }
    void read_attachment(Node owner, Node part, bool primary, std::size_t component_ordinal) {
        if (!primary) { (void)read_footprint({}, part, component_ordinal); return; }
        clear();
        const auto start = input;
        const auto links = input.count("internal pad connections");
        bool meaningful = links != 0;
        if (!meaningful) {
            std::u16string name;
            (void)read_footprint_parameters({}, {}, &name);
            meaningful = !name.empty();
        }
        input = start;
        // Only an unnamed attachment without connections needs a body probe.
        // The cursor is borrowed. No temporary records or payload copies exist.
        if (!meaningful && !read_footprint({}, part, component_ordinal, true)) return;
        input = start;
        const auto footprint = append(footprint_type, owner, "Pattern");
        (void)read_footprint(footprint, part, component_ordinal);
        if (!meaningful && is_unallocated_component_footprint(*this, footprint, source_size))
            unallocated_footprints_.push_back(footprint);
    }
    void read_part_header(Node entry, Node part, bool primary) {
        flags(part_type, part, {"Enabled"});
        integers(part_type, part, {"PartType"});
        texts(part_type, part, {"PartName"});
        integers(part_type, part, {"ShowNumbers", "Type", "Number1", "Number2"});
        (void)input.number(); (void)input.number(); // Body size is derived from current geometry.
        auto name = text(), refdes = text();
        read_component_symbol_header(*this, entry, part, primary, std::move(name), std::move(refdes));
        texts(part_type, part, {"Value"});
        flags(part_type, part, {"LockProperties"});
    }
    struct Symbol {
        std::vector<ComponentGroupSelection> members;
        std::optional<geometry::Bounds> bounds;
    };
    void read_pins(Node part, Symbol& symbol) {
        const auto pins = append("LibraryPins", part, "Pins");
        const auto count = input.count("symbol pins");
        for (std::uint32_t i = 0; i < count; ++i) {
            const bool enabled = input.boolean();
            const auto type = input.integer(), orientation = input.integer(), pad = input.integer();
            const auto x = input.number(), y = input.number();
            const std::array fields{NamedValue{"Enabled", enabled}, NamedValue{"Type", std::int64_t{type}},
                NamedValue{"Orientation", std::int64_t{orientation}}, NamedValue{"X", x}, NamedValue{"Y", y}};
            const auto pin = append(pin_type, pins, "Pin", fields);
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
            update(pin_type, pin, {{"SignalDelay", delay}});
            (void)bind_component_slot(*this, pin, pin_type, "Pad", pad, pads, 1);
            if (group >= 0) symbol.members.push_back({pin, pin_type, group});
            if (enabled) include_symbol_bounds(symbol.bounds, geometry::Bounds{x, y, x, y});
        }
    }
    void read_drawings(Node part, Symbol& symbol) {
        const auto drawings = append("LibrarySymbolDrawings", part, "Shapes");
        std::vector<std::u16string> saved_lines;
        const auto count_begin = input.position();
        const auto count = input.count("symbol drawings");
        auto* layout = drawing_layouts_
            ? &drawing_layouts_->emplace_back(EliSymbolDrawingLayout{count_begin, input.position(), {}})
            : nullptr;
        if (layout) layout->records.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto offset = input.position();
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
            auto vertices = points({}, {}, true);
            const auto locked = input.boolean(), vector_font = input.boolean();
            const auto font_width = input.number(), font_scale = input.number();
            const auto angle = features.physical_geometry ? input.number() : orientation * std::numbers::pi / 2.;
            const auto horizontal = features.physical_geometry ? input.integer() : -1;
            const auto vertical = features.physical_geometry ? input.integer() : -1;
            const auto align = features.physical_geometry ? input.integer() : -1;
            const auto spacing = features.physical_geometry ? input.number() : 1.2;
            const auto lines_begin = input.position();
            const auto line_count = features.physical_geometry ? input.count("symbol text lines") : 1u;
            saved_lines.clear();
            saved_lines.reserve(line_count);
            for (std::uint32_t i = 0; i < line_count; ++i)
                saved_lines.push_back(features.physical_geometry ? text() : std::move(old_line));
            const auto lines_end = input.position();
            const auto group = features.physical_geometry ? input.integer() : -1;
            const auto mono = features.extended_fonts && input.boolean();
            if (features.extended_fonts) font_size = input.number();
            const bool vacant = !enabled && type == 0 && !locked && group < 0 && vertices.empty() &&
                std::ranges::none_of(saved_lines, [](const auto& text) { return !text.empty(); });
            if (layout) {
                auto lines = EliGeometricLines::other;
                if (features.physical_geometry && type != 10) {
                    if (saved_lines.empty()) lines = EliGeometricLines::absent;
                    else if (saved_lines.size() == 1 && saved_lines.front().empty()) lines = EliGeometricLines::single_empty;
                }
                layout->records.push_back({offset, input.position(), lines_begin, lines_end, type, lines, vacant && font.empty()});
            }
            if (vacant) continue;
            if (!features.physical_geometry) expand_legacy_symbol_drawing(type, vertices, orientation);
            const bool is_text = type == 10;
            const auto shape = append(shape_type, drawings, "Shape", {{"Type", type}, {"Enabled", enabled}, {"Locked", locked}});
            const auto points_node = append("Points", shape, "Points_New");
            for (const auto point : vertices) (void)append("Point", points_node, "pt", {{"X", point.x}, {"Y", point.y}});
            if (enabled) include_symbol_bounds(symbol.bounds, symbol_drawing_bounds(type, vertices));
            const auto lines = append("TextLines", shape, "TextLine");
            for (auto& line : saved_lines)
                if (is_text || line_count != 1 || !line.empty())
                    (void)append("TextLine", lines, "pt", {{"Text", std::move(line)}});
            if (group >= 0) symbol.members.push_back({shape, shape_type, group});
            if (is_text) update(shape_type, shape, {{"FontSize", font_size}, {"FontColor", std::int64_t{color}},
                {"UserField", std::int64_t{font_type}}, {"FontName", std::move(font)}, {"VectorFont", vector_font},
                {"FontWidth", font_width}, {"FontScale", font_scale}, {"FontMono", mono},
                {"TextAngle", features.physical_geometry ? restore_stored_degree_angle(angle) : angle},
                {"TextHorz", std::int64_t{horizontal}}, {"TextVert", std::int64_t{vertical}},
                {"TextAlign", std::int64_t{align}}, {"LineSpacing", spacing}});
            else {
                update(shape_type, shape, {{"PenWidth", pen}});
                if (!font.empty()) update(shape_type, shape, {{"FontName", std::move(font)}});
                if (color != 0) update(shape_type, shape, {{"FontColor", std::int64_t{color}}});
            }
        }
    }
    void read_metadata(Node entry, Node part, const Symbol& symbol, bool primary) {
        const auto owner = primary ? std::optional<Node>{entry} : std::nullopt;
        const auto groups = read_symbol_groups(part);
        bind_component_symbol_groups(*this, symbol.members, groups, diagnostics_, "eli");
        (void)read_users(primary ? entry : part, primary);
        integers(part_type, part, {"ModelType"});
        update(part_type, part, {{"ModelString", text(3)}});
        const auto lines = append("ModelBody", part, "ModelBody");
        for (auto count = input.count("simulation model lines"); count; --count)
            (void)append("ModelLine", lines, "Line", {{"Text", text(3)}});
        const auto folder = input.integer();
        if (owner) (void)bind_component_slot(*this, entry, entry_type, "Folder", folder, folders_);
        else (void)bind_component_slot(*this, part, part_type, "SymbolFolder", folder, folders_);
        Tuple verification(7, Value{false});
        const auto count = input.count("verification states");
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto checked = input.boolean();
            if (i < verification.size()) verification[i] = checked;
        }
        update(part_type, part, {{"Verification", std::move(verification)}});
        read_component_symbol_description(*this, entry, part, primary, "Datasheet", text(3));
        std::optional<Node> category;
        if (version_ >= eli_catalogues_since) {
            read_component_symbol_description(*this, entry, part, primary, "Manufacturer", text());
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

    Document decode(LegacyFootprintGrid* grid = nullptr, bool include_frames = false,
                    std::vector<EliSymbolDrawingLayout>* drawing_layouts = nullptr) {
        grid_ = grid;
        include_frames_ = include_frames;
        drawing_layouts_ = drawing_layouts;
        auto name = text(), hint = text();
        if (features.extended_fonts) (void)input.take(4);
        const auto root = append("ComponentDocument");
        const auto library = append("ComponentLibrary", root, "Library", {{"Name", std::move(name)}, {"Hint", std::move(hint)}});
        catalogue_ = version_ >= eli_catalogues_since ? read_categories(input, output, library) : append("Categories", library, "Categories");
        const auto folders = append("Subfolders", library, "Subfolders");
        for (auto count = input.count("library folders"); count; --count)
            folders_.push_back(append("LibrarySubfolder", folders, "Folder", {{"Name", text()}}));
        const auto entries = append("LibraryComponents", library, "Components");
        const auto component_count = input.count("library components");
        for (std::uint32_t c = 0; c < component_count; ++c) {
            const auto entry = append(entry_type, entries, "Component");
            const auto parts = append("LibraryParts", entry, "Parts");
            const auto part_count = input.count("component parts");
            if (part_count == 0) throw wire::ReadError(input.position(), "component requires a part");
            for (std::uint32_t i = 0; i < part_count; ++i) {
                const auto part = append(part_type, parts, "Part");
                read_part_header(entry, part, i == 0);
                read_attachment(entry, part, i == 0, c + 1);
                Symbol symbol;
                read_pins(part, symbol);
                read_drawings(part, symbol);
                read_metadata(entry, part, symbol, i == 0);
                center_library_symbol(*this, part, symbol.bounds);
            }
        }
        if (input.remaining()) throw wire::ReadError(input.position(), "unconsumed ELI bytes");
        output.erase_closed_subtrees(unallocated_footprints_);
        auto document = finish();
        report_component_references(document, diagnostics_, "eli");
        return document;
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

std::vector<diptrace::detail::EliSymbolDrawingLayout> diptrace::detail::eli_symbol_drawing_layouts(
        std::span<const std::uint8_t> input) {
    const auto header = require_binary_header(input, Format::eli);
    const auto version = *header.version;
    const auto versions = component::eli_read_versions();
    if (std::find(versions.begin(), versions.end(), version) == versions.end())
        throw UnsupportedFileError("ELI revision is not supported by this native adapter", "component", "eli", FormatVersion{version}, "version");
    const component::EliInputContext context;
    std::vector<EliSymbolDrawingLayout> layouts;
    (void)component::Decoder(input, header.body_offset, version, context).decode(nullptr, false, &layouts);
    return layouts;
}

diptrace::detail::LegacyFootprintGrid diptrace::detail::legacy_component_footprint_grid(
        std::span<const std::uint8_t> input, bool include_frames, bool include_physical_extents) {
    const auto header = require_binary_header(input, Format::eli);
    const auto version = *header.version;
    const auto versions = component::eli_read_versions();
    if (std::find(versions.begin(), versions.end(), version) == versions.end())
        throw UnsupportedFileError("ELI revision is not supported by this native adapter", "component", "eli", FormatVersion{version}, "version");
    LegacyFootprintGrid grid;
    const bool normalized = version < component::eli_physical_geometry_since;
    if (normalized || include_physical_extents) {
        const component::EliInputContext context;
        (void)component::Decoder(input, header.body_offset, version, context).decode(&grid, include_frames);
    }
    return grid;
}
