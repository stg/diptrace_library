#include <diptrace/design_geometry.hpp>
#include <diptrace/detail/binary_footprint_input.hpp>
#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/comparison_projection.hpp>
#include <diptrace/detail/dch_compatibility.hpp>
#include <diptrace/detail/eli_compatibility.hpp>
#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/library_output.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/record_hash.hpp>
#include <diptrace/detail/staged_save.hpp>
#include <diptrace/detail/symbol_model.hpp>
#include <diptrace/detail/text_model.hpp>
#include <diptrace/font_service.hpp>
#include <diptrace/io.hpp>
#include <diptrace/query.hpp>
#include <diptrace/unit_view.hpp>
#include <diptrace/wire.hpp>
#include "adapter_options.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/stl/array.h>
#include <nanobind/stl/filesystem.h>
#include <nanobind/stl/map.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/string_view.h>
#include <nanobind/stl/tuple.h>
#include <nanobind/stl/unique_ptr.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>

#include <algorithm>
#include <bit>
#include <cerrno>
#include <functional>
#include <map>
#include <new>
#include <cmath>
#include <numbers>
#include <tuple>
#include <type_traits>
#include <unordered_map>

namespace nb = nanobind;
using namespace diptrace;

namespace {

template<bool binary_grid>
double exact_cardinal_pad_angle(double angle) {
    constexpr auto quarter_turn = std::numbers::pi_v<double> / 2.;
    const auto cardinal = detail::round_integral(angle / quarter_turn) * quarter_turn;
    if (!std::isfinite(cardinal)) return angle;
    const auto stored = binary_grid ? detail::round_four_decimals(cardinal)
                                    : detail::round_integral(cardinal * 1000.) / 1000.;
    return stored == angle ? cardinal : angle;
}

struct PythonRecordWalk {
    RecordWalk walk;
    std::optional<LengthUnit> unit;
};

nb::str python_text(std::u16string_view text) {
    int order = std::endian::native == std::endian::little ? -1 : 1;
    auto* value = PyUnicode_DecodeUTF16(reinterpret_cast<const char*>(text.data()),
        static_cast<Py_ssize_t>(text.size() * sizeof(char16_t)), "surrogatepass", &order);
    if (!value) throw nb::python_error();
    return nb::steal<nb::str>(value);
}

std::u16string native_text(nb::handle text) {
    auto* encoded = PyUnicode_AsEncodedString(text.ptr(), "utf-16-le", "surrogatepass");
    if (!encoded) throw nb::python_error();
    const auto bytes = nb::steal<nb::bytes>(encoded);
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
    std::u16string result(bytes.size() / 2, u'\0');
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i] = static_cast<char16_t>(data[2 * i] | (data[2 * i + 1] << 8));
    return result;
}

struct Recursion {
    Recursion() {
        if (Py_EnterRecursiveCall(" while converting a DipTrace value")) throw nb::python_error();
    }
    ~Recursion() { Py_LeaveRecursiveCall(); }
};

Record record_handle(nb::handle value) {
    if (nb::isinstance<Record>(value)) return nb::cast<Record>(value);
    if (nb::isinstance<UnitRecord>(value)) return nb::cast<const UnitRecord&>(value).model();
    throw nb::type_error("expected a record or unit view");
}

Value native_value(nb::handle value) {
    if (value.is_none()) return Null{};
    if (PyBool_Check(value.ptr())) return value.ptr() == Py_True;
    if (PyLong_Check(value.ptr())) return nb::cast<std::int64_t>(value);
    if (PyFloat_Check(value.ptr())) return nb::cast<double>(value);
    if (PyUnicode_Check(value.ptr())) return native_text(value);
    if (nb::isinstance<Record>(value)) return nb::cast<Record>(value);
    if (nb::isinstance<UnitRecord>(value)) return nb::cast<const UnitRecord&>(value).model();
    if (nb::isinstance<UnresolvedReference>(value)) return nb::cast<UnresolvedReference>(value);
    if (PyList_Check(value.ptr()) || PyTuple_Check(value.ptr())) {
        const Recursion recursion;
        Tuple items;
        for (const auto item : nb::borrow<nb::sequence>(value)) items.push_back(native_value(item));
        return items;
    }
    throw nb::type_error("expected a scalar, record, unresolved reference or tuple");
}

nb::object python_value(const Value& value, std::optional<LengthUnit> units = {}) {
    return std::visit([units](const auto& member) -> nb::object {
        using T = std::decay_t<decltype(member)>;
        if constexpr (std::is_same_v<T, Null>) return nb::none();
        else if constexpr (std::is_same_v<T, std::u16string>) return python_text(member);
        else if constexpr (std::is_same_v<T, Tuple>) {
            nb::list values;
            for (const auto& child : member) values.append(python_value(child, units));
            return nb::tuple(values);
        } else if constexpr (std::is_same_v<T, Record>) {
            if (units) return nb::cast(UnitRecord{member, *units});
            return nb::cast(member, nb::rv_policy::copy);
        } else return nb::cast(member, nb::rv_policy::copy);
    }, value);
}

nb::tuple comparison_fact(const Value& value, const FieldDefinition* definition = nullptr) {
    const auto unit = definition ? std::string_view{definition->unit} : std::string_view{};
    if (const auto* record = std::get_if<Record>(&value))
        return nb::make_tuple("reference", unit, record->path());
    if (const auto* unresolved = std::get_if<UnresolvedReference>(&value)) {
        nb::dict selectors;
        for (const auto& selector : unresolved->selector)
            selectors[nb::cast(selector.name)] = comparison_fact(selector.value);
        return nb::make_tuple("unresolved", unit, selectors);
    }
    // Keep null and each concrete scalar kind distinct, even when Python
    // would compare their values as equal (for example a flag and an integer).
    std::string_view kind = "null";
    if (std::holds_alternative<bool>(value)) kind = "boolean";
    else if (std::holds_alternative<std::int64_t>(value))
        kind = definition && definition->kind == FieldKind::number ? "number" : "integer";
    else if (std::holds_alternative<double>(value)) kind = "number";
    else if (std::holds_alternative<std::u16string>(value)) kind = "text";
    else if (std::holds_alternative<Tuple>(value)) kind = "tuple";
    return nb::make_tuple(kind, unit, python_value(value));
}

void comparison_field(nb::dict& facts, const std::string& path, const Value& value,
                      const FieldDefinition* definition) {
    if (const auto* values = std::get_if<Tuple>(&value); values && !values->empty()) {
        for (std::size_t i = 0; i < values->size(); ++i) {
            const auto* member = definition && i < definition->members.size() ? &definition->members[i] : nullptr;
            const auto key = member ? path + "." + member->name : path + "[" + std::to_string(i) + "]";
            comparison_field(facts, key, (*values)[i], member);
        }
    } else facts[nb::cast(path)] = comparison_fact(value, definition);
}

void comparison_records(nb::dict& facts, const Record& record) {
    const auto path = record.path();
    const auto prefix = path == "/" ? path : path + "/";
    facts[nb::cast(prefix + "@record")] = nb::make_tuple("record", "", record.type());
    for (const auto name : record.field_names())
        if (record.has(name))
            comparison_field(facts, prefix + std::string(name), record.get(name), record.field_definition(name));
    for (const auto& child : record.children()) comparison_records(facts, child);
}

class ModelDifferences {
public:
    explicit ModelDifferences(bool same_schema) : same_schema_(same_schema) {}
    void compare(const Record& before, const Record& after);
    nb::dict before_facts, after_facts;

private:
    std::string_view target_path(const Record& record);
    bool same_value(const Value& before, const Value& after);
    void compare_fields(const Record& before, const Record& after);
    bool same_schema_;
    std::unordered_map<Record, std::string, detail::RecordHash> target_paths_;
};

std::string_view ModelDifferences::target_path(const Record& record) {
    // Targets can be shared by many records. Their paths stay fixed for this comparison.
    const auto [item, inserted] = target_paths_.try_emplace(record);
    if (inserted) item->second = record.path();
    return item->second;
}

bool ModelDifferences::same_value(const Value& before, const Value& after) {
    if (before.index() != after.index()) return false;
    if (const auto* target = std::get_if<Record>(&before))
        return target_path(*target) == target_path(std::get<Record>(after));
    if (const auto* items = std::get_if<Tuple>(&before))
        return std::ranges::equal(*items, std::get<Tuple>(after),
            [this](const Value& a, const Value& b) { return same_value(a, b); });
    return before == after;
}

void ModelDifferences::compare_fields(const Record& before, const Record& after) {
    auto left = before.field_names(), right = after.field_names();
    if (left != right) {
        std::ranges::sort(left);
        std::ranges::sort(right);
    }
    auto a = left.begin(), b = right.begin();
    std::string prefix;
    while (a != left.end() || b != right.end()) {
        std::string_view name;
        std::optional<Value> first, second;
        if (b == right.end() || (a != left.end() && *a < *b)) {
            name = *a++;
            if (before.has(name)) first = before.get(name);
        } else if (a == left.end() || *b < *a) {
            name = *b++;
            if (after.has(name)) second = after.get(name);
        } else {
            name = *a++;
            ++b;
            if (before.has(name)) first = before.get(name);
            if (after.has(name)) second = after.get(name);
        }
        if (!first && !second) continue;
        const bool same = first && second && same_value(*first, *second);
        if (same && same_schema_) continue;
        const auto* left_field = first ? before.field_definition(name) : nullptr;
        const auto* right_field = second ? after.field_definition(name) : nullptr;
        if (same && left_field == right_field) continue;
        if (prefix.empty()) {
            prefix = before.path();
            if (prefix != "/") prefix += '/';
        }
        const auto path = prefix + std::string(name);
        if (first) comparison_field(before_facts, path, *first, left_field);
        if (second) comparison_field(after_facts, path, *second, right_field);
    }
}

