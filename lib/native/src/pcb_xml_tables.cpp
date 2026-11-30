#include "pcb_xml_input.hpp"
#include "pcb_xml_encoder.hpp"
#include "xml_footprint_output.hpp"
#include "xml_grid_output.hpp"

#include <diptrace/detail/library_xml_input.hpp>

namespace diptrace::detail {
namespace {
constexpr auto table_type = "PcbTable";
constexpr auto update_type = "PcbTableUpdate";
constexpr auto member_type = "PcbTableRowComponent";
constexpr std::int64_t custom_table_layer = 4;
constexpr std::string_view layers[]{"Top Assy", "Top Silk", "Bottom Silk", "Bottom Assy", "Non-Signal"};
constexpr std::string_view alignments[]{"Left", "Center", "Right"};
constexpr std::string_view orientations[]{"0", "90", "180", "270"};
constexpr std::string_view document_types[]{"Text", "LayerStack", "BOM", "Pick and Place", "Hole Size"};
constexpr std::string_view document_units[]{"Common", "inch", "mil", "mm"};
constexpr std::string_view component_rows[]{"Components", "Name", "Name and Value", "Name and Pattern", "Name, Value and Pattern"};
constexpr std::string_view placement_rows[]{"All", "Top", "Bottom"};

std::int64_t choice(XMLFields& fields, std::string_view name, std::span<const std::string_view> labels) {
    const auto value = fields.take(name);
    return value ? value->choice(labels) : 0;
}
} // namespace

std::int64_t PcbXmlEncoder::document_layer(const Record& row, std::int64_t custom) const {
    const auto layer = row.get("NonSignalLayer");
    if (std::holds_alternative<Null>(layer) && row.integer("Layer") == custom)
        throw ReferenceError("DIPXML requires a current custom layer at " + row.path());
    const auto key = row.integer("NonSignal");
    if (std::holds_alternative<UnresolvedReference>(layer)) {
        if (row.integer("Layer") == custom || (key >= 0 && board_.child_count("NonSignals")
                && static_cast<std::uint64_t>(key) < board_.child("NonSignals").child_count("NonSignal")))
            throw ReferenceError("DIPXML cannot retain the custom layer selection at " + row.path());
        notices_.add("unresolved-non-signal-layer", "Remembered custom layer is unavailable.", row,
            "The current selection index remains editable.");
    }
    return key;
}

void PcbXmlEncoder::table_font(const Record& row, std::string_view prefix) {
    const std::string base(prefix);
    copy(row, "FontVector", base + "VectorFont", Form::attribute);
    font_size(row, base + "FontSize", Form::attribute);
    const auto stroke = optional_number(row, base + "FontWidth", prefix.empty() ? 0. : -2.);
    out_.attribute("FontWidth", current() && stroke >= 0. ? units_.from_shared(stroke) : stroke);
    copy(row, "FontScale", base + "FontScale", Form::attribute);
    if (!current() && prefix.empty()) length(row, "LineSpacing", {}, Form::attribute);
    else copy(row, "LineSpacing", base + "LineSpacing", Form::attribute);
    const auto mono = optional_boolean(row, base + "FontMono", false);
    if (current()) out_.attribute("FontMono", mono);
    else if (mono) notices_.add("monospaced-font", "Destination omits monospaced table text.", row,
        "The current font settings remain editable.");
    if (optional_integer(row, base + "FontColor", 0) != 0)
        notices_.add("table-font-color", "Destination omits independent table text colors.", row,
            "The text and other font settings remain available.");
}

void PcbXmlEncoder::table_settings(const Record& table) {
    const auto kind = table.integer("DocType");
    const auto update = table.child_count("AutoUpdate") ? table.child("AutoUpdate") : Record{};
    const auto names = kind == 3 ? std::span<const std::string_view>{placement_rows} : std::span<const std::string_view>{component_rows};
    out_.begin("AutoUpdate");
    out_.attribute("Type", xml_label(kind, document_types));
    out_.attribute("Units", xml_label(table.integer("DocUnits"), document_units));
    enumeration(update, "RowType", names, Form::attribute);
    if (update.valid()) {
        fields(update, {"AssemblyVariant", "Header", "BomRowNumber", "BomTotal", "PickMirror", "PickOrigin"}, Form::attribute);
        if (std::holds_alternative<UnresolvedReference>(update.get("Variant")))
            notices_.add("unresolved-assembly-variant", "Table settings retain an unavailable assembly variant.", update,
                "Assign a current variant or clear the selection.");
    } else if (!pcb_children(board_, "AssemblyVariants", "AssemblyVariant").empty()) {
        out_.attribute("AssemblyVariant", std::int64_t{-1});
    }
    for (const auto name : {"PickOffX", "PickOffY"}) length(update, name, {}, Form::attribute);
    fields(update, {"AssemblyName", "Separator"});
    copy(table, "Supplier");
    const auto columns = pcb_children(update, "Columns", "Column");
    if (!columns.empty()) {
        out_.begin("Columns");
        for (const auto& column : columns) {
            out_.begin("Column");
            copy(column, "Type", {}, Form::attribute);
            enumeration(column, "TextAlign", alignments, Form::attribute);
            length(column, "Width", {}, Form::attribute);
            fields(column, {"Name", "Title"});
            out_.end();
        }
        out_.end();
    }
    out_.end();
}

void PcbXmlEncoder::tables() {
    const auto rows = pcb_children(board_, "Tables", "Table");
    if (rows.empty()) return;
    const auto position = [&](const Record& row) {
        for (const auto [x, y] : {std::pair{"X1", "Y1"}, {"X2", "Y2"}}) {
            const auto xy = units_.xml_point({optional_number(row, x, 0.), optional_number(row, y, 0.)});
            out_.attribute(x, xy.x);
            out_.attribute(y, xy.y);
        }
    };
    out_.begin("Tables");
    for (const auto& table : rows) {
        if (!table.boolean("Enabled")) throw ReferenceError("DIPXML requires an enabled table at " + table.path());
        const XmlGridOutput grid(table);
        const auto angle = table.integer("Orientation");
        if (angle < 0 || static_cast<std::uint64_t>(angle) >= std::size(orientations))
            throw std::invalid_argument("DIPXML requires a quarter-turn table orientation at " + table.path());
        out_.begin("Table");
        out_.attribute("Id", table.ordinal());
        out_.attribute("Orientation", orientations[static_cast<std::size_t>(angle)]);
        out_.attribute("NonSignal", document_layer(table, custom_table_layer));
        position(table);
        enumeration(table, "Layer", layers, Form::attribute);
        out_.attribute("TextAlign", xml_label(table.integer("DefAlign"), alignments));
        copy(table, "Group", "GroupId", Form::attribute);
        fields(table, {"Selected", "Locked", "HideBorder", "PanelExclude"}, Form::attribute);
        length(table, "CellWidth", "DefCellWidth", Form::attribute);
        length(table, "CellHeight", "DefCellHeight", Form::attribute);
        table_font(table, "Def");
        copy(table, "FontName", "DefFontName");
        copy(table, "Name");

        table_settings(table);
        const auto members = pcb_children(table, "RowComponents", "Row");
        if (!members.empty()) {
            out_.begin("RowComponents");
            for (const auto& row : members) {
                out_.begin("RowCom");
                for (const auto& item : row.children("Item")) {
                    copy(item, "Item", "ComponentIndex");
                    if (std::holds_alternative<UnresolvedReference>(item.get("Component")))
                        notices_.add("unresolved-table-component", "Table row retains an unavailable component.", item,
                            "Assign a current component or clear the selection.");
                }
                out_.end();
            }
            out_.end();
        }
        grid.axes(out_, units_, false);
        grid.cells(out_, "Cell", [&](const Record& cell) {
            position(cell);
            out_.attribute("TextAlign", xml_label(optional_integer(cell, "Align", 0), alignments));
            table_font(cell, "");
            const auto family = cell.get("FontName", u"");
            if (!std::get<std::u16string>(family).empty()) scalar("FontName", family);
            if (cell.has("Text")) write_xml_cell_text(out_, cell);
            if (optional_boolean(cell, "FOrientation", false) || optional_integer(cell, "FontType", 0) != 0)
                notices_.add("table-cell-text-mode", "Destination stores literal cell text without independent orientation or calculated text mode.",
                    cell, "The current cell and its text remain editable.");
        });
        out_.end();
    }
    out_.end();
}

void PcbXmlInput::add_title_blocks(Node sheet) {
    const auto titles = rows_.append("PcbTitleBlocks", sheet, "TitleBlocks");
    for (std::size_t slot = 0; slot < xml_title_block_names().size(); ++slot) {
        const auto title = begin_record("PcbTitleBlock", titles, "TitleBlock", {"Name", "Width", "Height"});
        (void)rows_.append("ColumnWidths", title, "ColWidths");
        (void)rows_.append("RowHeights", title, "RowHeights");
        (void)rows_.append("PcbTitleCells", title, "Cells");
        (void)rows_.append("PcbTitleFields", title, "Contents");
    }
}

void PcbXmlInput::table_update(XMLFields& f, Node node) {
    auto& table = tables_.back();
    const auto kind = choice(f, "Type", document_types);
    table.variant = f.integer("AssemblyVariant", 0);
    rows_.update(table_type, table.node, {{"DocType", kind}, {"DocUnits", choice(f, "Units", document_units)},
        {"Supplier", f.text("Supplier", u"")}});
    rows_.update(update_type, node, {{"RowType", choice(f, "RowType", kind == 3 ? std::span<const std::string_view>{placement_rows}
        : std::span<const std::string_view>{component_rows})}, {"PickOffX", units_.to_shared(f.number("PickOffX", 0.))},
        {"PickOffY", units_.to_shared(f.number("PickOffY", 0.)) * (legacy_xml_43_ ? -1. : 1.)},
        {"Header", f.boolean("Header", false)}, {"BomRowNumber", f.boolean("BomRowNumber", false)},
        {"BomTotal", f.boolean("BomTotal", false)}, {"PickMirror", f.boolean("PickMirror", false)},
        {"PickOrigin", f.boolean("PickOrigin", false)}, {"AssemblyName", f.text("AssemblyName", u"")},
        {"Separator", f.text("Separator", u"")}});
    if (!f.has("Columns")) (void)rows_.append("PcbTableUpdateColumns", node, "Columns");
}

bool PcbXmlInput::table_record(Frame& row) {
    auto& f = row.fields;
    const auto node = row.node;
    switch (row.tag) {
    case Tag::table: {
        auto& table = tables_.back();
        (void)f.integer("Id", 0);
        table.enabled = f.boolean("Enabled", true);
        table.layer = choice(f, "Layer", layers);
        table.non_signal = f.integer("NonSignal", 0);
        table.group = f.integer("Group", -1);
        const auto length = [&](std::string_view name, double fallback, double sign = 1.) {
            const auto value = f.take(name);
            return value ? sign * units_.to_shared(value->number()) : fallback;
        };
        rows_.update(table_type, node, {{"Enabled", table.enabled}, {"Selected", f.boolean("Selected", false)},
            {"Locked", f.boolean("Locked", false)}, {"HideBorder", f.boolean("HideBorder", false)},
            {"PanelExclude", f.boolean("PanelExclude", false)}, {"Layer", table.layer},
            {"Orientation", choice(f, "Orientation", orientations)}, {"DefAlign", choice(f, "TextAlign", alignments)},
            {"Name", f.text("Name", u"Table")}, {"DefCellWidth", length("CellWidth", 45.)}, {"DefCellHeight", length("CellHeight", 12.)},
            {"X1", length("X1", 0.)}, {"Y1", length("Y1", 0., -1.)}, {"X2", length("X2", 90.)}, {"Y2", length("Y2", 24., -1.)},
            {"DefFontSize", font_size(f).value_or(8.)}, {"DefVectorFont", f.boolean("FontVector", true)},
            {"DefFontMono", f.boolean("FontMono", false)}, {"DefFontName", f.text("FontName", u"Tahoma")},
            {"DefFontWidth", xml_font_stroke(f.number("FontWidth", -2.), units_, current_xml_fields_)},
            {"DefFontScale", f.number("FontScale", 1.)}, {"DefLineSpacing", f.number("LineSpacing", 1.2)},
            {"DefFontColor", std::int64_t{0}}});
        for (const auto name : {"TextWidth", "TextHeight"}) if (const auto extent = f.take(name)) (void)extent->number();
        if (!f.has("AutoUpdate")) {
            XMLFields defaults;
            table_update(defaults, rows_.append(update_type, node, "AutoUpdate"));
        }
        if (!f.has("RowComponents")) (void)rows_.append("PcbTableComponentRows", node, "RowComponents");
        grid_input_->check_shape(row.position);
        grid_input_.reset();
        return true;
    }
    case Tag::table_update:
        table_update(f, node);
        return true;
    case Tag::table_column:
        rows_.update("PcbTableUpdateColumn", node, {{"Type", f.integer("Type", 0)},
            {"TextAlign", choice(f, "TextAlign", alignments)}, {"Width", units_.to_shared(f.number("Width", 0.))},
            {"Name", f.text("Name", u"")}, {"Title", f.text("Title", u"")}});
        return true;
    case Tag::table_row_member:
        tables_.back().members.emplace_back(node, XMLValue(row.content, XMLRole::number, row.position).integer());
        return true;
    default:
        return false;
    }
}

void PcbXmlInput::finish_tables(std::span<const Node> non_signals) {
    if (tables_.empty()) return;
    const auto variants = rows_.children(*rows_.child(board(), "AssemblyVariants"), "AssemblyVariant");
    std::vector<Node> components;
    components.reserve(placements_.size());
    for (const auto& placement : placements_) components.push_back(placement.node);
    std::vector<Node> discard;
    std::size_t missing_components = 0, missing_variants = 0;
    for (const auto& table : tables_) {
        if (!table.enabled) {
            discard.push_back(table.node);
            continue;
        }
        if (table.group >= 0) resolved({table.node, table.group, table.position}, group_keys_, "Group", "table group");
        bind_document_layer(table.node, table_type, table.layer, table.non_signal, non_signals, custom_table_layer, 0);
        for (const auto& [member, key] : table.members)
            bind_pcb_position(rows_, member, member_type, "Component", components, key, missing_components);
        if (table.variant != 0 || !variants.empty())
            bind_pcb_position(rows_, *rows_.child(table.node, "AutoUpdate"), update_type, "Variant", variants, table.variant, missing_variants);
    }
    if (!discard.empty()) rows_.assembler().erase_closed_subtrees(discard);
    if (auto* report = diagnostics_.report) {
        if (missing_components) report->notices.push_back({"unresolved-table-component", "dipxml", "Table rows refer to unavailable components.",
            {}, "Assign a current component or clear the selection.", Severity::warning, Operation::import_, diagnostics_.file, diagnostics_.label});
        if (missing_variants) report->notices.push_back({"unresolved-assembly-variant", "dipxml", "Table settings refer to unavailable named variants.",
            {}, "Assign a current variant or clear the selection.", Severity::warning, Operation::import_, diagnostics_.file, diagnostics_.label});
    }
}

void PcbXmlInput::bind_document_layer(Node node, std::string_view type, std::int64_t layer, std::int64_t saved,
        std::span<const Node> layers, std::int64_t custom, std::int64_t fallback) {
    if (const auto target = non_signal_keys_.find(saved); target != non_signal_keys_.end()) rows_.resolve(node, "NonSignalLayer", target->second);
    else if (layer == custom) {
        if (layers.empty()) rows_.update(type, node, {{"Layer", fallback}});
        else rows_.resolve(node, "NonSignalLayer", layers.back());
        ++normalized_document_layers_;
    } else if (saved >= 0 && !(saved == 0 && layers.empty())) {
        rows_.update(type, node, {{"NonSignalLayer", UnresolvedReference{{{"Index", saved}}}}});
        ++unavailable_document_layers_;
    }
}

void PcbXmlInput::report_document_layers() const {
    if (auto* report = diagnostics_.report) {
        if (normalized_document_layers_) report->notices.push_back({"non-signal-layer-normalization", "dipxml",
            "Replaced unavailable active custom-layer selections on document graphics.", {}, "Current table and dimension contents are retained.",
            Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});
        if (unavailable_document_layers_) report->notices.push_back({"unresolved-non-signal-layer", "dipxml",
            "Retained unavailable remembered custom-layer selections on document graphics.", {}, "Assign NonSignalLayer to repair or clear the selection.",
            Severity::warning, Operation::import_, diagnostics_.file, diagnostics_.label});
    }
}

} // namespace diptrace::detail
