#include <diptrace/detail/record_pool.hpp>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace diptrace::detail {
namespace {

constexpr auto none = std::numeric_limits<std::uint32_t>::max();

// A new tag is allocated only per pool, never per row or edit. Stop before wrap
// rather than allowing a long-retained foreign token to alias another pool.
std::uint64_t pool_tag() {
    static std::atomic<std::uint64_t> next{1};
    auto value = next.load(std::memory_order_relaxed);
    for (;;) {
        if (value == std::numeric_limits<std::uint64_t>::max())
            throw std::length_error("record pool identity space exhausted");
        if (next.compare_exchange_weak(value, value + 1, std::memory_order_relaxed))
            return value;
    }
}

template<class T> T load(const std::byte* data, std::size_t offset) noexcept {
    T result;
    std::memcpy(&result, data + offset, sizeof result);
    return result;
}

template<class T> void store(std::byte* data, std::size_t offset, T value) noexcept {
    std::memcpy(data + offset, &value, sizeof value);
}

// Reserving exactly size+1 on every append would make a bulk import quadratic.
template<class T> void capacity(std::vector<T>& values, std::size_t wanted) {
    if (wanted <= values.capacity()) return;
    const auto maximum = values.max_size();
    if (wanted > maximum) throw std::length_error("record storage too large");
    const auto growth = values.capacity() / 2 + 1;
    const auto grown = values.capacity() > maximum - growth
        ? maximum : values.capacity() + growth;
    values.reserve(std::max(wanted, grown));
}

struct Column {
    FieldSpec definition;
    std::size_t offset = 0;
    std::uint32_t present_bit = none;
    std::uint32_t null_bit = none;
    std::uint32_t value_bit = none;
    std::uint32_t unresolved_bit = none;
    std::uint32_t text_bit = none;
    std::uint32_t literal_bit = none;
    std::vector<Column> members{};
};

bool integral(double value) noexcept {
    return std::isfinite(value) && value >= -0x1p63 && value < 0x1p63 && std::trunc(value) == value;
}
bool fits(ScalarKind kind, const Value& value) {
    switch (kind) {
    case ScalarKind::boolean: return std::holds_alternative<bool>(value);
    case ScalarKind::integer:
        return std::holds_alternative<std::int64_t>(value) || (std::holds_alternative<double>(value) && integral(std::get<double>(value)));
    case ScalarKind::number:
        return std::holds_alternative<std::int64_t>(value) || (std::holds_alternative<double>(value) && std::isfinite(std::get<double>(value)));
    case ScalarKind::text: return std::holds_alternative<std::u16string>(value);
    case ScalarKind::integer_or_text: return std::holds_alternative<std::u16string>(value) || fits(ScalarKind::integer, value);
    case ScalarKind::integer_or_reference: return fits(ScalarKind::integer, value) || fits(ScalarKind::reference, value);
    case ScalarKind::tuple: return std::holds_alternative<Tuple>(value);
    case ScalarKind::reference:
        return (std::holds_alternative<Record>(value) && std::get<Record>(value).valid()) || std::holds_alternative<UnresolvedReference>(value);
    }
    return false;
}
bool same_choice(const Value& a, const Value& b) {
    if (const auto* left = std::get_if<Tuple>(&a)) {
        const auto* right = std::get_if<Tuple>(&b);
        return right && left->size() == right->size() && std::equal(left->begin(), left->end(), right->begin(), same_choice);
    }
    if (const auto* real = std::get_if<double>(&a)) {
        if (const auto* integer = std::get_if<std::int64_t>(&b)) return *real == static_cast<double>(*integer);
    } else if (const auto* integer = std::get_if<std::int64_t>(&a)) {
        if (const auto* other_real = std::get_if<double>(&b)) return static_cast<double>(*integer) == *other_real;
    }
    return static_cast<const ValueStorage&>(a) == static_cast<const ValueStorage&>(b);
}
void validate(const Column& column, const Value& value) {
    const auto& spec = column.definition;
    if (std::holds_alternative<Null>(value)) {
        if (!spec.nullable) throw std::invalid_argument("record field is not nullable: " + spec.name);
        return;
    }
    if (!fits(spec.kind, value)) throw std::invalid_argument("invalid value for record field: " + spec.name);
    if (spec.kind == ScalarKind::tuple) {
        const auto& tuple = std::get<Tuple>(value);
        if (tuple.size() != column.members.size()) throw std::invalid_argument("tuple size does not match field: " + spec.name);
        for (std::size_t i = 0; i != tuple.size(); ++i) {
            validate(column.members[i], tuple[i]);
            if (spec.item_kind && !fits(*spec.item_kind, tuple[i])) throw std::invalid_argument("tuple item has an incompatible type");
        }
    } else if (spec.kind == ScalarKind::reference || spec.kind == ScalarKind::integer_or_reference) {
        if (const auto* unresolved = std::get_if<UnresolvedReference>(&value)) {
            if (unresolved->selector.empty()) throw std::invalid_argument("unresolved reference requires meaningful selectors");
            std::vector<std::string_view> names;
            for (const auto& item : unresolved->selector) {
                if (item.name.empty() || std::find(names.begin(), names.end(), item.name) != names.end())
                    throw std::invalid_argument("unresolved selector names must be nonempty and distinct");
                names.push_back(item.name);
                validate_plain_value(item.value);
            }
        }
    }
    if (!spec.choices.empty() && std::none_of(spec.choices.begin(), spec.choices.end(), [&](const auto& choice) { return same_choice(value, choice); }))
        throw std::invalid_argument("record field value is outside its declared choices: " + spec.name);
}
void normalize_value(const Column& column, Value& value) {
    if (column.definition.kind == ScalarKind::tuple) {
        if (auto* tuple = std::get_if<Tuple>(&value))
            for (std::size_t i = 0; i != tuple->size(); ++i) normalize_value(column.members[i], (*tuple)[i]);
    } else if (column.definition.kind == ScalarKind::integer || column.definition.kind == ScalarKind::integer_or_text
            || column.definition.kind == ScalarKind::integer_or_reference) {
        if (const auto* real = std::get_if<double>(&value)) value = static_cast<std::int64_t>(*real);
    }
}

struct Names {
    using is_transparent = void;
    std::size_t operator()(std::string_view name) const noexcept {
        return std::hash<std::string_view>{}(name);
    }
};

} // namespace