void ModelDifferences::compare(const Record& before, const Record& after) {
    if (before == after) return;
    if (before.type() != after.type()) {
        comparison_records(before_facts, before);
        comparison_records(after_facts, after);
        return;
    }
    compare_fields(before, after);
    const auto left = before.children(), right = after.children();
    if (std::ranges::equal(left, right, {}, &Record::kind, &Record::kind)) {
        for (std::size_t index = 0; index < left.size(); ++index) compare(left[index], right[index]);
        return;
    }
    // The model's paths count ordinals independently for each child kind.
    // A changed row count must not shift comparisons of other child kinds.
    using Groups = std::map<std::string_view, std::pair<std::vector<Record>, std::vector<Record>>>;
    Groups groups;
    for (const auto& record : left) groups[record.kind()].first.push_back(record);
    for (const auto& record : right) groups[record.kind()].second.push_back(record);
    for (const auto& [kind, group] : groups) {
        const auto& [a, b] = group;
        const auto common = std::min(a.size(), b.size());
        for (std::size_t index = 0; index < common; ++index) compare(a[index], b[index]);
        for (std::size_t index = common; index < a.size(); ++index) comparison_records(before_facts, a[index]);
        for (std::size_t index = common; index < b.size(); ++index) comparison_records(after_facts, b[index]);
    }
}

std::vector<NamedValue> named_values(const nb::dict& values) {
    std::vector<NamedValue> result;
    result.reserve(values.size());
    for (const auto& [name, value] : values)
        result.push_back({nb::cast<std::string>(name), native_value(value)});
    return result;
}

std::span<const std::uint8_t> input_bytes(const nb::bytes& input) {
    return {reinterpret_cast<const std::uint8_t*>(input.data()), input.size()};
}

using ByteRange = std::tuple<std::size_t, std::size_t, std::size_t, std::size_t>;
// Owner ordinal, cache variant (zero for a placement), height axis and the measured values.
using DchFootprintExtent = std::tuple<std::size_t, std::size_t, bool, double, double>;

struct BinaryChanges {
    std::size_t count = 0;
    std::vector<ByteRange> ranges;
    std::map<std::string_view, std::size_t> accepted_counts;
    std::vector<std::pair<ByteRange, std::string_view>> accepted;

    void accept(ByteRange range, std::string_view rule, std::optional<std::size_t> limit) {
        ++accepted_counts[rule];
        if (!limit || accepted.size() < *limit) accepted.emplace_back(range, rule);
    }

    void compare(std::span<const std::uint8_t> left, std::span<const std::uint8_t> right,
                 std::size_t left_base, std::size_t right_base, std::optional<std::size_t> limit) {
        const auto append = [&](std::size_t start, std::size_t left_end, std::size_t right_end) {
            ++count;
            if (!limit || ranges.size() < *limit)
                ranges.emplace_back(left_base + start, left_base + left_end, right_base + start, right_base + right_end);
        };
        const auto prefix = std::mismatch(left.begin(), left.end(), right.begin(), right.end()).first - left.begin();
        if (left.size() != right.size()) {
            // An insertion can shift all following offsets. Keep the changed
            // span between the common prefix and suffix in both files.
            const auto suffix = std::mismatch(left.rbegin(), left.rend() - prefix,
                right.rbegin(), right.rend() - prefix).first - left.rbegin();
            append(prefix, left.size() - suffix, right.size() - suffix);
            return;
        }

        auto start = left.begin() + prefix;
        while (start != left.end()) {
            const auto offset = start - left.begin();
            const auto same = std::mismatch(start, left.end(), right.begin() + offset,
                std::not_equal_to<>{}).first;
            const auto end = same - left.begin();
            append(offset, end, end);
            start = std::mismatch(same, left.end(), right.begin() + end).first;
        }
    }

    void compare_at_field(std::span<const std::uint8_t> left, std::span<const std::uint8_t> right,
                          ByteRange field, std::string_view rule, std::optional<std::size_t> limit,
                          std::size_t& first, std::size_t& second) {
        const auto [a, b, c, d] = field;
        compare(left.subspan(first, a - first), right.subspan(second, c - second), first, second, limit);
        if (!std::ranges::equal(left.subspan(a, b - a), right.subspan(c, d - c))) accept(field, rule, limit);
        first = b;
        second = d;
    }
};

std::string_view dch_compatibility_rule(detail::DchCompatibilityField field) {
    using Field = detail::DchCompatibilityField;
    switch (field) {
        case Field::footprint_corners: return "dch-footprint-compatibility-corners";
        case Field::geometric_empty_line: return "dch-geometric-empty-line";
        case Field::boundary_pad_group: return "dch-boundary-pad-group";
        case Field::boundary_drawing_kind: return "dch-boundary-drawing-kind";
        case Field::drawing_boundary_pad: return "dch-drawing-boundary-pad";
    }
    throw std::logic_error("unexpected DCH compatibility field");
}

bool compare_dch_compatibility(BinaryChanges& changes, std::span<const std::uint8_t> left,
                               std::span<const std::uint8_t> right, std::optional<std::size_t> limit) {
    std::vector<detail::DchCompatibilitySpan> a, b;
    try {
        a = detail::dch_compatibility_spans(left);
        b = detail::dch_compatibility_spans(right);
    } catch (const std::runtime_error&) {
        return false;
    } catch (const std::logic_error&) {
        return false;
    }
    if (a.empty() || !std::ranges::equal(a, b, {}, &detail::DchCompatibilitySpan::field,
                                                &detail::DchCompatibilitySpan::field)) return false;

    // Both models already agree exactly. Compare every byte outside the
    // matching typed fields, including any bytes between adjacent spans.
    std::size_t first = 0, second = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto x = a[i], y = b[i];
        changes.compare_at_field(left, right, {x.begin, x.end, y.begin, y.end}, dch_compatibility_rule(x.field),
                                 limit, first, second);
    }
    changes.compare(left.subspan(first), right.subspan(second), first, second, limit);
    return true;
}

const detail::DchFootprintOffsets* footprint_offsets(const detail::DchFootprintLayouts& layouts,
                                                      std::size_t owner, std::size_t variant) {
    if (owner == 0) return nullptr;
    if (variant == 0) return owner <= layouts.placed.size() ? &layouts.placed[owner - 1] : nullptr;
    if (owner > layouts.cache_slot_starts.size()) return nullptr;
    const auto start = layouts.cache_slot_starts[owner - 1];
    const auto end = owner < layouts.cache_slot_starts.size() ? layouts.cache_slot_starts[owner] : layouts.cached.size();
    return variant <= end - start ? &layouts.cached[start + variant - 1] : nullptr;
}

using BinaryField = std::pair<ByteRange, std::string_view>;

void prove_normalized_dch_coordinates(std::vector<BinaryField>& fields,
    std::span<const std::uint8_t> left, std::span<const std::uint8_t> right,
    const detail::DchFootprintOffsets& first, const detail::DchFootprintOffsets& second,
    std::size_t axis, double before, double after) {
    if (before == 0. || after == 0. || first.drawings.size() != second.drawings.size()) return;
    constexpr auto size = wire::number_bytes;
    constexpr auto stride = 2 * size;
    const auto normalized = [](double physical, double extent) {
        return static_cast<double>(wire::number_ticks(detail::dch_footprint_compatibility_coordinate(physical / extent))) / 10'000.;
    };
    for (std::size_t i = 0; i != first.drawings.size(); ++i) {
        const auto& a = first.drawings[i];
        const auto& b = second.drawings[i];
        if (a.type != b.type || a.vertex_count != b.vertex_count || !a.physical_points || !b.physical_points) continue;
        const auto bytes = a.vertex_count * stride;
        if (!std::ranges::equal(left.subspan(a.physical_points, bytes), right.subspan(b.physical_points, bytes))) continue;
        const auto corners = detail::dch_used_footprint_corners(a.type);
        for (std::size_t j = 0; j != a.vertex_count; ++j) {
            const auto displacement = j * stride + axis;
            const auto physical = wire::Reader(left.subspan(a.physical_points + displacement, size)).number();
            const auto old_coordinate = normalized(physical, before), new_coordinate = normalized(physical, after);
            if (old_coordinate == new_coordinate) continue;
            const auto prove = [&](std::size_t x, std::size_t y) {
                if (wire::Reader(left.subspan(x, size)).number() == old_coordinate &&
                    wire::Reader(right.subspan(y, size)).number() == new_coordinate)
                    fields.emplace_back(ByteRange{x, x + size, y, y + size}, "dch-footprint-normalized-coordinate");
            };
            if (j < corners) prove(a.corners + displacement, b.corners + displacement);
            prove(a.normalized_points + displacement, b.normalized_points + displacement);
        }
    }
}

bool compare_dch_footprint_extents(BinaryChanges& changes, std::span<const std::uint8_t> left,
                                  std::span<const std::uint8_t> right, std::optional<std::size_t> limit,
                                  std::vector<DchFootprintExtent> extents) {
    detail::DchFootprintLayouts a, b;
    try {
        a = detail::dch_footprint_layouts(left);
        b = detail::dch_footprint_layouts(right);
    } catch (const std::runtime_error&) {
        return false;
    } catch (const std::logic_error&) {
        return false;
    }
    std::vector<BinaryField> fields;
    constexpr auto size = wire::number_bytes;
    for (const auto& [owner, variant, height, before, after] : extents) {
        const auto* old = footprint_offsets(a, owner, variant);
        const auto* saved = footprint_offsets(b, owner, variant);
        if (!old || !saved || before == after) continue;
        const auto axis = height ? size : 0;
        const auto x = old->extent + axis, y = saved->extent + axis;
        if (wire::Reader(left.subspan(x, size)).number() != before ||
            wire::Reader(right.subspan(y, size)).number() != after) continue;
        fields.emplace_back(ByteRange{x, x + size, y, y + size}, "schematic-dch-measured-extent");
        prove_normalized_dch_coordinates(fields, left, right, *old, *saved, axis, before, after);
    }
    if (fields.empty()) return false;
    std::ranges::sort(fields, {}, &BinaryField::first);
    std::size_t first = 0, second = 0;
    for (const auto& [range, rule] : fields) {
        if (std::get<0>(range) < first || std::get<2>(range) < second) continue;
        changes.compare_at_field(left, right, range, rule, limit, first, second);
    }
    changes.compare(left.subspan(first), right.subspan(second), first, second, limit);
    return true;
}

