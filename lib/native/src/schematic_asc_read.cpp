#include "schematic_asc_read.hpp"
#include "schematic_asc_input.hpp"
#include "schematic_route_import.hpp"
#include "schematic_schema.hpp"
#include "schematic_symbol_import.hpp"
#include "generated/schematic_revisions.inc"

#include <diptrace/asc.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/library_import.hpp>
#include <diptrace/schematic.hpp>

#include <algorithm>
#include <map>
#include <unordered_map>

namespace diptrace::detail::schematic_asc {

using asc::Kind;

static void index_field(Fields& fields, std::u16string_view name, Reader& input) {
    if (!fields.emplace(name, input).second)
        throw asc::Error(input.position(), "duplicate schematic ASC field");
    input.discard_record_body();
}

// Cursors borrow the immutable input. Only index the immediate children of
// an open record, so cross-references can be read independently of field order.
Fields index_fields(Reader& input, std::u16string_view stop_before) {
    Fields fields;
    while (input.next_kind() == Kind::open) {
        auto record = input;
        const auto name = *record.begin();
        if (name == stop_before) break;
        input = record;
        index_field(fields, name, input);
    }
    return fields;
}

std::optional<Reader> take(Fields& fields, std::u16string_view name) {
    auto field = fields.extract(name);
    if (field.empty()) return {};
    return std::move(field.mapped());
}

Reader require(Fields& fields, std::u16string_view name, const Reader& owner) {
    if (auto field = take(fields, name)) return *field;
    throw asc::Error(owner.position(), "missing schematic ASC field: " + std::string(name.begin(), name.end()));
}

void rename_field(Fields& fields, std::u16string_view source, std::u16string_view target) {
    auto field = fields.extract(source);
    if (field.empty()) return;
    const auto offset = field.mapped().position();
    field.key() = target;
    if (!fields.insert(std::move(field)).inserted)
        throw asc::Error(offset, "duplicate schematic ASC field");
}

std::int64_t integer(Fields& fields, std::u16string_view name, std::int64_t fallback) {
    auto field = take(fields, name);
    if (!field) return fallback;
    const auto value = field->integer();
    field->end();
    return value;
}

std::u16string text(Fields& fields, std::u16string_view name) {
    auto field = take(fields, name);
    if (!field) return {};
    std::u16string value{field->text()};
    field->end();
    return value;
}

double number(Reader& input) {
    const auto offset = input.position();
    const auto value = input.number();
    if (value.percent) throw asc::Error(offset, "unexpected percent suffix");
    return value.value;
}

static Value scalar(Reader& input, FieldKind kind) {
    switch (kind) {
    case FieldKind::boolean: return input.boolean();
    case FieldKind::integer: return input.integer();
    case FieldKind::number: return number(input);
    case FieldKind::text: return input.text();
    case FieldKind::integer_or_text:
        if (input.next_kind() == Kind::text) return input.text();
        return input.integer();
    default: throw std::logic_error("schematic ASC scalar requires an explicit mapping");
    }
}

static Value value(Reader& input, const FieldDefinition& field) {
    if (field.kind != FieldKind::tuple) return scalar(input, field.kind);
    Tuple tuple;
    if (field.item_kind && field.length) {
        tuple.reserve(*field.length);
        for (std::uint32_t i = 0; i != *field.length; ++i) tuple.push_back(scalar(input, *field.item_kind));
    } else {
        tuple.reserve(field.members.size());
        for (const auto& member : field.members) tuple.push_back(value(input, member));
    }
    return tuple;
}

UnresolvedReference unresolved(std::int64_t key) {
    return {{{"Index", key}}};
}

static void read_signature(Reader& signature) {
    if (signature.text() != u"DipTrace-Schematic")
        throw UnsupportedFileError("not a schematic ASC document", {}, "asc");
    const auto revision = signature.integer();
    signature.end();
    if (std::in_range<int>(revision) && std::ranges::binary_search(schematic_asc_input_versions, static_cast<int>(revision)))
        return;
    const FormatVersion version = std::in_range<int>(revision) ? FormatVersion{static_cast<int>(revision)} :
        FormatVersion{std::to_string(revision)};
    throw UnsupportedFileError("unsupported schematic ASC revision", "schematic", "asc", version, "version");
}

Input::Input(const Diagnostics& diagnostics)
    : rows_(schematic::schema(), schematic_import_prototype), diagnostics_(diagnostics) {}

void Input::named(std::string_view type, Fields fields, Values& values) {
    const auto supplied = values.size();
    values.reserve(values.size() + fields.size());
    for (auto& [wide_name, field] : fields) {
        std::string name(wide_name.begin(), wide_name.end());
        const FieldDefinition* declaration;
        try {
            declaration = &rows_.definition(type, name);
        } catch (const std::out_of_range&) {
            throw asc::Error(field.position(), "unsupported schematic ASC field: " + name);
        }
        const auto earlier = std::span{values}.first(supplied);
        if (std::ranges::find(earlier, name, &NamedValue::name) != earlier.end())
            throw asc::Error(field.position(), "schematic ASC field also supplied positionally: " + name);
        values.push_back({std::move(name), value(field, *declaration)});
        field.end();
    }
}

Values Input::positional(Reader& input, std::string_view type,
                                    std::initializer_list<std::string_view> names) {
    Values values;
    values.reserve(names.size());
    for (auto name : names) values.push_back({std::string(name), value(input, rows_.definition(type, name))});
    return values;
}

void Input::pages(Reader input, Node schematic) {
    static const auto default_page = default_schematic_page();
    const auto list = rows_.append("Pages", schematic, "Pages");
    while (input.next_kind() == Kind::open) {
        input.begin(u"Page");
        auto values = positional(input, "Page", {"Name"});
        auto fields = index_fields(input);
        values.push_back({"FontLineWidth", std::int64_t{-2}});
        named("Page", std::move(fields), values);
        input.end();
        const auto page = rows_.append("Page", list, "Page", values);
        for (const auto& child : default_page.children)
            (void)rows_.append_tree(child.record, page, child.name);
        pages_.push_back(page);
    }
    input.end();
}

void Input::net_classes(Reader input, Node schematic) {
    const auto list = rows_.append("NetClasses", schematic, "NetClasses");
    while (input.next_kind() == Kind::open) {
        input.begin(u"NetClass");
        auto values = positional(input, "NetClass", {"Name", "Type", "Width", "Clearance", "UpdateId",
            "DifClearance", "MaxUncoupledLength", "Tolerance", "Phase", "Phase_ErrorLength"});
        input.end();
        net_classes_.push_back(rows_.append("NetClass", list, "NetClass", values));
    }
    input.end();
}

void Input::global_user_fields(Reader input, Node schematic) {
    const auto list = rows_.append("GlobalUserFields", schematic, "ShowUserfield_Global");
    while (input.next_kind() == Kind::open) {
        input.begin(u"pt");
        auto values = positional(input, "GlobalUserField", {"Name", "Value", "Show", "Align"});
        input.end();
        (void)rows_.append("GlobalUserField", list, "pt", values);
    }
    input.end();
}

void Input::project_paths(Reader input, Node schematic, bool folders) {
    read_asc_project_paths(input, rows_, schematic, folders);
}

void Input::groups(Reader input, Node schematic) {
    const auto list = rows_.append("SchematicGroups", schematic, "Groups");
    while (input.next_kind() == Kind::open) {
        input.begin(u"Group");
        const auto key = input.integer();
        auto values = positional(input, "SchematicGroup", {"X", "Y"});
        named("SchematicGroup", index_fields(input), values);
        input.end();
        const auto group = rows_.append("SchematicGroup", list, "Group", values);
        if (key < 0) continue;
        auto [entry, inserted] = groups_.try_emplace(key, group);
        if (!inserted) entry->second.reset();
    }
    input.end();
}

void Input::bind_layout(Node row, std::string_view type, std::int64_t page, std::int64_t group) {
    if (page >= 0 && static_cast<std::uint64_t>(page) < pages_.size())
        rows_.resolve(row, "Sheet", pages_[static_cast<std::size_t>(page)]);
    else if (page != -1)
        rows_.update(type, row, {{"Sheet", unresolved(page)}});
    if (group != -1) {
        const auto target = groups_.find(group);
        if (target != groups_.end() && target->second) rows_.resolve(row, "GroupRef", *target->second);
        else rows_.update(type, row, {{"GroupRef", unresolved(group)}});
    }
}

void Input::page_connectors(Reader input, Node schematic) {
    const auto list = rows_.append("PageConnectors", schematic, "PageConnectors");
    while (input.next_kind() == Kind::open) {
        input.begin(u"PageConnector");
        auto values = positional(input, "PageConnector", {"Name", "X", "Y"});
        auto fields = index_fields(input);
        const auto page = integer(fields, u"Page"), group = integer(fields, u"Group");
        const auto bus = integer(fields, u"BusNumber");
        const auto key = integer(fields, u"Number");
        named("PageConnector", std::move(fields), values);
        input.end();
        const auto connector = rows_.append("PageConnector", list, "PageConnector", values);
        bind_layout(connector, "PageConnector", page, group);
        connectivity_.connector_keys.remember(key, connectivity_.connectors.size());
        connectivity_.connectors.push_back({connector, bus});
    }
    input.end();
}

std::optional<Reader> drawing_text(Fields& fields, const Reader& owner) {
    auto lines = take(fields, u"TextLine"), alternate = take(fields, u"TextLines");
    if (lines && alternate) throw asc::Error(owner.position(), "duplicate schematic drawing text lines");
    return lines ? lines : alternate;
}

std::size_t Input::drawing_points(Node shape, std::optional<Reader> points, bool anchor_only) {
    const auto vertices = rows_.append("Points", shape, "Points_New");
    if (!points) return 0;
    std::size_t count = 0;
    while (points->next_kind() == Kind::open) {
        points->begin(u"pt");
        const auto x = number(*points), y = number(*points);
        points->end();
        if (!anchor_only || count == 0) (void)rows_.append("Point", vertices, "pt", {{"X", x}, {"Y", y}});
        ++count;
    }
    points->end();
    return count;
}

void Input::drawing_lines(Node shape, std::optional<Reader> lines, std::u16string_view fallback) {
    const auto collection = rows_.append("TextLines", shape, "TextLine");
    if (!lines) {
        if (!fallback.empty()) (void)rows_.append("TextLine", collection, "pt", {{"Text", fallback}});
        return;
    }
    while (lines->next_kind() == Kind::open) {
        lines->begin(u"pt");
        const auto line = lines->text();
        lines->end();
        (void)rows_.append("TextLine", collection, "pt", {{"Text", line}});
    }
    lines->end();
}

void Input::drawings(Reader input, Node schematic) {
    const auto list = rows_.append("SheetDrawings", schematic, "Shapes");
    std::size_t normalized = 0;
    while (input.next_kind() == Kind::open) {
        input.begin(u"Shape");
        if (input.next_kind() == Kind::atom) (void)input.integer();
        auto fields = index_fields(input);
        const auto page = integer(fields, u"Page"), group = integer(fields, u"Group");
        const auto net = integer(fields, u"RelatedNet"), bus = integer(fields, u"RelatedBus");
        auto name = text(fields, u"Name");
        (void)integer(fields, u"Orientation");
        fields.erase(u"Points");
        auto points = take(fields, u"Points_New");
        auto lines = drawing_text(fields, input);
        Values values;
        named("SheetDrawing", std::move(fields), values);
        input.end();
        const auto shape = rows_.append("SheetDrawing", list, "Shape", values);
        const auto anchored = rows_.integer("SheetDrawing", shape, "Type") == 10;
        if (anchored && (net >= 0 || bus >= 0)) connectivity_.labels.push_back({shape, net, bus});
        else rows_.update("SheetDrawing", shape, {{"NetLabelTarget", net}, {"BusLabelTarget", bus}});
        bind_layout(shape, "SheetDrawing", page, group);
        const auto points_seen = drawing_points(shape, points, anchored);
        if (anchored && points_seen > 1) ++normalized;
        drawing_lines(shape, lines, name);
    }
    input.end();
    if (normalized && diagnostics_.report)
        diagnostics_.report->notices.push_back({"sheet-text-anchor", "asc",
            "Removed redundant bounding points from " + std::to_string(normalized) + " sheet text drawings.", {},
            "Text bounds are calculated from the retained anchor, angle and font settings.", Severity::info,
            Operation::import_, diagnostics_.file, diagnostics_.label});
}

std::size_t Input::table_axis(Reader input, Node table, bool column) {
    const auto list = rows_.append(column ? "ColumnWidths" : "RowHeights", table, column ? "ColWidths" : "RowHeights");
    std::size_t count = 0;
    while (input.next_kind() == Kind::open) {
        input.begin(u"pt");
        const auto size = number(input);
        input.end();
        (void)rows_.append(column ? "ColumnWidth" : "RowHeight", list, "pt", {{column ? "Width" : "Height", size}});
        ++count;
    }
    input.end();
    return count;
}

void Input::table_cell(Reader& input, Node cells, std::size_t rows, std::size_t index) {
    input.begin(u"Cell");
    if (input.count() != rows || input.count() != index / rows || input.count() != index % rows)
        throw asc::Error(input.position(), "invalid schematic ASC table cell coordinates");
    auto values = positional(input, "Cell", {"X1", "Y1", "X2", "Y2"});
    auto fields = index_fields(input);
    auto content = text(fields, u"Text");
    if (auto lines = take(fields, u"TextLine")) {
        content.clear();
        bool first = true;
        while (lines->next_kind() == Kind::open) {
            lines->begin(u"pt");
            if (!first) content.push_back(u'\n');
            first = false;
            content.append(lines->text());
            lines->end();
        }
        lines->end();
    }
    normalize_cell_text(content);
    values.push_back({"Text", std::move(content)});
    named("Cell", std::move(fields), values);
    input.end();
    (void)rows_.append("Cell", cells, "Cell", values);
}

void Input::tables(Reader input, Node schematic) {
    const auto list = rows_.append("Tables", schematic, "Tables");
    while (input.next_kind() == Kind::open) {
        input.begin(u"Table");
        auto fields = index_fields(input);
        const auto page = integer(fields, u"Page"), group = integer(fields, u"Group");
        auto widths = require(fields, u"ColWidths", input);
        auto heights = require(fields, u"RowHeights", input);
        auto cells = require(fields, u"Cells", input);
        Values values;
        named("Table", std::move(fields), values);
        input.end();
        const auto table = rows_.append("Table", list, "Table", values);
        bind_layout(table, "Table", page, group);
        const auto columns = table_axis(widths, table, true), rows = table_axis(heights, table, false);
        if (cells.count() != columns) throw asc::Error(cells.position(), "schematic ASC table column count mismatch");
        const auto grid = rows_.append("TableCells", table, "Cells");
        std::size_t index = 0;
        while (cells.next_kind() == Kind::open) {
            if (rows == 0 || index / rows >= columns)
                throw asc::Error(cells.position(), "too many schematic ASC table cells");
            table_cell(cells, grid, rows, index++);
        }
        if (rows && (index / rows != columns || index % rows != 0))
            throw asc::Error(cells.position(), "incomplete schematic ASC table cells");
        cells.end();
    }
    input.end();
}

Document Input::read_sections(Reader input, bool normalize) {
    Fields header;
    std::optional<Fields> sections;
    bool has_signature = false;
    while (const auto name = input.begin()) {
        if (*name == u"Source") {
            if (has_signature) throw asc::Error(input.position(), "duplicate schematic ASC source");
            read_signature(input);
            has_signature = true;
        } else if (*name == u"Schematic") {
            if (sections) throw asc::Error(input.position(), "duplicate schematic ASC body");
            sections = index_fields(input);
            input.end();
        } else {
            index_field(header, *name, input);
        }
    }
    input.finish();
    if (!has_signature) throw UnsupportedFileError("missing schematic ASC source", {}, "asc");
    if (!sections) throw asc::Error(input.position(), "missing schematic ASC body");
    auto units = require(header, u"Units", input);
    const auto display = units.text();
    if (display != u"mm" && display != u"mil" && display != u"in")
        throw asc::Error(units.position(), "invalid schematic ASC display units");
    units.end();
    auto scale = require(header, u"Scale", input);
    const auto zoom = scale.number();
    if (!zoom.percent) throw asc::Error(scale.position(), "expected percent display scale");
    scale.end();
    Values viewport{{"Scale", zoom.value}};
    named("SchematicDocument", std::move(header), viewport);
    const auto root = rows_.append("SchematicDocument", {}, {}, viewport);
    auto& fields = *sections;
    auto sheets = require(fields, u"Pages", input);
    auto preferences = require(fields, u"Settings", input);
    auto classes = take(fields, u"NetClasses"), labels = take(fields, u"ShowUserfield_Global");
    auto group_list = take(fields, u"Groups"), connectors = take(fields, u"PageConnectors");
    auto shapes = take(fields, u"Shapes"), grids = take(fields, u"Tables");
    auto folders = take(fields, u"ProjectLibs_Folders"), libraries = take(fields, u"ProjectLibs_Libs");
    auto net_records = take(fields, u"Nets"), bus_records = take(fields, u"Buses");
    auto pairs = take(fields, u"DifferentialPairs");
    auto components = take(fields, u"Components");
    auto library_cache = take(fields, u"CacheLib"), links = take(fields, u"DesignCache_Links");
    auto simulator = require(fields, u"ssimulator", input);
    for (auto compatibility : {u"PictureCount", u"ShowText", u"TextAlign", u"ShowText2", u"TextAlign2"})
        (void)integer(fields, compatibility);
    (void)text(fields, u"FieldName1");
    (void)text(fields, u"FieldName2");
    Values options;
    named("Schematic", std::move(fields), options);
    const auto design = rows_.append("Schematic", root, "Schematic", options);
    normalize_schematic_marking_defaults(rows_, design);
    pages(sheets, design);
    auto settings = index_fields(preferences);
    preferences.end();
    options.clear();
    named("Settings", std::move(settings), options);
    (void)rows_.append("Settings", design, "Settings", options);
    if (classes) net_classes(*classes, design);
    if (labels) global_user_fields(*labels, design);
    if (folders) project_paths(*folders, design, true);
    if (libraries) project_paths(*libraries, design, false);
    if (group_list) groups(*group_list, design);
    if (connectors) page_connectors(*connectors, design);
    if (shapes) drawings(*shapes, design);
    if (grids) tables(*grids, design);
    if (components) placed_symbols(*components, design);
    if (net_records) route_owners(*net_records, design, false);
    if (bus_records) route_owners(*bus_records, design, true);
    if (pairs) differential_pairs(*pairs, design);
    bind_pin_net_claims();
    connectivity_.bind(rows_, [this](std::int64_t part, std::int64_t pin) -> std::optional<Node> {
        if (const auto* target = placed_pin(part, pin)) return target->object;
        return {};
    }, false, "asc", normalize ? &diagnostics_ : nullptr);
    if (library_cache) cache(*library_cache, design);
    if (links) cache_links(*links, design);
    simulation(simulator, design);
    auto unavailable = schematic_unavailable_pin_notice(rows_, unavailable_pin_pads_, "asc", diagnostics_);
    auto document = rows_.finish();
    if (normalize)
        modernize_imported_net_routes(document.root().child("Schematic"), "asc", diagnostics_, RouteVisibility::saved);
    if (unavailable) diagnostics_.report->notices.push_back(std::move(*unavailable));
    return document;
}

} // namespace diptrace::detail::schematic_asc

namespace diptrace::detail {

Document read_schematic_asc_sections(std::u16string_view input, const Diagnostics& diagnostics) {
    return schematic_asc::Input(diagnostics).read_sections(asc::Reader(input));
}

} // namespace diptrace::detail

namespace diptrace::schematic {

std::span<const int> asc_read_versions() noexcept { return detail::schematic_asc_input_versions; }

Document read_asc(std::u16string_view input, const AscInputContext& context) {
    return read_asc(asc::Reader(input), context);
}
Document read_asc(asc::Reader input, const AscInputContext& context) {
    try {
        return detail::schematic_asc::Input(context.diagnostics).read_sections(std::move(input), true);
    } catch (const std::exception& error) {
        const auto& diagnostics = context.diagnostics;
        if (diagnostics.report) diagnostics.report->notices.push_back({"import-failed", "asc", error.what(), {},
            "The schematic ASC could not be loaded.", Severity::error, Operation::import_, diagnostics.file, diagnostics.label});
        throw;
    }
}

} // namespace diptrace::schematic
