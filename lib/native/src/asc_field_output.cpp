#include "asc_field_output.hpp"
#include "binary_grid_input.hpp"

#include <diptrace/value.hpp>
#include <diptrace/wire.hpp>

namespace diptrace::detail {

AscFieldOutput::AscFieldOutput(asc::Encoding encoding, const Diagnostics& diagnostics, std::ostream* stream)
    : out(stream ? asc::Writer(*stream, encoding) : asc::Writer{}), notices(diagnostics, "asc"), encoding_(encoding) {
    if (encoding_ != asc::Encoding::windows_1252 && encoding_ != asc::Encoding::unicode)
        throw std::invalid_argument("unsupported ASC text encoding");
}

std::u16string AscFieldOutput::finish_output() {
    if (!out.streaming()) return std::move(out).finish();
    out.finish_stream();
    return {};
}

void AscFieldOutput::real(double value) { out.number_four_decimals(value); }
void AscFieldOutput::begin(std::string_view name) { out.begin(name, record_prefix); }
void AscFieldOutput::count(std::size_t value) { out.integer(static_cast<std::int64_t>(value)); }
std::u16string AscFieldOutput::project(std::u16string value, const Record& owner) const {
    bool sanitized = false;
    for (auto& unit : value) if (unit == u'"' || unit == u'\r' || unit == u'\n') { unit = u'!'; sanitized = true; }
    if (sanitized) notices.add("asc-text-sanitization", "Quotes and line breaks in ASC strings become exclamation marks.", owner,
        "original characters cannot be recovered from ASC; authoring text remains intact");
    if (encoding_ == asc::Encoding::windows_1252) {
        auto encoded = wire::project_windows_1252(value);
        if (encoded != value) notices.add("asc-text-encoding", "ASC strings use Windows-1252 character substitutions.", owner,
            "original characters cannot be recovered from ASC; authoring Unicode remains intact");
        return encoded;
    }
    return value;
}
void AscFieldOutput::text_value(std::u16string value, const Record& owner) { out.text(project(std::move(value), owner)); }
void AscFieldOutput::scalar(const Value& value, const Record& owner) {
    if (const auto* flag = std::get_if<bool>(&value)) out.boolean(*flag);
    else if (const auto* index = std::get_if<std::int64_t>(&value)) out.integer(*index);
    else if (const auto* coordinate = std::get_if<double>(&value)) real(*coordinate);
    else if (const auto* text = std::get_if<std::u16string>(&value)) text_value(*text, owner);
    else throw std::invalid_argument("ASC scalar has no declared output representation");
}
void AscFieldOutput::arguments(const Value& value, const Record& owner) {
    if (const auto* tuple = std::get_if<Tuple>(&value))
        for (const auto& item : *tuple) scalar(item, owner);
    else scalar(value, owner);
}
void AscFieldOutput::value(std::string_view name, const Value& data, const Record& owner) {
    begin(name); arguments(data, owner); out.end();
}
void AscFieldOutput::field(const Record& record, std::string_view name, std::string_view source) {
    value(name, record.get(source.empty() ? name : source), record);
}
void AscFieldOutput::fields(const Record& record, std::initializer_list<std::string_view> names) {
    for (const auto name : names) field(record, name);
}
void AscFieldOutput::optional_text(const Record& record, std::string_view name) {
    auto text = record.get(name, Null{});
    value(name, std::holds_alternative<Null>(text) ? Value{u""} : std::move(text), record);
}

void AscFieldOutput::grid_cell_text(const Record& cell, std::string_view line_list, std::string_view line) {
    auto content = cell.text("Text");
    normalize_cell_text(content);
    std::vector<std::u16string> lines;
    std::u16string legacy;
    if (!content.empty()) {
        const std::u16string_view text(content);
        for (std::size_t first = 0;;) {
            const auto end = text.find(u'\n', first);
            lines.push_back(project(std::u16string(text.substr(first, end - first)), cell));
            if (lines.size() != 1) legacy.push_back(u'!');
            legacy.append(lines.back());
            if (end == text.npos) break;
            first = end + 1;
        }
    }
    if (legacy != content)
        notices.add("asc-cell-text-compatibility", "ASC adapts the redundant legacy cell text.", cell,
            "The line list supplies current cell text.", Severity::info);
    out.begin("Text"); out.text(legacy); out.end();
    out.begin(line_list);
    for (const auto& text : lines) {
        out.begin(line); out.text(text); out.end();
    }
    out.end();
}

void AscFieldOutput::pad_terminals(const Record& owner) {
    begin("PadTerminalCount");
    count(owner.child_count("PadTerminal"));
    for (const auto& terminal : owner.children("PadTerminal")) {
        begin("PadTerminal");
        fields(terminal, {"Type", "X", "Y", "Angle", "ShapeWidth", "ShapeHeight", "ShapeCorner"});
        begin("ShapePoints");
        const auto points = terminal.child_count("ShapePoints") ? terminal.child("ShapePoints").children("pt") : std::vector<Record>{};
        count(points.size());
        for (const auto& point : points) {
            begin("pt"); real(point.number("X")); real(point.number("Y")); out.end();
        }
        out.end_section();
        out.end();
    }
    out.end_section();
}

void AscFieldOutput::mask_segments(const Record& owner) {
    for (const auto name : {"PadMask_TopSegments", "PadMask_BotSegments"}) {
        begin(name);
        if (owner.child_count(name)) {
            const auto collection = owner.child(name);
            count(collection.child_count("pt"));
            for (const auto& segment : collection.children("pt")) {
                begin("pt");
                for (const auto coordinate : {"X1", "Y1", "X2", "Y2"}) real(segment.number(coordinate));
                out.end();
            }
        } else count(0);
        out.end_section();
    }
}

std::int64_t AscFieldOutput::mask_state(const Record& pad, std::string_view name) {
    const auto state = pad.integer(name);
    begin(name);
    out.boolean(state == 2);
    out.integer(state < 3 ? state : 0);
    if (state != 2) out.integer(state);
    out.end();
    return state;
}

void AscFieldOutput::categories(const Record& library) {
    const auto rows = library.child_count("Categories") ? std::optional{library.child("Categories")} : std::nullopt;
    begin("Categories");
    count(rows ? rows->child_count("Category") : 0);
    if (rows) for (const auto& category : rows->children("Category")) {
        begin("Category");
        text_value(category.text("Name"), category);
        out.integer(category.integer("Index"));
        count(category.child_count("Type"));
        for (const auto& type : category.children("Type")) {
            begin("Type");
            text_value(type.text("Name"), type);
            out.integer(type.integer("Index"));
            count(type.child_count("Subtype"));
            for (const auto& subtype : type.children("Subtype")) {
                begin("SubType"); text_value(subtype.text("Name"), subtype);
                out.integer(subtype.integer("Index")); out.end();
            }
            out.end_section();
        }
        out.end_section();
    }
    out.end_section();
}

} // namespace diptrace::detail