bool compare_eli_symbol_drawing_storage(BinaryChanges& changes, std::span<const std::uint8_t> left,
                                       std::span<const std::uint8_t> right, std::optional<std::size_t> limit) {
    std::vector<detail::EliSymbolDrawingLayout> earlier, saved;
    try {
        earlier = detail::eli_symbol_drawing_layouts(left);
        saved = detail::eli_symbol_drawing_layouts(right);
    } catch (const std::runtime_error&) {
        return false;
    } catch (const std::logic_error&) {
        return false;
    }
    if (earlier.size() != saved.size()) return false;

    std::vector<BinaryField> normalized;
    constexpr std::string_view vacant_slots = "eli-vacant-symbol-drawing-slots";
    for (std::size_t i = 0; i < earlier.size(); ++i) {
        const auto& a = earlier[i];
        const auto& b = saved[i];
        const auto vacant = static_cast<std::size_t>(std::ranges::count(a.records, true, &detail::EliSymbolDrawingRecord::vacant));
        if (a.records.size() - vacant != b.records.size()
                || std::ranges::any_of(b.records, &detail::EliSymbolDrawingRecord::vacant)) continue;
        if (vacant)
            normalized.emplace_back(ByteRange{a.count_begin, a.count_end, b.count_begin, b.count_end}, vacant_slots);
        auto current = b.records.begin();
        const auto end = b.records.empty() ? b.count_end : b.records.back().end;
        for (const auto& record : a.records) {
            if (record.vacant) {
                const auto offset = current == b.records.end() ? end : current->begin;
                normalized.emplace_back(ByteRange{record.begin, record.end, offset, offset}, vacant_slots);
                continue;
            }
            const auto& counterpart = *current++;
            if (record.type == counterpart.type && record.lines == detail::EliGeometricLines::single_empty
                    && counterpart.lines == detail::EliGeometricLines::absent)
                normalized.emplace_back(ByteRange{record.lines_begin, record.lines_end, counterpart.lines_begin,
                                                   counterpart.lines_end}, "eli-geometric-empty-line");
        }
    }
    if (normalized.empty()) return false;

    std::size_t first = 0, second = 0;
    const auto a = detail::binary_library_save_token_offset(left), b = detail::binary_library_save_token_offset(right);
    if (a && b) {
        constexpr auto size = sizeof(std::uint32_t);
        changes.compare_at_field(left, right, {*a, *a + size, *b, *b + size}, "standalone-binary-save-token",
                                 limit, first, second);
    }
    for (const auto& [range, rule] : normalized)
        changes.compare_at_field(left, right, range, rule, limit, first, second);
    changes.compare(left.subspan(first), right.subspan(second), first, second, limit);
    return true;
}

BinaryChanges binary_changes(std::span<const std::uint8_t> left, std::span<const std::uint8_t> right,
                             std::optional<std::size_t> limit, bool model_equal, std::vector<DchFootprintExtent> dch_extents) {
    BinaryChanges changes;
    const auto left_header = detail::binary_header(left), right_header = detail::binary_header(right);
    if (left_header && right_header && left_header->format == right_header->format
            && left_header->version == right_header->version) {
        if (left_header->format == Format::eli && model_equal && left.size() > right.size()
                && compare_eli_symbol_drawing_storage(changes, left, right, limit)) return changes;
        if (left_header->format == Format::dch) {
            if (model_equal && compare_dch_compatibility(changes, left, right, limit)) return changes;
            if (!dch_extents.empty() && compare_dch_footprint_extents(changes, left, right, limit, std::move(dch_extents)))
                return changes;
        }
        const auto a = detail::binary_library_save_token_offset(left), b = detail::binary_library_save_token_offset(right);
        if (a && b) {
            constexpr auto size = sizeof(std::uint32_t);
            if (!std::equal(left.begin() + *a, left.begin() + *a + size, right.begin() + *b))
                changes.accept({*a, *a + size, *b, *b + size}, "standalone-binary-save-token", limit);
            changes.compare(left.first(*a), right.first(*b), 0, 0, limit);
            changes.compare(left.subspan(*a + size), right.subspan(*b + size), *a + size, *b + size, limit);
            return changes;
        }
    }
    changes.compare(left, right, 0, 0, limit);
    return changes;
}

void bind_authoring(nb::module_& module) {
    using OwnedDraft = std::pair<std::string, RecordInit>;
    nb::class_<RecordInit>(module, "RecordInit")
        .def("__init__", [](RecordInit* self, std::string type, const nb::dict& fields,
                           std::vector<OwnedDraft> children) {
            RecordInit draft{std::move(type), named_values(fields), {}};
            draft.children.reserve(children.size());
            for (auto& [kind, record] : children)
                draft.children.push_back({std::move(kind), std::move(record)});
            new (self) RecordInit(std::move(draft));
        }, nb::arg("type"), nb::kw_only(), nb::arg("fields") = nb::dict(), nb::arg("children") = nb::tuple())
        .def_ro("type", &RecordInit::type);

    auto schematic_api = module.def_submodule("schematic");
    schematic_api.def("schematic_schema", schematic::schema);
    schematic_api.def("new_schematic", [](const nb::str& name) { return schematic::new_schematic(native_text(name)); },
        nb::arg("sheet_name") = "Sheet 1");
    schematic_api.def("new_page", [](const nb::str& name) { return schematic::new_page(native_text(name)); },
        nb::arg("name") = "Sheet 1");
    schematic_api.def("new_part", [](nb::handle sheet, const nb::str& name, const nb::str& reference) {
        return schematic::new_part(record_handle(sheet), native_text(name), native_text(reference));
    }, nb::arg("sheet"), nb::arg("name") = "", nb::arg("reference") = "");
    schematic_api.def("new_pin", schematic::new_pin);
    schematic_api.def("new_net", [](const nb::str& name) { return schematic::new_net(native_text(name)); },
        nb::arg("name") = "");
    schematic_api.def("new_shape", [](nb::handle sheet) { return schematic::new_shape(record_handle(sheet)); }, nb::arg("sheet"));
    schematic_api.def("new_wire", [](nb::handle sheet, bool bus) { return schematic::new_wire(record_handle(sheet), bus); },
        nb::arg("sheet"), nb::kw_only(), nb::arg("bus") = false);
    schematic_api.def("assign_net", [](nb::handle pin, nb::handle net) {
        schematic::assign_net(record_handle(pin), net.is_none() ? std::nullopt : std::optional{record_handle(net)});
    }, nb::arg("pin"), nb::arg("net").none() = nb::none());

    auto pcb_api = module.def_submodule("pcb");
    pcb_api.def("pcb_schema", pcb::schema);
    const auto named_draft = [](RecordInit (*factory)(std::u16string)) {
        return [factory](const nb::str& name) { return factory(native_text(name)); };
    };
    pcb_api.def("new_document", pcb::new_document);
    pcb_api.def("new_component", [](const nb::str& name, const nb::str& refdes) {
        return pcb::new_component(native_text(name), native_text(refdes));
    }, nb::arg("name") = "", nb::arg("refdes") = "");
    pcb_api.def("new_pad", [](const nb::str& number, const nb::str& name, double x, double y) {
        return pcb::new_pad(native_text(number), native_text(name), x, y);
    }, nb::arg("number") = "", nb::arg("name") = "", nb::kw_only(), nb::arg("x") = 0., nb::arg("y") = 0.);
    pcb_api.def("new_user_field", [](const nb::str& name, const nb::str& value, std::int64_t kind) {
        return pcb::new_user_field(native_text(name), native_text(value), kind);
    }, nb::arg("name") = "", nb::arg("value") = "", nb::kw_only(), nb::arg("kind") = 0);
    pcb_api.def("new_pattern_drawing", pcb::new_pattern_drawing, nb::kw_only(), nb::arg("kind") = 0);
    pcb_api.def("new_net", named_draft(pcb::new_net), nb::arg("name") = "");
    pcb_api.def("new_trace", pcb::new_trace);
    pcb_api.def("new_point", pcb::new_point, nb::kw_only(), nb::arg("x") = 0., nb::arg("y") = 0., nb::arg("width") = -1.);
    pcb_api.def("new_layer", named_draft(pcb::new_layer), nb::arg("name") = "");
    pcb_api.def("new_via_style", [](const nb::str& name, double size, double hole_size) {
        return pcb::new_via_style(native_text(name), size, hole_size);
    }, nb::arg("name") = "", nb::kw_only(), nb::arg("size") = 0., nb::arg("hole_size") = 0.);
    pcb_api.def("new_net_class", named_draft(pcb::new_net_class), nb::arg("name") = "");
    pcb_api.def("new_pair", named_draft(pcb::new_pair), nb::arg("name") = "");
    pcb_api.def("new_removed_pair", named_draft(pcb::new_removed_pair), nb::arg("name") = "");

    const auto library_defaults = [](auto new_library) {
        return [new_library](const nb::str& name, const nb::str& hint) {
            return new_library(native_text(name), native_text(hint));
        };
    };
    auto component_api = module.def_submodule("component");
    component_api.def("component_schema", component::schema);
    component_api.def("new_library", library_defaults(component::new_library),
        nb::arg("name") = "Library", nb::arg("hint") = "Untitled Library");
    component_api.def("new_component", [](const nb::str& name, const nb::str& reference, const nb::str& part_name) {
        return component::new_component(native_text(name), native_text(reference), native_text(part_name));
    }, nb::arg("name") = "", nb::arg("reference") = "", nb::arg("part_name") = "Part 1");
    component_api.def("new_part", [](const nb::str& name) { return component::new_part(native_text(name)); },
        nb::arg("name") = "Part 1");
    component_api.def("new_pin", component::new_pin);
    component_api.def("new_drawing", component::new_drawing, nb::arg("kind") = 1);
    component_api.def("new_pattern", [](const nb::str& name) { return component::new_pattern(native_text(name)); },
        nb::arg("name") = "");

    auto pattern_api = module.def_submodule("pattern");
    pattern_api.def("pattern_schema", pattern::schema);
    pattern_api.def("new_library", library_defaults(pattern::new_library),
        nb::arg("name") = "Library", nb::arg("hint") = "Untitled Library");
    pattern_api.def("new_pattern", [](const nb::str& name) { return pattern::new_pattern(native_text(name)); },
        nb::arg("name") = "");
    pattern_api.def("new_pad", [](const nb::str& number, const nb::str& name, double x, double y) {
        return pattern::new_pad(native_text(number), native_text(name), x, y);
    }, nb::arg("number") = "", nb::arg("name") = "", nb::arg("x") = 0., nb::arg("y") = 0.);
    pattern_api.def("new_drawing", pattern::new_drawing, nb::arg("kind") = 1);
    pattern_api.def("new_group", pattern::new_group);
    pattern_api.def("new_internal_connection", pattern::new_internal_connection);
    pattern_api.def("new_dimension", pattern::new_dimension);

    component_api.attr("new_pad") = pattern_api.attr("new_pad");
    component_api.attr("new_group") = pattern_api.attr("new_group");
    component_api.attr("new_pattern_drawing") = pattern_api.attr("new_drawing");
    component_api.attr("new_internal_connection") = pattern_api.attr("new_internal_connection");
}