struct RecordLayout::Impl {
    std::string name;
    std::vector<Column> columns;
    std::unordered_map<std::string, std::uint32_t, Names, std::equal_to<>> names;
    std::size_t values_bytes = 0;
    std::size_t stride = 0;

    Column compile(FieldSpec field, std::uint32_t& bits, bool member = false) {
        if (member && field.ordinal_on_null)
            throw std::invalid_argument("ordinal-backed integers must be record fields");
        const auto bit = [&]() {
            if (bits == none) throw std::length_error("too many packed field bits");
            return bits++;
        };
        const auto bytes = [&](std::size_t count) {
            if (count > std::numeric_limits<std::size_t>::max() - values_bytes) throw std::length_error("record row is too large");
            values_bytes += count;
        };
        if (field.kind != ScalarKind::tuple && (!field.members.empty() || field.item_kind || field.length))
            throw std::invalid_argument("tuple metadata requires a tuple field");
        if (member) field.required = true; // Fixed tuple positions always exist.
        Column column{std::move(field)};
        column.offset = values_bytes;
        const auto& spec = column.definition;
        switch (spec.kind) {
        case ScalarKind::boolean: column.value_bit = bit(); break;
        case ScalarKind::integer: bytes(sizeof(std::int64_t)); break;
        case ScalarKind::number: bytes(sizeof(double)); break;
        case ScalarKind::text: bytes(sizeof(std::uint32_t)); break;
        case ScalarKind::integer_or_text: bytes(sizeof(std::int64_t)); column.text_bit = bit(); break;
        case ScalarKind::reference:
            if (member) throw std::invalid_argument("tuple relationships require explicit model projections");
            bytes(sizeof(TargetId)); column.unresolved_bit = bit(); break;
        case ScalarKind::integer_or_reference:
            if (member) throw std::invalid_argument("tuple relationships require explicit model projections");
            bytes(std::max(sizeof(std::int64_t), sizeof(TargetId))); column.unresolved_bit = bit(); column.literal_bit = bit(); break;
        case ScalarKind::tuple: {
            if (!spec.members.empty()) {
                if (spec.length && *spec.length != spec.members.size()) throw std::invalid_argument("tuple length and members disagree");
                column.members.reserve(spec.members.size());
                std::vector<std::string_view> member_names;
                for (const auto& item : spec.members) {
                    if (item.name.empty() || std::find(member_names.begin(), member_names.end(), item.name) != member_names.end())
                        throw std::invalid_argument("tuple member names must be nonempty and distinct");
                    member_names.push_back(item.name);
                    column.members.push_back(compile(item, bits, true));
                }
            } else {
                if (!spec.length || !spec.item_kind) throw std::invalid_argument("stored tuples require a fixed typed layout");
                if (*spec.item_kind == ScalarKind::tuple) throw std::invalid_argument("nested tuples require named member layouts");
                column.members.reserve(*spec.length);
                for (std::uint32_t i = 0; i != *spec.length; ++i)
                    column.members.push_back(compile({std::to_string(i), *spec.item_kind, true}, bits, true));
            }
            break;
        }
        default: throw std::invalid_argument("unknown field kind");
        }
        if (!spec.required) column.present_bit = bit();
        if (spec.nullable) column.null_bit = bit();
        if (spec.unit_condition != UnitCondition::always && spec.unit_condition != UnitCondition::nonnegative)
            throw std::invalid_argument("unknown unit condition");
        for (const auto& choice : spec.choices) { validate_plain_value(choice); validate(column, choice); }
        for (const auto& sentinel : spec.unit_sentinels) validate_plain_value(sentinel);
        if (spec.default_value) { validate_plain_value(*spec.default_value); validate(column, *spec.default_value); }
        return column;
    }

