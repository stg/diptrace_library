#include "schematic_dch_input.hpp"
#include "schematic_route_import.hpp"
#include "schematic_schema.hpp"
#include "schematic_symbol_import.hpp"
#include "generated/schematic_revisions.inc"

#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/symbol_model.hpp>
#include <diptrace/schematic.hpp>

#include <algorithm>
#include <numbers>

namespace diptrace::detail {
namespace {
int read_version(std::span<const std::uint8_t> bytes, wire::Reader& input) {
    const auto header = require_binary_header(bytes, Format::dch);
    const auto revision = *header.version;
    if (!std::ranges::binary_search(dch_input_versions, revision))
        throw UnsupportedFileError("unsupported schematic binary revision", "schematic", "dch", revision, "version");
    (void)input.take(header.body_offset);
    return revision;
}

const RecordInit& owned_default(const RecordInit& parent, std::string_view kind) {
    const auto found = std::ranges::find(parent.children, kind, &ChildInit::name);
    if (found == parent.children.end()) throw std::logic_error("missing schematic authoring default");
    return found->record;
}
} // namespace

RecordInit schematic_import_prototype(std::string_view type) {
    static const auto document = default_schematic_document();
    const auto& schematic = owned_default(document, "Schematic");
    if (type == "SchematicDocument") return {document.type, document.values, {}};
    if (type == "Schematic") return {schematic.type, schematic.values, {}};
    if (type == "Settings") return owned_default(schematic, "Settings");
    if (type == "Page" || type == "NetClass") {
        const auto& collection = owned_default(schematic, type == "Page" ? "Pages" : "NetClasses");
        const auto& row = owned_default(collection, type);
        return {row.type, row.values, {}};
    }
    if (type == "Part" || type == "Pattern") {
        static const auto part = default_schematic_part();
        const auto& row = type == "Part" ? part : owned_default(part, "Pattern");
        RecordInit result{row.type, row.values, {}};
        if (type == "Part")
            std::erase_if(result.values, [](const auto& item) { return item.name == "Number1"; });
        return result;
    }
    if (type == "Pin") return default_schematic_pin();
    if (type == "CachedPin") return {"CachedPin", {{"NameFontMono", false}}, {}};
    if (type == "SymbolDrawing") return default_schematic_drawing();
    if (type == "ComponentUserField") return default_schematic_user_field();
    if (type == "Pad") return default_schematic_pad();
    if (type == "PatternDrawing") return default_schematic_footprint_drawing();
    if (type == "SheetDrawing") return default_schematic_sheet_drawing();
    if (type == "Net") return default_schematic_net();
    return {std::string(type), {}, {}};
}

namespace {
std::int32_t modern_alignment(std::int32_t value) {
    switch (value) {
    case 0: return 1;
    case 1: return 2;
    case 2: return 5;
    case 3: return 7;
    case 5: return 3;
    default: return value;
    }
}

} // namespace

DchInput::DchInput(std::span<const std::uint8_t> bytes, std::vector<DchCompatibilitySpan>* compatibility,
                   DchFootprintLayouts* footprint_layouts)
    : input_(bytes), version_(read_version(bytes, input_)), rows_(schematic::schema(), schematic_import_prototype),
      compatibility_(compatibility), footprint_layouts_(footprint_layouts) {}

std::vector<DchCompatibilitySpan> dch_compatibility_spans(std::span<const std::uint8_t> bytes) {
    std::vector<DchCompatibilitySpan> spans;
    (void)DchInput(bytes, &spans).read_records();
    return spans;
}

DchFootprintLayouts dch_footprint_layouts(std::span<const std::uint8_t> bytes) {
    DchFootprintLayouts layouts;
    (void)DchInput(bytes, nullptr, &layouts).read_records();
    return layouts;
}

Document DchInput::read_records(const Diagnostics& diagnostics, const DchLabelContext& label_context) {
    if (label_context.font_size <= 0) throw std::invalid_argument("legacy marking font size must be positive");
    const auto head = preamble(diagnostics);
    std::vector<DchPlacedSymbol> symbols;
    std::vector<DchFootprint> footprints;
    for (std::uint32_t i = 0; i != head.component_count; ++i) {
        auto symbol = placed_symbol(head);
        footprints.push_back(placed_footprint(symbol.part));
        symbols.push_back(std::move(symbol));
    }
    const auto connectors = page_connectors(head);
    const auto shapes = sheet_drawings(head, diagnostics);
    const auto links = topology(head, symbols, connectors, shapes, &diagnostics);
    page_layouts(head);
    tables(head, links);
    const auto preferences = settings(head);
    early_extensions(head, symbols);
    const auto definitions = library_cache(head, diagnostics);
    common_extensions(head, preferences, links, symbols, definitions);
    drawing_extensions(head, footprints, definitions);
    project_extensions(head, preferences, definitions, label_context.font_size);
    const auto simulator = simulation(head, links, symbols);
    recent_extensions(head, preferences, simulator, links, definitions);
    modernize_labels(head, preferences, symbols, label_context);
    modernize_geometry(symbols, definitions);
    modernize_cache(head, symbols);
    modernize_user_fields(head, symbols);
    modernize_symbol_text(head, symbols);
    return finish_design(head, symbols, diagnostics);
}

Document DchInput::finish_records() {
    if (input_.remaining()) throw wire::ReadError(input_.position(), "trailing schematic binary data");
    return rows_.finish();
}

Document DchInput::finish_design(const DchPreamble& head, std::span<const DchPlacedSymbol> symbols,
                                 const Diagnostics& diagnostics) {
    bind_hierarchy(head, symbols);
    std::vector<std::string> recovered_paths;
    if (diagnostics.report) {
        recovered_paths.reserve(recovered_pin_pads_.size());
        for (const auto pin : recovered_pin_pads_) recovered_paths.push_back(rows_.assembler().path(pin));
    }
    auto unavailable = schematic_unavailable_pin_notice(rows_, unavailable_pin_pads_, "dch", diagnostics);
    auto document = finish_records();
    modernize_imported_net_routes(document.root().child("Schematic"), "dch", diagnostics);
    if (!recovered_paths.empty())
        diagnostics.report->notices.push_back({"dch-pin-pad-label-recovery", "dch",
            "Restored " + std::to_string(recovered_paths.size()) + " pin pad assignments from unique pad labels.",
            std::move(recovered_paths),
            "The saved positions were unavailable. The pin labels and physical pads are unchanged.",
            Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
    if (unavailable) diagnostics.report->notices.push_back(std::move(*unavailable));
    return document;
}

std::u16string DchInput::text() {
    return unicode_text() ? input_.text() : wire::decode_windows_1252(input_.ansi_bytes(3));
}

void DchInput::bind_sheet(LibraryImport::Node row, std::string_view type, const DchPreamble& head, std::int32_t slot) {
    if (slot >= 0 && static_cast<std::size_t>(slot) < head.pages.size())
        rows_.resolve(row, "Sheet", head.pages[static_cast<std::size_t>(slot)]);
    else if (slot != -1)
        rows_.update(type, row, {{"Sheet", UnresolvedReference{{{"Index", std::int64_t{slot}}}}}});
}

DchPreamble DchInput::preamble(const Diagnostics& diagnostics) {
    const auto scale = std::clamp(input_.number(), .01, 1000.) * 100.;
    const auto x = input_.integer(), y = input_.integer();
    const auto document = rows_.append("SchematicDocument", {}, {}, {{"Scale", scale}});
    if (version_ < fractional_viewport_since)
        rows_.update("SchematicDocument", document, {{"Xpos", static_cast<double>(x)}, {"Ypos", static_cast<double>(y)}});
    const auto active = input_.integer();
    const auto schematic = rows_.append("Schematic", document, "Schematic");
    const auto pages = rows_.append("Pages", schematic, "Pages");
    std::vector<LibraryImport::Node> sheets;
    for (auto count = input_.count("pages"); count; --count) {
        sheets.push_back(rows_.append("Page", pages, "Page", {{"Name", text()}}));
        (void)input_.integer(); // Later page layout owns PageType.
    }
    if (active >= 0 && static_cast<std::size_t>(active) < sheets.size())
        rows_.resolve(schematic, "ActivePage", sheets[static_cast<std::size_t>(active)]);
    else
        rows_.update("Schematic", schematic, {{"ActivePage", UnresolvedReference{{{"Index", std::int64_t{active}}}}}});

    const auto picture_offset = input_.position();
    const auto pictures = input_.integer();
    if (pictures < 0) throw wire::ReadError(picture_offset, "negative legacy picture resource count");
    if (pictures && version_ < file_backed_pictures_since && diagnostics.report)
        diagnostics.report->notices.push_back({"legacy-picture-companions", "dch",
            std::to_string(pictures) + " legacy picture companion names are unavailable in the schematic.",
            {}, "The companion filenames are external to the supplied file.",
            Severity::warning, Operation::import_, diagnostics.file, diagnostics.label});

    const auto mode1 = input_.integer(), align1 = input_.integer();
    const auto mode2 = input_.integer(), align2 = input_.integer();
    const auto hide_power = input_.boolean();
    const auto origin_x = input_.number(), origin_y = input_.number();
    auto field1 = text(), field2 = text();
    rows_.update("Schematic", schematic, {{"HidePower", hide_power}, {"OriginX", origin_x}, {"OriginY", origin_y},
        {"PartFontVector", input_.boolean()}, {"PartFontWidth", input_.number()}, {"PartFontScale", input_.number()}});
    std::optional<std::array<DchLabelSlot, 2>> labels;
    if (version_ < drawing_extensions_since)
        labels = std::array{DchLabelSlot{mode1, modern_alignment(align1), std::move(field1)},
                            DchLabelSlot{mode2, modern_alignment(align2), std::move(field2)}};

    const auto classes = rows_.append("NetClasses", schematic, "NetClasses");
    std::vector<LibraryImport::Node> sections;
    for (auto count = input_.count("net classes"); count; --count) {
        const auto row = rows_.append("NetClass", classes, "NetClass", {{"Name", text()},
            {"Type", std::int64_t{input_.integer()}}, {"Width", input_.number()},
            {"Clearance", input_.number()}, {"UpdateId", std::int64_t{input_.integer()}}});
        if (version_ < differential_classes_since)
            rows_.update("NetClass", row, schematic_class_rule_defaults);
        sections.push_back(row);
    }
    const auto count = input_.count("components");
    const auto components = rows_.append("Components", schematic, "Components");
    return {document, schematic, components, std::move(sheets), std::move(sections), std::move(labels), count};
}

DchPlacedSymbol DchInput::placed_symbol(const DchPreamble& head) {
    const bool legacy = version_ < drawing_extensions_since;
    const auto enabled = input_.boolean(), selected = input_.boolean();
    const auto type = integer(), number1 = integer(), number2 = integer();
    const auto sheet = input_.integer();
    (void)input_.integer(); // Placement orientation is projected from Angle.
    const auto group = input_.integer(), key = input_.integer();
    const auto x = input_.number(), y = input_.number(), width = input_.number(), height = input_.number();
    auto name = text(), refdes = text(), value = text(), base_refdes = text(), base_name = text();
    DchPlacedLabel first, second;
    first.mode = input_.integer();
    first.alignment = input_.integer();
    const auto locked_properties = input_.boolean();
    const auto part_number = integer(), part_type = integer();
    auto part_name = text(), descriptor = text();
    const auto allow_parts = input_.boolean();
    second.mode = input_.integer();
    second.alignment = input_.integer();
    const auto show_numbers = integer();
    first.x = input_.number();
    first.y = input_.number();
    second.x = input_.number();
    second.y = input_.number();
    const auto part = rows_.append("Part", head.components, "Part",
        {{"Enabled", enabled}, {"Selected", selected}, {"Type", type}, {"HierarchyPage", number1}, {"Number2", number2},
         {"Sheet", UnresolvedReference{{{"Index", std::int64_t{sheet}}}}},
         {"X", x}, {"Y", y}, {"Width", width}, {"Height", height}, {"Name", std::move(name)},
         {"RefDes", std::move(refdes)}, {"Value", std::move(value)}, {"BaseRefDes", std::move(base_refdes)},
         {"BaseName", std::move(base_name)}, {"LockProperties", locked_properties}, {"PartNumber", part_number},
         {"PartType", part_type}, {"PartName", std::move(part_name)}, {"PartDescriptor", std::move(descriptor)},
         {"AllowParts", allow_parts}, {"ShowNumbers", show_numbers}, {"PartString", text()}, {"HiddenId", integer()}});
    bind_sheet(part, "Part", head, sheet);

    const auto fields = rows_.append("ComponentUserFields", part, "UserFields");
    for (auto count = input_.count("component user fields"); count; --count)
        (void)rows_.append("ComponentUserField", fields, "UserField",
            {{"Name", text()}, {"Value", text()}, {"Type", integer()}});
    first.user_field = input_.integer();
    second.user_field = input_.integer();
    const auto locked = input_.boolean();
    const auto angle = input_.number();
    rows_.update("Part", part, {{"Locked", locked},
        {"Angle", legacy ? angle : round_four_decimals(angle * 180. / std::numbers::pi)},
        {"LibPath", text()}, {"ModelType", integer()}});

    auto symbol = DchPlacedSymbol{part, key, group, {}, {}};
    if (legacy) symbol.legacy_labels = std::array{first, second};
    placed_pins(symbol);
    symbol_drawings(part, true);
    return symbol;
}

void DchInput::placed_pins(DchPlacedSymbol& symbol) {
    const auto body = rows_.append("ModelBody", symbol.part, "ModelBody");
    for (auto count = input_.count("model text lines"); count; --count)
        (void)rows_.append("ModelLine", body, "Line", {{"Text", text()}});
    rows_.update("Part", symbol.part, {{"ModelString", text()}, {"Datasheet", text()},
        {"HorzFlip", input_.boolean()}, {"VertFlip", input_.boolean()}});

    const auto pins = rows_.append("Pins", symbol.part, "Pins");
    const auto count = input_.count("pins");
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto enabled = input_.boolean();
        const auto type = integer(), orientation = integer(), number = integer();
        const auto net = input_.integer();
        const auto pin = rows_.append("Pin", pins, "Pin",
            {{"Enabled", enabled}, {"Type", type}, {"Orientation", orientation}, {"Pad", number},
             {"X", input_.number()}, {"Y", input_.number()}, {"Length", input_.number()}, {"Name", text()}, {"StringNumber", text()},
             {"FConnect", input_.boolean()}, {"ShowName", input_.boolean()},
             {"PinNumXShift", input_.number()}, {"PinNumYShift", input_.number()},
             {"PinNameXShift", input_.number()}, {"PinNameYShift", input_.number()},
             {"ElectricType", integer()}, {"Hidden", input_.boolean()}, {"Locked", input_.boolean()}, {"ModelSig", text()},
             {"NoConnect", input_.boolean()}, {"NameFontSize", integer()},
             {"NameFontWidth", input_.number()}, {"NameFontScale", input_.number()}});
        if (net >= 0) symbol.pin_claims.push_back({pin, net, i});
    }
}

void DchInput::symbol_drawings(LibraryImport::Node part, bool placed) {
    const bool legacy = version_ < drawing_extensions_since;
    const auto drawings = rows_.append("SymbolDrawings", part, "Shapes");
    std::vector<geometry::Point> legacy_points;
    for (auto count = input_.count("component shapes"); count; --count) {
        const auto enabled = input_.boolean();
        const auto orientation = integer(), type = integer(), font_size = integer();
        const auto color = static_cast<std::int64_t>(input_.color());
        const auto font_type = integer();
        auto font_name = text(), line = text();
        const auto pen_width = input_.number();
        const bool generated = placed && type == 700;
        const bool obsolete_marking = legacy && generated;
        const auto shape = rows_.append("SymbolDrawing", drawings, "Shape",
            {{"Enabled", enabled && !obsolete_marking}, {"Type", obsolete_marking ? 0 : generated ? 10 : type},
             {"FontSize", font_size}, {"FontColor", color}, {"UserField", font_type}, {"FontName", std::move(font_name)},
             {"PenWidth", pen_width}, {"MarkingGenerated", generated && !obsolete_marking}});
        const auto lines = rows_.append("TextLines", shape, "TextLine");
        if (legacy && !obsolete_marking) (void)rows_.append("TextLine", lines, "pt", {{"Text", std::move(line)}});
        const auto points = rows_.append("Points", shape, "Points_New");
        const auto vertex_count = input_.count("shape points");
        legacy_points.clear();
        for (auto vertices = vertex_count; vertices; --vertices) {
            const geometry::Point point{input_.number(), input_.number()};
            if (obsolete_marking) continue;
            if (legacy) legacy_points.push_back(point);
            else (void)rows_.append("Point", points, "pt", {{"X", point.x}, {"Y", point.y}});
        }
        if (legacy) {
            auto current_type = obsolete_marking ? std::int64_t{0} : type;
            expand_legacy_symbol_drawing(current_type, legacy_points, orientation);
            for (const auto point : legacy_points)
                (void)rows_.append("Point", points, "pt", {{"X", point.x}, {"Y", point.y}});
            rows_.update("SymbolDrawing", shape, {{"Type", current_type}, {"ShowPart", placed},
                {"TextAngle", static_cast<double>(orientation) * std::numbers::pi / 2.},
                {"TextHorz", std::int64_t{-1}}, {"TextVert", std::int64_t{-1}}, {"TextAlign", std::int64_t{-1}}});
        }
        rows_.update("SymbolDrawing", shape, {{"Locked", input_.boolean()}, {"VectorFont", input_.boolean()},
            {"FontWidth", input_.number()}, {"FontScale", input_.number()}});
    }
}

} // namespace diptrace::detail

namespace diptrace::schematic {

std::span<const int> dch_read_versions() noexcept { return detail::dch_input_versions; }

Document read_dch(std::span<const std::uint8_t> input, const DchInputContext& context) {
    try {
        return detail::DchInput(input).read_records(context.diagnostics,
            {context.default_marking_size, context.marking_font_name, context.text_layout.get()});
    } catch (const std::exception& error) {
        const auto& diagnostics = context.diagnostics;
        if (diagnostics.report) diagnostics.report->notices.push_back({"import-failed", "dch", error.what(), {},
            "The DCH could not be loaded.", Severity::error, Operation::import_, diagnostics.file, diagnostics.label});
        throw;
    }
}

} // namespace diptrace::schematic