std::optional<LengthUnit> units_for(const Record&) { return {}; }
std::optional<LengthUnit> units_for(const UnitRecord& owner) { return owner.unit(); }

template<class Row>
void bind_fields(nb::class_<Row>& cls) {
    const auto set = [](Row& record, std::string_view name, nb::handle value) {
        record.set(name, native_value(value));
    };
    cls.def("__contains__", &Row::has)
       .def("__getitem__", [](const Row& record, const std::string& name) {
           if (!record.has(name)) throw nb::key_error(name.c_str());
           return python_value(record.get(name), units_for(record));
       })
       .def("__setitem__", set, nb::arg("name"), nb::arg("value").none())
       .def("__delitem__", [](Row& record, const std::string& name) {
           if (!record.has(name)) throw nb::key_error(name.c_str());
           record.remove(name);
       })
       .def("get", [](const Row& record, std::string_view name, nb::object fallback) {
           return record.has(name) ? python_value(record.get(name), units_for(record)) : fallback;
       }, nb::arg("name"), nb::arg("default") = nb::none())
       .def("set", set, nb::arg("name"), nb::arg("value").none())
       .def("has", &Row::has).def("remove", &Row::remove)
       .def("update", [](Row& record, const nb::dict& values) {
           const auto fields = named_values(values);
           record.update(fields);
       });
}

// The profile contains only native objects. Conversions and measurements do
// not call Python and can reuse the same bounded font cache across files.
struct FontLayout {
    std::shared_ptr<const text::Layout> layout;
};

constexpr bool system_fonts_available =
#ifdef DIPTRACE_BINDING_FONTS
    true;
#else
    false;
#endif

void init_font_layout(FontLayout* self, const std::optional<nb::dict>& files, unsigned dpi, text::FontHinting hinting,
                      std::size_t cached_faces, std::size_t cached_font_bytes, double font_scale) {
    std::shared_ptr<const text::SystemFontMetrics> service;
#ifdef DIPTRACE_BINDING_FONTS
    if (files) {
        std::vector<text::FontFile> fonts;
        fonts.reserve(files->size());
        for (const auto& [family, entry] : *files) {
            if (nb::isinstance<nb::tuple>(entry)) {
                const auto face = nb::cast<std::pair<std::filesystem::path, unsigned>>(entry);
                fonts.push_back({native_text(family), face.first, face.second});
            } else fonts.push_back({native_text(family), nb::cast<std::filesystem::path>(entry)});
        }
        service = std::make_shared<text::FontService>(std::move(fonts),
            text::FontServiceOptions{dpi, hinting, cached_faces, cached_font_bytes});
    }
#else
    (void)dpi;
    (void)hinting;
    (void)cached_faces;
    (void)cached_font_bytes;
    if (files) throw std::runtime_error("this build does not include the optional system font service");
#endif
    new (self) FontLayout{std::make_shared<text::Layout>(std::move(service), 10, font_scale)};
}

std::shared_ptr<const text::Layout> layout_for(const FontLayout* fonts) {
    return fonts ? fonts->layout : nullptr;
}

nb::object optional_text(const std::optional<std::u16string>& value) {
    if (value) return python_text(*value);
    return nb::none();
}

RefDesMode refdes_mode(std::string_view mode) {
    if (mode == "number") return RefDesMode::number;
    if (mode == "existing") return RefDesMode::existing;
    if (mode == "free") return RefDesMode::free;
    throw std::invalid_argument("RefDes mode must be number, existing or free");
}

void bind_refdes(nb::module_& module) {
    module.def("split_refdes", [](const nb::str& reference) {
        const auto key = split_refdes(native_text(reference));
        const std::string digits(key.counter.begin(), key.counter.end());
        auto* integer = PyLong_FromString(digits.c_str(), nullptr, 10);
        if (!integer) throw nb::python_error();
        return nb::make_tuple(python_text(key.prefix), nb::steal<nb::int_>(integer));
    }, nb::arg("reference"));
    nb::class_<RefDesFamily>(module, "RefDesFamily")
        .def_prop_ro("prefix", [](const RefDesFamily& family) { return python_text(family.prefix()); })
        .def("matches", [](const RefDesFamily& family, nb::handle reference) {
            return reference.is_none() ? family.matches() : family.matches(native_text(reference));
        }, nb::arg("reference").none() = nb::none())
        .def("designators", [](const RefDesFamily& family) {
            nb::list result;
            for (const auto& name : family.designators()) result.append(python_text(name));
            return result;
        })
        .def("__contains__", [](const RefDesFamily& family, nb::handle reference) {
            return PyUnicode_Check(reference.ptr()) && family.contains(native_text(reference));
        }, nb::arg("reference").none())
        .def("first", [](const RefDesFamily& family) { return optional_text(family.first()); })
        .def("last", [](const RefDesFamily& family) { return optional_text(family.last()); })
        .def("first_free", [](const RefDesFamily& family, nb::handle start) {
            if (!PyLong_CheckExact(start.ptr())) throw std::invalid_argument("RefDes counter must be a nonnegative integer");
            return python_text(family.first_free(native_text(nb::str(start))));
        }, nb::arg("start") = 1)
        .def("next", [](const RefDesFamily& family, const nb::str& reference, std::string_view mode) {
            return optional_text(family.next(native_text(reference), refdes_mode(mode)));
        }, nb::arg("reference"), nb::kw_only(), nb::arg("mode"))
        .def("previous", [](const RefDesFamily& family, const nb::str& reference, std::string_view mode) {
            return optional_text(family.previous(native_text(reference), refdes_mode(mode)));
        }, nb::arg("reference"), nb::kw_only(), nb::arg("mode"));
}

std::vector<Criterion> native_criteria(nb::handle where) {
    if (where.is_none() || PyCallable_Check(where.ptr())) return {};
    if (!nb::isinstance<nb::dict>(where)) return nb::cast<std::vector<Criterion>>(where);
    const auto fields = nb::borrow<nb::dict>(where);
    std::vector<Criterion> result;
    result.reserve(fields.size());
    for (const auto& [field, value] : fields)
        result.push_back({nb::cast<std::string>(field), Comparison::equal, native_value(value)});
    return result;
}

template<class Row>
void filter_callable(std::vector<Row>& records, const nb::object& where) {
    if (!PyCallable_Check(where.ptr())) return;
    std::erase_if(records, [&](const Row& record) {
        const auto result = where(Row(record));
        const auto truth = PyObject_IsTrue(result.ptr());
        if (truth < 0) throw nb::python_error();
        return truth == 0;
    });
}

const Record& query_root(const Record& record) { return record; }
Record query_root(const Document& doc) { return doc.root(); }
const UnitRecord& query_root(const UnitRecord& record) { return record; }

struct UnitDocument {
    nb::object model;
    LengthUnit unit;
    const Document& document() const { return nb::cast<const Document&>(model); }
    UnitRecord root() const { return UnitRecord{document().root(), unit}; }
};

UnitRecord query_root(const UnitDocument& doc) { return doc.root(); }

LengthUnit view_unit(std::optional<std::string_view> name) {
    if (name) return length_unit(*name);
    // The preferred unit belongs to the Python execution context. The core
    // still uses canonical lengths, and standalone bindings default to mm.
    const auto package_name = nb::str("diptracelib.common.measurements");
    if (auto* package = PyImport_GetModule(package_name.ptr())) {
        const auto preference = nb::steal<nb::object>(package).attr("get_default_units")();
        return length_unit(nb::cast<std::string>(preference));
    }
    if (PyErr_Occurred()) throw nb::python_error();
    return LengthUnit::mm;
}