    const Column& column(Field field, const RecordLayout* owner) const {
        if (field.layout_ != owner || field.index_ >= columns.size())
            throw std::invalid_argument("field belongs to another record layout");
        return columns[field.index_];
    }
};

RecordLayout::RecordLayout(std::string name, std::vector<FieldSpec> fields)
    : impl_(std::make_unique<Impl>()) {
    if (name.empty()) throw std::invalid_argument("record layout requires a name");
    if (fields.size() >= none / 3) throw std::length_error("too many record fields");
    impl_->name = std::move(name);
    impl_->columns.reserve(fields.size());
    std::uint32_t bits = 0;
    for (auto& field : fields) {
        if (field.name.empty()) throw std::invalid_argument("record field requires a name");
        const auto index = static_cast<std::uint32_t>(impl_->columns.size());
        if (!impl_->names.emplace(field.name, index).second)
            throw std::invalid_argument("duplicate record field: " + field.name);
        impl_->columns.push_back(impl_->compile(std::move(field), bits));
    }
    impl_->stride = impl_->values_bytes + (bits + std::size_t{7}) / 8;
}

RecordLayout::~RecordLayout() = default;
std::string_view RecordLayout::name() const noexcept { return impl_->name; }
std::size_t RecordLayout::size() const noexcept { return impl_->columns.size(); }
std::size_t RecordLayout::row_bytes() const noexcept { return impl_->stride; }
Field RecordLayout::field(std::string_view name) const {
    const auto found = impl_->names.find(name);
    if (found == impl_->names.end()) throw std::out_of_range("unknown record field: " + std::string(name));
    return Field{this, found->second};
}
Field RecordLayout::field(std::size_t index) const {
    if (index >= size()) throw std::out_of_range("record field index out of range");
    return Field{this, static_cast<std::uint32_t>(index)};
}
const FieldSpec& RecordLayout::definition(Field field) const {
    return impl_->column(field, this).definition;
}

struct ValueRows::Impl {
    std::shared_ptr<const RecordLayout> schema;
    std::vector<std::byte> rows;
    std::vector<std::uint32_t> row_slots;
    std::vector<std::u16string> strings;
    std::vector<std::uint32_t> free_strings;
    std::vector<UnresolvedReference> selectors;
    std::vector<std::uint32_t> free_selectors;

    const RecordLayout::Impl& layout() const noexcept { return *schema->impl_; }
    const Column& column(Field field) const { return layout().column(field, schema.get()); }
    std::byte* row(std::uint32_t index) noexcept {
        // An empty structural record has no payload, but still has identity.
        return rows.empty() ? nullptr : rows.data() + index * layout().stride;
    }
    const std::byte* row(std::uint32_t index) const noexcept {
        return rows.empty() ? nullptr : rows.data() + index * layout().stride;
    }
    bool bit(const std::byte* data, std::uint32_t index) const noexcept {
        return (std::to_integer<unsigned>(data[layout().values_bytes + index / 8])
                & (1u << (index % 8))) != 0;
    }
    void bit(std::byte* data, std::uint32_t index, bool value) const noexcept {
        if (index == none) return;
        auto& byte = data[layout().values_bytes + index / 8];
        const auto mask = std::byte(1u << (index % 8));
        if (value) byte |= mask;
        else byte &= ~mask;
    }
    bool present(const std::byte* data, const Column& field) const noexcept {
        return field.present_bit == none || bit(data, field.present_bit);
    }
    bool null(const std::byte* data, const Column& field) const noexcept {
        return field.null_bit != none && bit(data, field.null_bit);
    }
    void check(std::uint32_t index) const {
        if (index >= row_slots.size()) throw std::out_of_range("record row is out of range");
    }
    const std::byte* value(std::uint32_t index, Field field, ScalarKind kind) const {
        check(index);
        const auto* data = row(index);
        const auto& col = column(field);
        const bool union_match = (col.definition.kind == ScalarKind::integer_or_text
            && ((kind == ScalarKind::text && bit(data, col.text_bit)) || (kind == ScalarKind::integer && !bit(data, col.text_bit))))
            || (col.definition.kind == ScalarKind::integer_or_reference && kind == ScalarKind::integer && bit(data, col.literal_bit));
        if (col.definition.kind != kind && !union_match) throw std::invalid_argument("record field has another type");
        if (!present(data, col)) throw std::out_of_range("record field is absent");
        if (null(data, col)) throw std::invalid_argument("record field is null");
        return data;
    }

