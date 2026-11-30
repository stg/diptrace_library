#pragma once

#include <diptrace/asc.hpp>
#include <diptrace/detail/library_import.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <functional>
#include <map>

namespace diptrace::detail::pcb_asc {

using asc::Kind;
using asc::Reader;
using Node = LibraryImport::Node;
using Fields = std::map<std::u16string_view, Reader>;
using Values = std::vector<NamedValue>;

inline void index_field(Fields& fields, std::u16string_view name, Reader& reader) {
    if (!fields.emplace(name, reader).second)
        throw asc::Error(reader.position(), "duplicate PCB ASC field: " + unicode::to_utf8(name));
    reader.discard_record_body();
}

inline Fields index_fields(Reader& reader) {
    Fields result;
    while (reader.next_kind() == Kind::open) {
        const auto name = *reader.begin();
        index_field(result, name, reader);
    }
    return result;
}

inline std::optional<Reader> take(Fields& fields, std::u16string_view name) {
    auto current = fields.extract(name);
    if (!current.empty()) return std::move(current.mapped());
    return {};
}

inline Reader require(Fields& fields, std::u16string_view name, std::size_t where) {
    if (auto value = take(fields, name)) return *value;
    throw asc::Error(where, "missing PCB ASC field: " + unicode::to_utf8(name));
}

inline void reject_remaining(const Fields& fields) {
    if (!fields.empty())
        throw asc::Error(fields.begin()->second.position(), "unmapped PCB ASC field: " + unicode::to_utf8(fields.begin()->first));
}

inline double length(Reader& reader) {
    const auto where = reader.position();
    const auto value = reader.number();
    if (value.percent) throw asc::Error(where, "expected an unqualified PCB ASC number");
    return value.value;
}

template<class Read>
auto read_field(Reader reader, Read read) {
    auto value = std::invoke(read, reader);
    reader.end();
    return value;
}

inline void consume_empty(std::optional<Reader> reader) {
    if (!reader) return;
    if (reader->next_kind() != Kind::close)
        throw asc::Error(reader->position(), "populated PCB ASC section needs a mapping");
    reader->end();
}

inline void rename(Fields& fields, std::u16string_view from, std::u16string_view to) {
    auto value = fields.extract(from);
    if (value.empty()) return;
    const auto position = value.mapped().position();
    value.key() = to;
    if (!fields.insert(std::move(value)).inserted) throw asc::Error(position, "duplicate PCB ASC field alias");
}

inline Value field_value(Reader input, const FieldDefinition& field) {
    switch (field.kind) {
    case FieldKind::boolean: return read_field(input, &Reader::boolean);
    case FieldKind::integer: return read_field(input, &Reader::strict_integer);
    case FieldKind::number: return read_field(input, length);
    case FieldKind::text: return std::u16string(read_field(input, &Reader::text));
    case FieldKind::integer_or_text:
        if (input.next_kind() == Kind::text) return std::u16string(read_field(input, &Reader::text));
        return read_field(input, &Reader::strict_integer);
    default: throw asc::Error(input.position(), "PCB ASC field requires a specific mapping: " + field.name);
    }
}

inline void add_field(Values& values, const FieldDefinition& field, Reader reader) {
    if (std::ranges::find(values, field.name, &NamedValue::name) != values.end())
        throw asc::Error(reader.position(), "duplicate PCB ASC property: " + field.name);
    values.push_back({field.name, field_value(reader, field)});
}

inline void read_named_fields(LibraryImport& rows, const Fields& fields, std::string_view type, Values& values) {
    for (const auto& [saved, input] : fields) {
        const auto name = unicode::to_utf8(saved);
        const FieldDefinition* field;
        try { field = &rows.definition(type, name); }
        catch (const std::out_of_range&) { throw asc::Error(input.position(), "unmapped PCB ASC field: " + name); }
        add_field(values, *field, input);
    }
}

inline std::int64_t key(Fields& fields, std::u16string_view name, std::int64_t fallback = -1) {
    if (const auto field = take(fields, name)) return read_field(*field, &Reader::strict_integer);
    return fallback;
}

} // namespace diptrace::detail::pcb_asc