template<class Owner>
void bind_search(nb::class_<Owner>& cls) {
    const auto select = [](const Owner& owner, std::string_view path, const nb::object& where) {
        const auto& root = query_root(owner);
        const auto criteria = native_criteria(where);
        auto records = [&] {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(root)>, UnitRecord>) return root.select(path, criteria);
            else return diptrace::select(root, path, criteria);
        }();
        filter_callable(records, where);
        return records;
    };
    cls.def("select", select, nb::arg("path"), nb::kw_only(), nb::arg("where") = nb::none())
       .def("one", [select](const Owner& owner, std::string_view path, const nb::object& where) {
           auto records = select(owner, path, where);
           if (records.size() != 1) throw std::out_of_range("expected exactly one record for selector " + std::string(path) +
               ", found " + std::to_string(records.size()));
           return std::move(records.front());
       }, nb::arg("path"), nb::kw_only(), nb::arg("where") = nb::none())
       .def("find_all", [](const Owner& owner, std::optional<std::string_view> kind, bool recursive, const nb::object& where) {
           const auto& root = query_root(owner);
           const auto criteria = native_criteria(where);
           auto records = [&] {
               if constexpr (std::is_same_v<std::remove_cvref_t<decltype(root)>, UnitRecord>)
                   return root.find_all(kind.value_or(""), recursive, criteria);
               else return diptrace::find_all(root, kind.value_or(""), recursive, criteria);
           }();
           filter_callable(records, where);
           return records;
       }, nb::arg("kind") = nb::none(), nb::kw_only(),
           nb::arg("recursive") = (std::is_same_v<Owner, Document> || std::is_same_v<Owner, UnitDocument>),
           nb::arg("where") = nb::none());
}

void attach_file_error(const std::exception_ptr& caught, void* type) {
    try {
        std::rethrow_exception(caught);
    } catch (const UnsupportedFileError& error) {
        const auto cls = nb::borrow<nb::object>(static_cast<PyObject*>(type));
        const auto result = cls(error.what());
        result.attr("family") = nb::cast(error.family);
        result.attr("format") = nb::cast(error.format);
        result.attr("version") = nb::cast(error.version);
        result.attr("reason") = nb::cast(error.reason);
        PyErr_SetObject(cls.ptr(), result.ptr());
    }
}

void translate_filesystem_error(const std::exception_ptr& caught, void*) {
    try {
        std::rethrow_exception(caught);
    } catch (const std::filesystem::filesystem_error& error) {
        const auto condition = error.code().default_error_condition();
        const auto filename = nb::str(nb::cast(error.path1()));
        const int previous_errno = errno;
        errno = condition.category() == std::generic_category() && condition.value() ? condition.value() : EIO;
        PyErr_SetFromErrnoWithFilenameObject(PyExc_OSError, filename.ptr());
        errno = previous_errno;
    }
}

template<class DecodeError>
void translate_invalid_design(const std::exception_ptr& caught, void*) {
    try {
        std::rethrow_exception(caught);
    } catch (const DecodeError& error) {
        PyErr_SetString(PyExc_ValueError, error.what());
    }
}

auto notices_at(Severity severity) {
    return [severity](const ConversionReport& report) {
        std::vector<ConversionNotice> selected;
        for (const auto& notice : report.notices)
            if (notice.severity == severity) selected.push_back(notice);
        return selected;
    };
}

void bind_geometry(nb::module_& module) {
    using Coordinates = std::pair<double, double>;
    using geometry::Bounds;
    nb::class_<Bounds>(module, "Bounds")
        .def(nb::init<double, double, double, double>(), nb::arg("left"), nb::arg("top"), nb::arg("right"), nb::arg("bottom"))
        .def_ro("left", &Bounds::left).def_ro("top", &Bounds::top).def_ro("right", &Bounds::right).def_ro("bottom", &Bounds::bottom)
        .def_prop_ro("width", &Bounds::width).def_prop_ro("height", &Bounds::height)
        .def_prop_ro("center", [](const Bounds& bounds) {
            const auto [x, y] = bounds.center();
            return Coordinates{x, y};
        })
        .def("union", &Bounds::united, nb::arg("other"))
        .def("__eq__", [](const Bounds& left, const Bounds& right) { return left == right; }, nb::is_operator())
        .def_static("from_points", [](const nb::iterable& points) {
            std::vector<geometry::Point> vertices;
            for (const auto point : points) {
                const auto [x, y] = nb::cast<Coordinates>(point);
                vertices.push_back({x, y});
            }
            return geometry::point_bounds(vertices);
        }, nb::arg("points"));
    module.def("circular_arc_bounds", [](Coordinates start, Coordinates middle, Coordinates end) {
        return geometry::circular_arc_bounds({start.first, start.second}, {middle.first, middle.second}, {end.first, end.second});
    }, nb::arg("start"), nb::arg("middle"), nb::arg("end"));
    module.def("ellipse_points", [](Coordinates first, Coordinates opposite, std::int64_t segments, bool closed) {
        nb::list result;
        for (const auto [x, y] : geometry::ellipse_points({first.first, first.second}, {opposite.first, opposite.second}, segments, closed))
            result.append(nb::make_tuple(x, y));
        return nb::tuple(result);
    }, nb::arg("first"), nb::arg("opposite"), nb::kw_only(), nb::arg("segments") = 30, nb::arg("closed") = false);
    module.def("symbol_bounds", nb::overload_cast<const Record&>(&geometry::symbol_bounds), nb::arg("part"));
    module.def("symbol_bounds", nb::overload_cast<const UnitRecord&>(&geometry::symbol_bounds), nb::arg("part"));
    module.def("pattern_bounds", nb::overload_cast<const Record&>(&geometry::pattern_bounds), nb::arg("pattern"));
    module.def("pattern_bounds", nb::overload_cast<const UnitRecord&>(&geometry::pattern_bounds), nb::arg("pattern"));
    module.def("_standalone_asc_footprint_bounds", [](const Record& pattern) {
        return detail::standalone_asc_footprint_bounds(pattern, {pattern.number("OriginX"), pattern.number("OriginY")});
    }, nb::arg("pattern"));
    module.def("_pcb_cardinal_footprint_bounds", [](const Record& pattern, bool binary_grid) {
        const auto restore_angle = binary_grid ? exact_cardinal_pad_angle<true> : exact_cardinal_pad_angle<false>;
        return detail::footprint_body_bounds(pattern, {.restore_pad_angle = restore_angle});
    }, nb::arg("pattern"), nb::kw_only(), nb::arg("binary_grid"));
    module.def("_schematic_asc_sheet_text_box", [](const Record& drawing, int turns, const FontLayout* fonts) {
        static const text::Layout default_layout;
        const auto family = drawing.text("FontName");
        const auto style = detail::library_text_style(drawing, family, true, false);
        const auto& layout = fonts ? *fonts->layout : default_layout;
        const auto bounds = detail::drawing_text_bounds(drawing, layout, text::DrawingKind::symbol,
            false, &style, turns * (std::numbers::pi / 2.));
        return std::array{detail::four_decimal_units(bounds.left), detail::four_decimal_units(bounds.top),
                          detail::four_decimal_units(bounds.right), detail::four_decimal_units(bounds.bottom)};
    }, nb::arg("drawing"), nb::arg("turns"), nb::arg("font_layout") = nb::none());
    module.def("_asc_vector_line_heights", [](double size, double pen) {
        static const text::Layout layout;
        const std::array<std::u16string_view, 1> lines{u"M"};
        const text::Drawing drawing{.lines = lines, .style = {.size = size, .width = pen}};
        return std::array{
            layout.with_default_vector(text::VectorProfile::earlier).legacy_pattern_bounds(drawing).height(),
            layout.with_default_vector(text::VectorProfile::current).legacy_pattern_bounds(drawing).height()};
    }, nb::arg("size"), nb::arg("pen"));
    module.def("_standalone_xml_footprint_bounds", [](const Record& pattern, bool attached) {
        return detail::footprint_body_bounds(pattern, detail::standalone_xml_footprint_projection(attached));
    }, nb::arg("pattern"), nb::kw_only(), nb::arg("attached"));
    module.def("_standalone_xml_footprint_center", [](const Record& pattern, bool attached,
                                                      std::string_view units) -> std::optional<Coordinates> {
        std::optional<geometry::Bounds> arcs;
        const auto body = detail::footprint_body_bounds(pattern, detail::standalone_xml_footprint_projection(attached), &arcs);
        if (!body) return std::nullopt;
        const auto [x, y] = detail::standalone_xml_footprint_center(*body, arcs, LengthScale{length_unit(units)});
        return Coordinates{x, y};
    }, nb::arg("pattern"), nb::kw_only(), nb::arg("attached"), nb::arg("units"));
    module.def("_standalone_xml_projected_footprint_bounds", [](const Record& pattern, Coordinates shift, bool attached) {
        auto projection = detail::standalone_xml_footprint_projection(attached);
        projection.offset = {shift.first, shift.second};
        projection.number = detail::round_four_decimals;
        projection.restore_pad_angle = detail::restore_stored_degree_angle;
        return detail::footprint_body_bounds(pattern, projection);
    }, nb::arg("pattern"), nb::arg("shift"), nb::kw_only(), nb::arg("attached"));
    module.def("_standalone_xml_projected_symbol_bounds", [](const Record& part, Coordinates shift,
                                                            const std::optional<std::string>& units) {
        detail::PhysicalProjection projection{.offset = {shift.first, shift.second}};
        if (units) projection.xml_readback.emplace(length_unit(*units));
        else projection.number = detail::round_four_decimals;
        return detail::symbol_body_bounds(part, projection);
    }, nb::arg("part"), nb::arg("shift"), nb::kw_only(), nb::arg("units") = nb::none());
    module.def("_standalone_binary_footprint_center", [](const Record& pattern) -> std::optional<Coordinates> {
        const auto bounds = detail::standalone_binary_footprint_bounds(pattern,
            {pattern.number("OriginX"), pattern.number("OriginY")}, true);
        if (!bounds) return std::nullopt;
        const auto [x, y] = bounds->center();
        return Coordinates{x, y};
    }, nb::arg("pattern"));
    module.def("_standalone_binary_symbol_origin", [](const Record& part) {
        const auto bounds = detail::symbol_body_bounds(part);
        const auto center = bounds ? bounds->center() : geometry::Point{};
        const auto projected = detail::symbol_body_bounds(part, {center, detail::round_four_decimals});
        const auto reopened = projected ? projected->center() : geometry::Point{};
        return Coordinates{detail::round_four_decimals(part.number("Origin_X") - center.x) - reopened.x,
                           detail::round_four_decimals(part.number("Origin_Y") - center.y) - reopened.y};
    }, nb::arg("part"));
}