    // Reused only during mutation, never a resident value per record. Owning
    // model mutations are serialized; readers do not touch this scratch space.
    std::vector<std::uint8_t> seen;
    void validate_input(std::span<const FieldValue> values, bool creating) {
        seen.assign(layout().columns.size(), 0);
        for (const auto& entry : values) {
            const auto& col = column(entry.field);
            if (seen[entry.field.index_]) throw std::invalid_argument("duplicate field in record update");
            seen[entry.field.index_] = true;
            validate(col, entry.value);
        }
        if (creating) {
            for (std::size_t i = 0; i != seen.size(); ++i)
                if (layout().columns[i].definition.required && !seen[i])
                    throw std::invalid_argument("required record field is absent: " + layout().name +
                                                "." + layout().columns[i].definition.name);
        }
    }
    std::vector<FieldValue> prepare(std::span<const FieldValue> values, bool creating) {
        validate_input(values, creating);
        // Finish each allocating alternative before moving its enclosing value.
        // Besides making the commit boundary explicit, this avoids relying on
        // a library variant copy constructor to unwind a half-built string.
        std::vector<FieldValue> prepared;
        prepared.reserve(values.size());
        for (const auto& entry : values)
            prepared.push_back({entry.field, std::visit([](const auto& item) -> Scalar {
                return Scalar{item};
            }, entry.value)});
        for (auto& entry : prepared) normalize_value(column(entry.field), entry.value);
        return prepared;
    }