struct RemovedRoutePointView {
    schematic::RemovedRoutePoint removed;
    std::optional<LengthUnit> unit;

    nb::object view(const Record& record) const {
        return unit ? nb::cast(UnitRecord{record, *unit}) : nb::cast(record);
    }
};

void bind_route_cleanup(nb::module_& module) {
    nb::class_<RemovedRoutePointView>(module, "RemovedRoutePoint")
        .def_prop_ro("line", [](const RemovedRoutePointView& row) { return row.view(row.removed.line); })
        .def_prop_ro("point", [](const RemovedRoutePointView& row) { return row.view(row.removed.point); })
        .def_prop_ro("position", [](const RemovedRoutePointView& row) { return row.removed.position; });
    const auto coalesce = [](Document& doc, bool enabled_only, std::optional<LengthUnit> unit) {
        nb::list result;
        for (auto& row : schematic::coalesce_routes(doc, enabled_only))
            result.append(nb::cast(RemovedRoutePointView{std::move(row), unit}));
        return nb::tuple(result);
    };
    module.def("coalesce_routes", [coalesce](Document& doc, bool enabled_only) {
        return coalesce(doc, enabled_only, std::nullopt);
    }, nb::arg("document"), nb::kw_only(), nb::arg("enabled_only") = false);
    module.def("coalesce_routes", [coalesce](const UnitDocument& doc, bool enabled_only) {
        return coalesce(nb::cast<Document&>(doc.model), enabled_only, doc.unit);
    }, nb::arg("document"), nb::kw_only(), nb::arg("enabled_only") = false);
}

} // namespace

NB_MODULE(_diptrace_native, module) {
    const nb::exception<UnsupportedFileError> file_error(module, "UnsupportedFileError", PyExc_ValueError);
    nb::register_exception_translator(attach_file_error, file_error.ptr());
    nb::register_exception_translator(translate_filesystem_error);
    nb::register_exception_translator(translate_invalid_design<wire::ReadError>);
    nb::register_exception_translator(translate_invalid_design<asc::Error>);
    nb::register_exception_translator(translate_invalid_design<xml::Error>);
    nb::exception<ReferenceError>(module, "ReferenceError", PyExc_ValueError);

    nb::enum_<Family>(module, "Family")
        .value("schematic", Family::schematic).value("pcb", Family::pcb)
        .value("component", Family::component).value("pattern", Family::pattern);
    nb::enum_<Format>(module, "Format")
        .value("dch", Format::dch).value("dip", Format::dip).value("eli", Format::eli).value("lib", Format::lib)
        .value("asc", Format::asc).value("dchxml", Format::dchxml).value("dipxml", Format::dipxml)
        .value("elixml", Format::elixml).value("libxml", Format::libxml);
    nb::enum_<Severity>(module, "Severity")
        .value("info", Severity::info).value("warning", Severity::warning).value("error", Severity::error);
    nb::enum_<Operation>(module, "Operation").value("read", Operation::import_).value("write", Operation::export_);
    nb::enum_<asc::Encoding>(module, "AscEncoding")
        .value("windows_1252", asc::Encoding::windows_1252).value("unicode", asc::Encoding::unicode);
    nb::enum_<text::FontHinting>(module, "FontHinting")
        .value("none", text::FontHinting::none).value("normal", text::FontHinting::normal)
        .value("monochrome", text::FontHinting::monochrome).value("light", text::FontHinting::light);
    module.attr("system_fonts_available") = system_fonts_available;
    constexpr text::FontServiceOptions font_defaults;
    nb::class_<FontLayout>(module, "FontLayout")
        .def("__init__", init_font_layout, nb::arg("files").none() = nb::none(), nb::kw_only(), nb::arg("dpi") = font_defaults.dpi,
            nb::arg("hinting") = font_defaults.hinting, nb::arg("cached_faces") = font_defaults.cached_faces,
            nb::arg("cached_font_bytes") = font_defaults.cached_font_bytes, nb::arg("font_scale") = 1.);

    nb::enum_<Comparison>(module, "Comparison")
        .value("equal", Comparison::equal).value("not_equal", Comparison::not_equal)
        .value("less", Comparison::less).value("less_equal", Comparison::less_equal)
        .value("greater", Comparison::greater).value("greater_equal", Comparison::greater_equal)
        .value("present", Comparison::present).value("absent", Comparison::absent);
    nb::class_<Criterion>(module, "Criterion")
        .def("__init__", [](Criterion* self, std::string field, Comparison comparison, nb::handle value) {
            new (self) Criterion{std::move(field), comparison, native_value(value)};
        }, nb::arg("field"), nb::arg("comparison") = Comparison::equal, nb::arg("value").none() = nb::none());

    nb::enum_<FieldKind>(module, "FieldKind")
        .value("boolean", FieldKind::boolean).value("integer", FieldKind::integer)
        .value("number", FieldKind::number).value("text", FieldKind::text)
        .value("reference", FieldKind::reference).value("integer_or_text", FieldKind::integer_or_text)
        .value("tuple", FieldKind::tuple).value("integer_or_reference", FieldKind::integer_or_reference);
    nb::class_<FieldDefinition>(module, "FieldDefinition")
        .def_ro("name", &FieldDefinition::name).def_ro("kind", &FieldDefinition::kind)
        .def_ro("required", &FieldDefinition::required).def_ro("nullable", &FieldDefinition::nullable)
        .def_ro("unit", &FieldDefinition::unit).def_ro("description", &FieldDefinition::description)
        .def_ro("members", &FieldDefinition::members).def_ro("item_kind", &FieldDefinition::item_kind)
        .def_ro("length", &FieldDefinition::length)
        .def_prop_ro("unit_only_nonnegative", [](const FieldDefinition& field) {
            return field.unit_condition == UnitCondition::nonnegative;
        })
        .def_ro("ordinal_on_null", &FieldDefinition::ordinal_on_null)
        .def_prop_ro("has_default", [](const FieldDefinition& field) { return field.default_value.has_value(); })
        .def_prop_ro("default", [](const FieldDefinition& field) -> nb::object {
            return field.default_value ? python_value(*field.default_value) : nb::none();
        })
        .def_prop_ro("choices", [](const FieldDefinition& field) {
            nb::list choices;
            for (const auto& value : field.choices) choices.append(python_value(value));
            return nb::tuple(choices);
        })
        .def_prop_ro("unit_sentinels", [](const FieldDefinition& field) {
            nb::list sentinels;
            for (const auto& value : field.unit_sentinels) sentinels.append(python_value(value));
            return nb::tuple(sentinels);
        });
    nb::class_<ChildDefinition>(module, "ChildDefinition")
        .def_ro("name", &ChildDefinition::name).def_ro("types", &ChildDefinition::types)
        .def_ro("minimum", &ChildDefinition::minimum).def_ro("maximum", &ChildDefinition::maximum);
    nb::class_<ComputedFieldDefinition>(module, "ComputedFieldDefinition")
        .def_ro("name", &ComputedFieldDefinition::name).def_ro("writable", &ComputedFieldDefinition::writable);
    nb::class_<Schema>(module, "Schema")
        .def("record_types", &Schema::record_types)
        .def("field_definitions", &Schema::field_definitions, nb::arg("type"))
        .def("computed_fields", &Schema::computed_fields, nb::arg("type"))
        .def("child_definitions", &Schema::child_definitions, nb::arg("type"))
        .def("reference_targets", &Schema::reference_targets, nb::arg("type"), nb::arg("field"));

    nb::class_<ConversionNotice>(module, "ConversionNotice")
        .def_ro("rule", &ConversionNotice::rule).def_ro("format", &ConversionNotice::format)
        .def_ro("destination", &ConversionNotice::format)
        .def_ro("message", &ConversionNotice::message).def_ro("paths", &ConversionNotice::paths)
        .def_ro("recoverability", &ConversionNotice::recoverability)
        .def_ro("severity", &ConversionNotice::severity).def_ro("operation", &ConversionNotice::operation)
        .def_ro("file", &ConversionNotice::file).def_ro("label", &ConversionNotice::label);
    nb::class_<ConversionReport>(module, "ConversionReport")
        .def(nb::init<>())
        .def_prop_ro("notices", [](const ConversionReport& report) { return report.notices; })
        .def_prop_ro("infos", notices_at(Severity::info)).def_prop_ro("warnings", notices_at(Severity::warning))
        .def_prop_ro("errors", notices_at(Severity::error))
        .def("clear", &ConversionReport::clear);

    nb::class_<UnresolvedReference>(module, "UnresolvedReference")
        .def_prop_ro("selectors", [](const UnresolvedReference& value) {
            nb::dict selectors;
            for (const auto& item : value.selector) selectors[nb::cast(item.name)] = python_value(item.value);
            return selectors;
        });
    module.def("unresolved", [](const nb::dict& selectors) { return UnresolvedReference{named_values(selectors)}; });

    nb::class_<PythonRecordWalk>(module, "_RecordWalk")
        .def("__iter__", [](nb::handle self) { return nb::borrow<nb::object>(self); })
        .def("__next__", [](PythonRecordWalk& iterator) -> nb::object {
            auto next = iterator.walk.next();
            if (!next) throw nb::stop_iteration();
            if (iterator.unit) return nb::cast(UnitRecord{std::move(*next), *iterator.unit});
            return nb::cast(std::move(*next));
        });

    nb::class_<Record> record_class(module, "Record");
    record_class
        .def_prop_ro("type", &Record::type).def_prop_ro("kind", &Record::kind)
        .def_prop_ro("path", &Record::path).def_prop_ro("ordinal", &Record::ordinal).def_prop_ro("parent", &Record::parent)
        .def("__eq__", [](const Record& left, const Record& right) { return left == right; }, nb::is_operator())
        .def("field_names", &Record::field_names, nb::arg("include_absent") = false)
        .def("field_definition", [](const Record& record, std::string_view name) -> std::optional<FieldDefinition> {
            const auto* definition = record.field_definition(name);
            return definition ? std::optional{*definition} : std::nullopt;
        }, nb::arg("name"))
        .def("in_units", [](const Record& record, std::optional<std::string_view> units) {
            return UnitRecord{record, view_unit(units)};
        }, nb::arg("units") = nb::none())
        .def("target", &Record::target)
        .def("incoming", &Record::incoming)
        .def("child_count", &Record::child_count, nb::arg("kind") = "")
        .def("child", &Record::child, nb::arg("kind"), nb::arg("ordinal") = 0)
        .def("children", &Record::children, nb::arg("kind") = "")
        .def("walk", [](const Record& record, bool include_self) {
            return PythonRecordWalk{record.walk(include_self), std::nullopt};
        }, nb::kw_only(), nb::arg("include_self") = false)
        .def("append", &Record::append, nb::arg("kind"), nb::arg("record"))
        .def("add", &Record::add, nb::arg("kind"), nb::arg("record"), nb::arg("ordinal") = nb::none())
        .def("move_to", &Record::move_to, nb::arg("parent"), nb::arg("kind"), nb::arg("ordinal") = nb::none())
        .def("copy_to", &Record::copy_to, nb::arg("parent"), nb::arg("kind"), nb::arg("ordinal") = nb::none())
        .def("detach", &Record::detach).def("erase", &Record::erase).def("clone", &Record::clone);

    nb::class_<ReferenceUse>(module, "ReferenceUse")
        .def_prop_ro("source", [](const ReferenceUse& use) { return use.source; })
        .def_ro("name", &ReferenceUse::name);
    nb::class_<Document> document_class(module, "Document");
    document_class
        .def_prop_ro("root", &Document::root).def_prop_ro("family", document_family)
        .def_prop_ro("schema", &Document::schema)
        .def_prop_ro("complete", [](const Document&) { return true; })
        .def("_comparison_snapshot", [](const Document& document) {
            nb::dict facts;
            comparison_records(facts, document.root());
            return facts;
        })
        .def("_comparison_delta", [](const Document& before, const Document& after) {
            ModelDifferences delta{before.schema() == after.schema()};
            delta.compare(before.root(), after.root());
            return nb::make_tuple(delta.before_facts, delta.after_facts);
        })
        .def("_comparison_without_disabled", [](const Document& document, const std::vector<std::string>& paths) {
            return detail::ComparisonProjection::without_disabled(document, paths);
        }, nb::arg("paths"))
        .def("_comparison_pcb_markings", [](const Document& document, const std::vector<std::string>& paths,
                                            const FontLayout* font_layout, Format format, int dip_version) {
            const auto layout = layout_for(font_layout);
            nb::dict result;
            for (const auto& marking : detail::ComparisonProjection::pcb_markings(document, paths, layout.get(), format, dip_version)) {
                const auto& anchor = marking.anchor;
                nb::dict fields;
                fields["Text"] = python_text(marking.text);
                fields["FontName"] = python_text(marking.font_family);
                fields["FontSize"] = marking.font_size;
                fields["FontWidth"] = marking.font_width;
                fields["FontScale"] = marking.font_scale;
                fields["VectorFont"] = marking.vector_font;
                fields["FontMono"] = marking.monospaced;
                fields["X"] = anchor.position.x;
                fields["Y"] = anchor.position.y;
                fields["Shift"] = nb::make_tuple(marking.shift.x, marking.shift.y);
                fields["TextAngle"] = anchor.angle;
                fields["TextHorz"] = anchor.horizontal;
                fields["TextVert"] = anchor.vertical;
                result[nb::make_tuple(marking.component, marking.layer, marking.mode)] = std::move(fields);
            }
            return result;
        }, nb::arg("paths"), nb::arg("font_layout").none() = nb::none(), nb::arg("format") = Format::dip,
           nb::arg("dip_version") = 0)
        .def("_comparison_pcb_dip_marking_positions", [](const Document& document, const std::vector<std::string>& paths,
                                                       const FontLayout* font_layout, int version) {
            const auto layout = layout_for(font_layout);
            nb::dict result;
            for (const auto& [path, point] : detail::ComparisonProjection::pcb_dip_marking_positions(document, paths, layout.get(), version))
                result[nb::str(path.c_str())] = nb::make_tuple(point.x, point.y);
            return result;
        }, nb::arg("paths"), nb::arg("font_layout").none(), nb::arg("version"))
        .def("refdes", [](const Document& doc, const nb::str& prefix) {
            return document_refdes(doc, native_text(prefix));
        }, nb::arg("prefix"))
        .def("in_units", [](nb::object doc, std::optional<std::string_view> units) {
            return UnitDocument{std::move(doc), view_unit(units)};
        }, nb::arg("units") = nb::none())
        .def("create", &Document::create, nb::arg("record"))
        .def("clone", &Document::clone).def("validate", &Document::validate);

    nb::class_<UnitRecord> unit_record_class(module, "UnitRecord");
    unit_record_class
        .def_prop_ro("model", &UnitRecord::model)
        .def_prop_ro("units", [](const UnitRecord& record) { return unit_name(record.unit()); })
        .def_prop_ro("type", [](const UnitRecord& record) { return record.model().type(); })
        .def_prop_ro("kind", [](const UnitRecord& record) { return record.model().kind(); })
        .def_prop_ro("path", [](const UnitRecord& record) { return record.model().path(); })
        .def_prop_ro("ordinal", [](const UnitRecord& record) { return record.model().ordinal(); })
        .def_prop_ro("parent", &UnitRecord::parent)
        .def("__eq__", [](const UnitRecord& left, const UnitRecord& right) {
            return left.model() == right.model();
        }, nb::is_operator())
        .def("target", &UnitRecord::target)
        .def("incoming", &UnitRecord::incoming)
        .def("child_count", &UnitRecord::child_count, nb::arg("kind") = "")
        .def("child", &UnitRecord::child, nb::arg("kind"), nb::arg("ordinal") = 0)
        .def("children", &UnitRecord::children, nb::arg("kind") = "")
        .def("walk", [](const UnitRecord& record, bool include_self) {
            return PythonRecordWalk{record.model().walk(include_self), record.unit()};
        }, nb::kw_only(), nb::arg("include_self") = false)
        .def("field_names", [](const UnitRecord& record, bool include_absent) {
            return record.model().field_names(include_absent);
        }, nb::arg("include_absent") = false)
        .def("field_definition", [](const UnitRecord& record, std::string_view name) -> std::optional<FieldDefinition> {
            const auto* definition = record.field_definition(name);
            return definition ? std::optional{*definition} : std::nullopt;
        }, nb::arg("name"))
        .def("append", [](UnitRecord& record, std::string_view kind, nb::handle child) {
            record.append(kind, record_handle(child));
        }, nb::arg("kind"), nb::arg("record"))
        .def("add", &UnitRecord::add, nb::arg("kind"), nb::arg("record"), nb::arg("ordinal") = nb::none())
        .def("move_to", [](UnitRecord& record, nb::handle parent, std::string_view kind, std::optional<std::size_t> ordinal) {
            record.move_to(record_handle(parent), kind, ordinal);
        }, nb::arg("parent"), nb::arg("kind"), nb::arg("ordinal") = nb::none())
        .def("copy_to", [](const UnitRecord& record, nb::handle parent, std::string_view kind, std::optional<std::size_t> ordinal) {
            return record.copy_to(record_handle(parent), kind, ordinal);
        }, nb::arg("parent"), nb::arg("kind"), nb::arg("ordinal") = nb::none())
        .def("detach", &UnitRecord::detach).def("erase", &UnitRecord::erase).def("clone", &UnitRecord::clone)
        .def("in_units", [](const UnitRecord& record, std::optional<std::string_view> units) {
            return UnitRecord{record.model(), view_unit(units)};
        }, nb::arg("units") = nb::none());

    nb::class_<UnitReferenceUse>(module, "UnitReferenceUse")
        .def_prop_ro("source", [](const UnitReferenceUse& use) { return use.source; })
        .def_ro("name", &UnitReferenceUse::name);

    nb::class_<UnitDocument> unit_doc_class(module, "UnitDocument");
    unit_doc_class
        .def_prop_ro("model", [](const UnitDocument& doc) { return doc.model; })
        .def_prop_ro("units", [](const UnitDocument& doc) { return unit_name(doc.unit); })
        .def_prop_ro("root", &UnitDocument::root)
        .def_prop_ro("schema", [](const UnitDocument& doc) { return doc.document().schema(); })
        .def_prop_ro("family", [](const UnitDocument& doc) { return document_family(doc.document()); })
        .def_prop_ro("complete", [](const UnitDocument&) { return true; })
        .def("create", [](const UnitDocument& doc, const RecordInit& draft) {
            return UnitRecord{nb::cast<Document&>(doc.model).create(draft), doc.unit};
        }, nb::arg("record"))
        .def("clone", [](const UnitDocument& doc) {
            return UnitDocument{nb::cast(doc.document().clone()), doc.unit};
        })
        .def("validate", [](const UnitDocument& doc) { doc.document().validate(); })
        .def("in_units", [](const UnitDocument& doc, std::optional<std::string_view> units) {
            return UnitDocument{doc.model, view_unit(units)};
        }, nb::arg("units") = nb::none());

    bind_fields(record_class);
    bind_fields(unit_record_class);
    bind_search(record_class);
    bind_search(document_class);
    bind_search(unit_record_class);
    bind_search(unit_doc_class);
    bind_refdes(module);
    bind_authoring(module);
    bind_geometry(module);
    bind_route_cleanup(module);

    nb::class_<FileIdentity>(module, "FileIdentity")
        .def_ro("family", &FileIdentity::family).def_ro("format", &FileIdentity::format)
        .def_ro("version", &FileIdentity::version);
    module.def("input_identity", [](const nb::bytes& input) { return identify(input_bytes(input)); }, nb::arg("data"));
    module.def("_schematic_footprint_wire_extent", &detail::schematic_footprint_wire_extent,
        nb::arg("pattern"), nb::arg("rounded") = true);
    module.def("_is_empty_secondary_schematic_projection", &detail::is_empty_secondary_schematic_projection,
               nb::arg("source"), nb::arg("reopened"));
    module.def("_is_legacy_unattached_net_port_projection", &detail::is_legacy_unattached_net_port_projection,
               nb::arg("source"), nb::arg("reopened"));
    module.def("_legacy_library_footprint_grid", [](const nb::bytes& input) {
        nb::gil_scoped_release release;
        const auto data = input_bytes(input);
        auto grid = identify(data).format == Format::eli ? detail::legacy_component_footprint_grid(data)
                                                        : detail::legacy_pattern_footprint_grid(data);
        return std::tuple{std::move(grid.drawing_midpoints), std::move(grid.saved_extents)};
    }, nb::arg("data"));
    module.def("_legacy_library_footprint_evidence", [](const nb::bytes& input, bool include_physical_extents) {
        nb::gil_scoped_release release;
        const auto data = input_bytes(input);
        auto grid = identify(data).format == Format::eli ? detail::legacy_component_footprint_grid(data, true, include_physical_extents)
                                                        : detail::legacy_pattern_footprint_grid(data, true);
        using Frame = std::tuple<std::array<double, 3>, std::array<double, 3>, std::vector<std::size_t>>;
        std::map<std::string, Frame> frames;
        for (auto& [path, frame] : grid.drawing_frames)
            frames.emplace(path, Frame{{frame.size.x, frame.origin.x, frame.center.x},
                {frame.size.y, frame.origin.y, frame.center.y}, std::move(frame.resampled_drawings)});
        return std::tuple{std::move(grid.drawing_midpoints), std::move(grid.saved_extents), std::move(frames)};
    }, nb::arg("data"), nb::arg("include_physical_extents") = false);
    module.def("_binary_differences", [](const nb::bytes& before, const nb::bytes& after,
            std::optional<std::size_t> limit, bool model_equal, std::vector<DchFootprintExtent> dch_extents) {
        auto changes = [&] {
            nb::gil_scoped_release release;
            return binary_changes(input_bytes(before), input_bytes(after), limit, model_equal, std::move(dch_extents));
        }();
        return std::tuple{changes.count, std::move(changes.ranges), std::move(changes.accepted_counts),
                          std::move(changes.accepted)};
    }, nb::arg("before"), nb::arg("after"), nb::arg("limit") = nb::none(), nb::arg("model_equal") = false,
        nb::kw_only(), nb::arg("dch_extents") = nb::tuple());
    nb::class_<FormatCapabilities>(module, "FormatCapabilities")
        .def_ro("family", &FormatCapabilities::family).def_ro("format", &FormatCapabilities::format)
        .def_ro("read_versions", &FormatCapabilities::read_versions).def_ro("write_versions", &FormatCapabilities::write_versions)
        .def_ro("default_write_version", &FormatCapabilities::default_write_version)
        .def_ro("write_declarations", &FormatCapabilities::write_declarations)
        .def_ro("asc_application_versions", &FormatCapabilities::asc_application_versions)
        .def("supports_read", &FormatCapabilities::supports_read).def("supports_write", &FormatCapabilities::supports_write)
        .def("output_version", &FormatCapabilities::output_version, nb::arg("requested") = nb::none(),
            nb::kw_only(), nb::arg("allow_earlier") = false)
        .def("output_versions_for", &FormatCapabilities::output_versions_for);
    module.def("format_capabilities", format_capabilities, nb::arg("format"), nb::arg("family") = nb::none(), nb::rv_policy::reference);
    module.def("_validate_export_options", [](Format format, Family family, const std::optional<nb::dict>& settings) {
        (void)bindings::export_options(format, family, settings, native_text);
    }, nb::arg("format"), nb::arg("family"), nb::arg("adapter_options"));

    module.def("parse", [](const nb::bytes& input, std::optional<Format> format, std::optional<Family> family,
                          ConversionReport* report, std::optional<std::string> label, std::optional<asc::Encoding> asc_encoding,
                          const FontLayout* font_layout, std::optional<std::string> file, const std::optional<nb::dict>& settings) {
        return diptrace::read(input_bytes(input), {.family = family, .format = format,
            .diagnostics = {report, std::move(file), std::move(label)},
            .options = bindings::import_options(settings, native_text), .asc_encoding = asc_encoding,
            .text_layout = layout_for(font_layout)});
    }, nb::arg("data"), nb::kw_only(), nb::arg("format") = nb::none(), nb::arg("family") = nb::none(),
        nb::arg("report").none() = nb::none(), nb::arg("label") = nb::none(), nb::arg("asc_encoding") = nb::none(),
        nb::arg("font_layout").none() = nb::none(), nb::arg("file") = nb::none(), nb::arg("adapter_options") = nb::none());
    module.def("read_file", [](const std::filesystem::path& path, std::optional<Format> format,
                               std::optional<Family> family, ConversionReport* report, std::optional<std::string> label,
                               std::optional<asc::Encoding> asc_encoding, const FontLayout* font_layout,
                               const std::optional<nb::dict>& settings) {
        return diptrace::read_file(path, {.family = family, .format = format,
            .diagnostics = {report, {}, std::move(label)},
            .options = bindings::import_options(settings, native_text), .asc_encoding = asc_encoding,
            .text_layout = layout_for(font_layout)});
    }, nb::arg("path"), nb::kw_only(), nb::arg("format") = nb::none(), nb::arg("family") = nb::none(),
        nb::arg("report").none() = nb::none(), nb::arg("label") = nb::none(), nb::arg("asc_encoding") = nb::none(),
        nb::arg("font_layout").none() = nb::none(), nb::arg("adapter_options") = nb::none());
    module.def("serialize", [](const Document& doc, Format format, std::optional<FormatVersion> version,
                              ConversionReport* report, std::optional<std::string> label, bool allow_earlier_version,
                              const FontLayout* font_layout, std::optional<std::string> file, std::optional<asc::Encoding> asc_encoding,
                              const std::optional<nb::dict>& settings) {
        const auto bytes = diptrace::write(doc, format, {.version = std::move(version),
            .diagnostics = {report, std::move(file), std::move(label)},
            .options = bindings::export_options(format, document_family(doc), settings, native_text),
            .allow_earlier_version = allow_earlier_version, .asc_encoding = asc_encoding, .text_layout = layout_for(font_layout)});
        return nb::bytes(bytes.data(), bytes.size());
    }, nb::arg("document"), nb::kw_only(), nb::arg("format"), nb::arg("version") = nb::none(),
        nb::arg("report").none() = nb::none(), nb::arg("label") = nb::none(), nb::arg("allow_earlier_version") = false,
        nb::arg("font_layout").none() = nb::none(), nb::arg("file") = nb::none(), nb::arg("asc_encoding") = nb::none(),
        nb::arg("adapter_options") = nb::none());
    nb::class_<diptrace::detail::StagedSave>(module, "_StagedSave")
        .def("publish", &diptrace::detail::StagedSave::publish)
        .def("discard", &diptrace::detail::StagedSave::discard);
    const auto bind_file_writer = [&](const char* name, auto writer) {
        module.def(name, [writer](const std::filesystem::path& path, const Document& doc, Format format,
                                  std::optional<FormatVersion> version, ConversionReport* report, std::optional<std::string> label,
                                  bool allow_earlier_version, const FontLayout* font_layout, std::optional<asc::Encoding> asc_encoding,
                                  const std::optional<nb::dict>& settings) {
            return writer(path, doc, format, {.version = std::move(version), .diagnostics = {report, {}, std::move(label)},
                .options = bindings::export_options(format, document_family(doc), settings, native_text),
                .allow_earlier_version = allow_earlier_version, .asc_encoding = asc_encoding, .text_layout = layout_for(font_layout)});
        }, nb::arg("path"), nb::arg("document"), nb::kw_only(), nb::arg("format"), nb::arg("version") = nb::none(),
            nb::arg("report").none() = nb::none(), nb::arg("label") = nb::none(), nb::arg("allow_earlier_version") = false,
            nb::arg("font_layout").none() = nb::none(), nb::arg("asc_encoding") = nb::none(),
            nb::arg("adapter_options") = nb::none());
    };
    bind_file_writer("write_file", &diptrace::write_file);
    bind_file_writer("_prepare_write_file", &diptrace::detail::prepare_write_file);
}