    void prepare_strings(std::size_t maximum_additions, std::size_t maximum_releases) {
        const auto additions = maximum_additions > free_strings.size()
            ? maximum_additions - free_strings.size() : 0;
        if (additions >= none || strings.size() >= none - additions)
            throw std::length_error("too many record strings");
        capacity(strings, strings.size() + additions);
        // A later erase/destructor must be able to release every string without
        // allocating. This bounded free list costs four bytes per string slot.
        capacity(free_strings, std::max(strings.size() + additions,
                                       free_strings.size() + maximum_releases));
    }
    void string_requirements(const Column& col, const Value* value, const std::byte* previous,
                             std::size_t& additions, std::size_t& releases) const {
        if (col.definition.kind == ScalarKind::tuple) {
            const auto* tuple = value ? std::get_if<Tuple>(value) : nullptr;
            for (std::size_t i = 0; i != col.members.size(); ++i)
                string_requirements(col.members[i], tuple ? &(*tuple)[i] : nullptr, previous, additions, releases);
        } else if (col.definition.kind == ScalarKind::text || col.definition.kind == ScalarKind::integer_or_text) {
            const bool old_text = previous && (col.definition.kind == ScalarKind::text || bit(previous, col.text_bit));
            const auto old = old_text ? load<std::uint32_t>(previous, col.offset) : 0;
            const auto* text = value ? std::get_if<std::u16string>(value) : nullptr;
            const bool empty = !text || text->empty();
            if (empty && old != 0) ++releases;
            else if (!empty && old == 0) ++additions;
        }
    }
    void prepare_strings(std::span<const FieldValue> values, const std::byte* previous) {
        std::size_t additions = 0, releases = 0;
        for (const auto& value : values) string_requirements(column(value.field), &value.value, previous, additions, releases);
        prepare_strings(additions, releases);
    }
    void release(std::uint32_t id) noexcept {
        if (id == 0) return;
        // Do not keep the previous allocation as an unbounded editing cache.
        std::u16string{}.swap(strings[id - 1]);
        free_strings.push_back(id);
    }
    std::size_t selector_requirements(std::span<const FieldValue> values, const std::byte* previous) const {
        std::size_t additions = 0;
        for (const auto& item : values) {
            const auto& col = column(item.field);
            if ((col.definition.kind == ScalarKind::reference || col.definition.kind == ScalarKind::integer_or_reference)
                    && std::holds_alternative<UnresolvedReference>(item.value)
                    && !(previous && bit(previous, col.unresolved_bit))) ++additions;
        }
        return additions;
    }
    void prepare_selectors(std::size_t additions) {
        if (additions > free_selectors.size()) additions -= free_selectors.size();
        else additions = 0;
        if (additions >= none || selectors.size() >= none - additions) throw std::length_error("too many unresolved selectors");
        capacity(selectors, selectors.size() + additions);
        capacity(free_selectors, selectors.size() + additions);
    }
    void prepare_selectors(std::span<const FieldValue> values, const std::byte* previous) {
        prepare_selectors(selector_requirements(values, previous));
    }
    void release_selector(std::uint32_t id) noexcept {
        std::vector<NamedValue>{}.swap(selectors[id].selector);
        free_selectors.push_back(id);
    }
    std::uint32_t put_string(std::uint32_t old, std::u16string* text) noexcept {
        if (!text || text->empty()) { release(old); return 0; }
        if (old != 0) { strings[old - 1].swap(*text); return old; }
        if (!free_strings.empty()) {
            const auto id = free_strings.back(); free_strings.pop_back();
            strings[id - 1].swap(*text);
            return id;
        }
        strings.push_back(std::move(*text));
        return static_cast<std::uint32_t>(strings.size());
    }
    void clear(std::byte* data, const Column& field) noexcept {
        switch (field.definition.kind) {
        case ScalarKind::tuple: for (const auto& member : field.members) clear(data, member); break;
        case ScalarKind::text: release(load<std::uint32_t>(data, field.offset)); store(data, field.offset, std::uint32_t{}); break;
        case ScalarKind::integer_or_text:
            if (bit(data, field.text_bit)) release(load<std::uint32_t>(data, field.offset));
            bit(data, field.text_bit, false); store(data, field.offset, std::int64_t{}); break;
        case ScalarKind::integer_or_reference:
            bit(data, field.literal_bit, false);
            [[fallthrough]];
        case ScalarKind::reference:
            if (bit(data, field.unresolved_bit)) release_selector(load<TargetId>(data, field.offset).slot);
            bit(data, field.unresolved_bit, false); store(data, field.offset, TargetId{}); break;
        case ScalarKind::boolean: bit(data, field.value_bit, false); break;
        case ScalarKind::integer: store(data, field.offset, std::int64_t{}); break;
        case ScalarKind::number: store(data, field.offset, 0.0); break;
        }
        bit(data, field.present_bit, false);
        bit(data, field.null_bit, false);
    }
    Scalar read(const std::byte* data, const Column& field) const {
        if (!present(data, field)) throw std::out_of_range("record field is absent");
        if (null(data, field)) return Null{};
        switch (field.definition.kind) {
        case ScalarKind::tuple: {
            Tuple result;
            result.reserve(field.members.size());
            for (const auto& member : field.members) result.push_back(read(data, member));
            return result;
        }
        case ScalarKind::integer_or_reference:
            if (bit(data, field.literal_bit)) return load<std::int64_t>(data, field.offset);
            [[fallthrough]];
        case ScalarKind::reference:
            if (bit(data, field.unresolved_bit)) return selectors[load<TargetId>(data, field.offset).slot];
            throw std::logic_error("resolved reference values require their owning model");
        case ScalarKind::boolean: return bit(data, field.value_bit);
        case ScalarKind::integer: return load<std::int64_t>(data, field.offset);
        case ScalarKind::number: return load<double>(data, field.offset);
        case ScalarKind::integer_or_text:
            if (!bit(data, field.text_bit)) return load<std::int64_t>(data, field.offset);
            [[fallthrough]];
        case ScalarKind::text: {
            const auto id = load<std::uint32_t>(data, field.offset);
            return id == 0 ? std::u16string{} : strings[id - 1];
        }
        }
        throw std::logic_error("invalid record field kind");
    }
    void put(std::byte* data, const Column& field, Scalar& value) noexcept {
        const bool is_null = std::holds_alternative<Null>(value);
        switch (field.definition.kind) {
        case ScalarKind::tuple:
            if (is_null) for (const auto& member : field.members) clear(data, member);
            else {
                auto& tuple = std::get<Tuple>(value);
                for (std::size_t i = 0; i != tuple.size(); ++i) put(data, field.members[i], tuple[i]);
            }
            break;
        case ScalarKind::integer_or_text: {
            const auto old = bit(data, field.text_bit) ? load<std::uint32_t>(data, field.offset) : 0;
            auto* text = std::get_if<std::u16string>(&value);
            const auto id = put_string(old, text);
            store(data, field.offset, text || is_null ? std::int64_t{} : std::get<std::int64_t>(value));
            if (text) store(data, field.offset, id);
            bit(data, field.text_bit, text != nullptr);
            break;
        }
        case ScalarKind::reference: case ScalarKind::integer_or_reference: {
            const auto old = load<TargetId>(data, field.offset);
            const bool was_unresolved = bit(data, field.unresolved_bit);
            const bool unresolved = std::holds_alternative<UnresolvedReference>(value);
            const auto* literal = std::get_if<std::int64_t>(&value);
            TargetId target{};
            if (was_unresolved && !unresolved) release_selector(old.slot);
            if (unresolved) {
                auto& selected = std::get<UnresolvedReference>(value);
                std::uint32_t index;
                if (was_unresolved) index = old.slot;
                else if (!free_selectors.empty()) { index = free_selectors.back(); free_selectors.pop_back(); }
                else { index = static_cast<std::uint32_t>(selectors.size()); selectors.emplace_back(); }
                selectors[index].selector.swap(selected.selector);
                target.slot = index;
            } else if (!is_null && !literal) {
                const auto& selected = std::get<Record>(value);
                target = {selected.slot_, selected.generation_};
            }
            store(data, field.offset, target);
            if (literal) store(data, field.offset, *literal);
            bit(data, field.unresolved_bit, unresolved);
            bit(data, field.literal_bit, literal != nullptr);
            break;
        }
        case ScalarKind::text: {
            const auto old_id = load<std::uint32_t>(data, field.offset);
            store(data, field.offset, put_string(old_id, std::get_if<std::u16string>(&value)));
            break;
        }
        case ScalarKind::boolean:
            bit(data, field.value_bit, !is_null && std::get<bool>(value)); break;
        case ScalarKind::integer:
            store(data, field.offset, is_null ? std::int64_t{} : std::get<std::int64_t>(value)); break;
        case ScalarKind::number:
            store(data, field.offset, is_null ? 0.0 : std::holds_alternative<double>(value)
                ? std::get<double>(value) : static_cast<double>(std::get<std::int64_t>(value))); break;
        }
        bit(data, field.present_bit, true);
        bit(data, field.null_bit, is_null);
    }
};

ValueRows::ValueRows(std::shared_ptr<const RecordLayout> layout) : impl_(std::make_unique<Impl>()) {
    if (!layout) throw std::invalid_argument("record pool requires a layout");
    impl_->schema = std::move(layout);
}
ValueRows::~ValueRows() = default;
ValueRows::ValueRows(ValueRows&&) noexcept = default;
ValueRows& ValueRows::operator=(ValueRows&&) noexcept = default;
const RecordLayout& ValueRows::layout() const noexcept { return *impl_->schema; }
std::size_t ValueRows::size() const noexcept { return impl_->row_slots.size(); }

void ValueRows::reserve(std::size_t count) {
    if (count >= none) throw std::length_error("too many record rows");
    const auto stride = impl_->layout().stride;
    if (stride && count > impl_->rows.max_size() / stride)
        throw std::length_error("record payload too large");
    capacity(impl_->rows, count * stride);
    capacity(impl_->row_slots, count);
}

std::uint32_t ValueRows::append(std::span<const FieldValue> values, std::uint32_t owner) {
    auto prepared = impl_->prepare(values, true);
    return append_consuming(prepared, owner);
}
void ValueRows::normalize(Field field, Scalar& value) const {
    const auto& column = impl_->column(field);
    validate(column, value);
    normalize_value(column, value);
}

std::uint32_t ValueRows::append_consuming(std::span<FieldValue> prepared, std::uint32_t owner) {
    impl_->validate_input(prepared, true);
    for (auto& entry : prepared) normalize_value(impl_->column(entry.field), entry.value);
    reserve(size() + 1);
    impl_->prepare_strings(prepared, nullptr);
    impl_->prepare_selectors(prepared, nullptr);

    // No allocations, validation or user callbacks occur after this point.
    const auto row_index = static_cast<std::uint32_t>(size());
    impl_->rows.resize((size() + 1) * impl_->layout().stride);
    impl_->row_slots.push_back(owner);
    auto* data = impl_->row(row_index);
    for (auto& entry : prepared) impl_->put(data, impl_->column(entry.field), entry.value);
    return row_index;
}

void ValueRows::bind_reference(std::uint32_t index, Field field, TargetId target) {
    impl_->check(index);
    const auto& col = impl_->column(field);
    if (col.definition.kind != ScalarKind::reference && col.definition.kind != ScalarKind::integer_or_reference)
        throw std::invalid_argument("field is not a reference");
    auto* data = impl_->row(index);
    impl_->clear(data, col);
    store(data, col.offset, target);
    impl_->bit(data, col.present_bit, true);
    impl_->bit(data, col.null_bit, false);
    impl_->bit(data, col.unresolved_bit, false);
}

std::optional<RowMove> ValueRows::erase(std::uint32_t index) noexcept {
    assert(index < size());
    auto* data = impl_->row(index);
    for (const auto& field : impl_->layout().columns)
        impl_->clear(data, field);
    const auto last = static_cast<std::uint32_t>(size() - 1);
    std::optional<RowMove> move;
    if (last != index) {
        const auto stride = impl_->layout().stride;
        if (stride) std::memcpy(data, impl_->row(last), stride);
        const auto moved = impl_->row_slots[last];
        impl_->row_slots[index] = moved;
        move = RowMove{moved, index};
    }
    impl_->rows.resize(last * impl_->layout().stride);
    impl_->row_slots.pop_back();
    return move;
}

std::uint32_t ValueRows::owner(std::uint32_t index) const {
    impl_->check(index);
    return impl_->row_slots[index];
}
bool ValueRows::has(std::uint32_t index, Field field) const {
    impl_->check(index);
    const auto* data = impl_->row(index);
    return impl_->present(data, impl_->column(field));
}
Scalar ValueRows::get(std::uint32_t index, Field field) const {
    impl_->check(index);
    return impl_->read(impl_->row(index), impl_->column(field));
}
Scalar ValueRows::member(std::uint32_t index, Field field, std::size_t member) const {
    const auto* data = impl_->value(index, field, ScalarKind::tuple);
    const auto& col = impl_->column(field);
    if (member >= col.members.size()) throw std::out_of_range("tuple member is out of range");
    return impl_->read(data, col.members[member]);
}
double ValueRows::number(std::uint32_t index, Field field) const {
    return load<double>(impl_->value(index, field, ScalarKind::number), impl_->column(field).offset);
}
std::int64_t ValueRows::integer(std::uint32_t index, Field field) const {
    return load<std::int64_t>(impl_->value(index, field, ScalarKind::integer), impl_->column(field).offset);
}
bool ValueRows::boolean(std::uint32_t index, Field field) const {
    return impl_->bit(impl_->value(index, field, ScalarKind::boolean), impl_->column(field).value_bit);
}
std::u16string_view ValueRows::text(std::uint32_t index, Field field) const {
    const auto id = load<std::uint32_t>(impl_->value(index, field, ScalarKind::text), impl_->column(field).offset);
    return id == 0 ? std::u16string_view{} : impl_->strings[id - 1];
}
std::optional<TargetId> ValueRows::reference(std::uint32_t index, Field field) const {
    impl_->check(index);
    const auto& col = impl_->column(field);
    if (col.definition.kind != ScalarKind::reference && col.definition.kind != ScalarKind::integer_or_reference)
        throw std::invalid_argument("record field is not a reference");
    const auto* data = impl_->row(index);
    if (!impl_->present(data, col)) {
        if (col.definition.kind == ScalarKind::integer_or_reference) return std::nullopt;
        throw std::out_of_range("reference field is absent");
    }
    if (col.literal_bit != none && impl_->bit(data, col.literal_bit)) return std::nullopt;
    if (impl_->null(data, col) || impl_->bit(data, col.unresolved_bit)) return std::nullopt;
    return load<TargetId>(data, col.offset);
}
void ValueRows::set(std::uint32_t index, Field field, Scalar value) {
    const FieldValue entry{field, std::move(value)};
    update(index, std::span{&entry, 1});
}
void ValueRows::update(std::uint32_t index, std::span<const FieldValue> values) {
    impl_->check(index);
    auto prepared = impl_->prepare(values, false);
    update_consuming(index, prepared);
}
void ValueRows::update_consuming(std::uint32_t index, std::span<FieldValue> prepared) {
    impl_->check(index);
    impl_->validate_input(prepared, false);
    for (auto& entry : prepared) normalize_value(impl_->column(entry.field), entry.value);
    impl_->prepare_strings(prepared, impl_->row(index));
    impl_->prepare_selectors(prepared, impl_->row(index));
    auto* data = impl_->row(index);
    for (auto& entry : prepared) impl_->put(data, impl_->column(entry.field), entry.value);
}
void ValueRows::prepare_updates(std::span<RowUpdate> updates) {
    std::size_t additions = 0, releases = 0, selectors = 0;
    for (auto& update : updates) {
        impl_->check(update.row);
        for (const auto& previous : updates) {
            if (&previous == &update) break;
            if (previous.row == update.row) throw std::invalid_argument("duplicate row in transaction");
        }
        impl_->validate_input(update.values, false);
        for (auto& entry : update.values) {
            const auto& column = impl_->column(entry.field);
            normalize_value(column, entry.value);
            impl_->string_requirements(column, &entry.value, impl_->row(update.row), additions, releases);
        }
        selectors += impl_->selector_requirements(update.values, impl_->row(update.row));
    }
    // Reserve aggregate demand: independently preparing several rows would
    // incorrectly count the same free string/selector slots more than once.
    impl_->prepare_strings(additions, releases);
    impl_->prepare_selectors(selectors);
}
void ValueRows::commit_updates(std::span<RowUpdate> updates) noexcept {
    for (auto& update : updates) {
        auto* data = impl_->row(update.row);
        for (auto& entry : update.values) impl_->put(data, impl_->column(entry.field), entry.value);
    }
}
void ValueRows::remove(std::uint32_t index, Field field) {
    impl_->check(index);
    const auto& col = impl_->column(field);
    auto* data = impl_->row(index);
    if (col.definition.required) throw std::invalid_argument("required record field cannot be removed");
    if (!impl_->present(data, col)) throw std::out_of_range("record field is absent");
    impl_->clear(data, col);
}
PoolMemory ValueRows::memory() const noexcept {
    std::size_t text = impl_->strings.capacity() * sizeof(std::u16string)
        + impl_->free_strings.capacity() * sizeof(std::uint32_t);
    for (const auto& value : impl_->strings) text += value.capacity() * sizeof(char16_t);
    std::size_t selected = impl_->selectors.capacity() * sizeof(UnresolvedReference)
        + impl_->free_selectors.capacity() * sizeof(std::uint32_t);
    for (const auto& value : impl_->selectors) selected += selector_capacity(value);
    return {size(), impl_->layout().stride, impl_->rows.capacity(),
        impl_->row_slots.capacity() * sizeof(std::uint32_t), text, selected};
}

struct RecordPool::Impl {
    // Odd generations are live; even generations form an intrusive free list.
    struct Slot { std::uint32_t location; std::uint32_t generation; };
    ValueRows values;
    std::uint64_t tag = pool_tag();
    std::vector<Slot> slots;
    std::uint32_t free_slot = none;
    explicit Impl(std::shared_ptr<const RecordLayout> layout) : values(std::move(layout)) {}
    bool live(RecordId record) const noexcept {
        return record.pool_ == tag && (record.generation_ & 1u) != 0
            && record.slot_ < slots.size() && slots[record.slot_].generation == record.generation_;
    }
    std::uint32_t locate(RecordId record) const {
        if (!live(record)) throw std::out_of_range("record is deleted or belongs to another pool");
        return slots[record.slot_].location;
    }
};

RecordPool::RecordPool(std::shared_ptr<const RecordLayout> layout) : impl_(std::make_unique<Impl>(std::move(layout))) {}
RecordPool::~RecordPool() = default;
RecordPool::RecordPool(RecordPool&&) noexcept = default;
RecordPool& RecordPool::operator=(RecordPool&&) noexcept = default;
const RecordLayout& RecordPool::layout() const noexcept { return impl_->values.layout(); }
std::size_t RecordPool::size() const noexcept { return impl_->values.size(); }
bool RecordPool::contains(RecordId record) const noexcept { return impl_ && impl_->live(record); }
RecordId RecordPool::create(std::span<const FieldValue> values) {
    if (impl_->free_slot == none && impl_->slots.size() >= none) throw std::length_error("too many record identities");
    if (impl_->free_slot == none) capacity(impl_->slots, impl_->slots.size() + 1);
    const auto slot = impl_->free_slot == none ? static_cast<std::uint32_t>(impl_->slots.size()) : impl_->free_slot;
    const auto row = impl_->values.append(values, slot);
    if (impl_->free_slot == none) impl_->slots.push_back({row, 1});
    else {
        auto& item = impl_->slots[slot];
        impl_->free_slot = item.location;
        item.location = row;
        ++item.generation;
    }
    return RecordId{impl_->tag, slot, impl_->slots[slot].generation};
}
RecordId RecordPool::clone(RecordId record) {
    (void)impl_->locate(record);
    std::vector<FieldValue> values;
    values.reserve(layout().size());
    for (std::size_t i = 0; i != layout().size(); ++i) {
        const auto field = layout().field(i);
        if (has(record, field)) values.push_back({field, get(record, field)});
    }
    return create(values);
}
void RecordPool::erase(RecordId record) {
    const auto move = impl_->values.erase(impl_->locate(record));
    if (move) impl_->slots[move->owner].location = move->row;
    auto& slot = impl_->slots[record.slot_];
    if (slot.generation == none) { slot.generation = 0; slot.location = none; }
    else { ++slot.generation; slot.location = impl_->free_slot; impl_->free_slot = record.slot_; }
}
bool RecordPool::has(RecordId record, Field field) const { return impl_->values.has(impl_->locate(record), field); }
Scalar RecordPool::get(RecordId record, Field field) const { return impl_->values.get(impl_->locate(record), field); }
double RecordPool::number(RecordId record, Field field) const { return impl_->values.number(impl_->locate(record), field); }
std::int64_t RecordPool::integer(RecordId record, Field field) const { return impl_->values.integer(impl_->locate(record), field); }
bool RecordPool::boolean(RecordId record, Field field) const { return impl_->values.boolean(impl_->locate(record), field); }
std::u16string_view RecordPool::text(RecordId record, Field field) const { return impl_->values.text(impl_->locate(record), field); }
void RecordPool::set(RecordId record, Field field, Scalar value) { impl_->values.set(impl_->locate(record), field, std::move(value)); }
void RecordPool::update(RecordId record, std::span<const FieldValue> values) { impl_->values.update(impl_->locate(record), values); }
void RecordPool::remove(RecordId record, Field field) { impl_->values.remove(impl_->locate(record), field); }
PoolMemory RecordPool::memory() const noexcept {
    auto result = impl_->values.memory();
    result.identity_capacity_bytes += impl_->slots.capacity() * sizeof(Impl::Slot);
    return result;
}

} // namespace diptrace::detail
