#include <diptrace/unit_view.hpp>
#include <diptrace/schema.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace diptrace {
namespace {

bool measured(const FieldDefinition& field) {
    return field.unit == "shared length" || field.unit == "shared length squared" ||
        std::ranges::any_of(field.members, measured);
}

std::optional<double> number(const Value& value) {
    if (const auto* real = std::get_if<double>(&value)) return *real;
    if (const auto* integer = std::get_if<std::int64_t>(&value)) return static_cast<double>(*integer);
    return {};
}

Value project(const FieldDefinition& field, Value value, const LengthScale& scale, bool to_shared,
              const Value* current = nullptr) {
    if (auto* tuple = std::get_if<Tuple>(&value)) {
        if (field.kind != FieldKind::tuple || (!field.members.empty() && field.members.size() != tuple->size()))
            return value; // Ordinary schema validation diagnoses an invalid incoming shape.
        const auto* present = current ? std::get_if<Tuple>(current) : nullptr;
        for (std::size_t i = 0; i < tuple->size(); ++i) {
            const auto& member = field.members.empty() ? field : field.members[i];
            const auto* old = present && i < present->size() ? &(*present)[i] : nullptr;
            (*tuple)[i] = project(member, std::move((*tuple)[i]), scale, to_shared, old);
        }
        return value;
    }
    const bool area = field.unit == "shared length squared";
    if (!area && field.unit != "shared length") return value;
    if (std::holds_alternative<Null>(value)) return value;
    const auto amount = number(value);
    if (!amount || !std::isfinite(*amount)) throw std::invalid_argument("a measured field requires a finite number");

    // Reapplying an unchanged view does not round a stored fact again. This
    // also handles a projected signed length equal to the displayed sentinel.
    if (to_shared && current && number(*current) && number(project(field, *current, scale, false)) == amount)
        return *current;
    if ((field.unit_condition == UnitCondition::nonnegative && *amount < 0) ||
        std::ranges::any_of(field.unit_sentinels, [&](const auto& choice) { return number(choice) == amount; })) return value;
    if (area) return to_shared ? scale.area_to_shared(*amount) : scale.area_from_shared(*amount);
    return to_shared ? scale.to_shared(*amount) : scale.from_shared(*amount);
}

} // namespace

Value UnitRecord::get(std::string_view field) const {
    auto value = record_.get(field);
    const auto* definition = record_.field_definition(field);
    return definition && measured(*definition) ? project(*definition, std::move(value), scale_, false) : std::move(value);
}

Value UnitRecord::get(std::string_view field, Value fallback) const {
    return has(field) ? get(field) : std::move(fallback);
}

void UnitRecord::set(std::string_view field, Value value) {
    const NamedValue assignment{std::string(field), std::move(value)};
    update(std::span{&assignment, 1});
}

void UnitRecord::update(std::span<const NamedValue> values) {
    std::vector<NamedValue> shared;
    shared.reserve(values.size());
    for (const auto& [name, value] : values) {
        const auto* definition = record_.field_definition(name);
        if (definition && measured(*definition)) {
            const auto current = record_.get(name, Null{});
            shared.push_back({name, project(*definition, value, scale_, true, &current)});
        } else shared.push_back({name, value});
    }
    record_.update(shared);
}

std::optional<UnitRecord> UnitRecord::parent() const {
    auto parent = record_.parent();
    if (!parent) return {};
    return UnitRecord{std::move(*parent), unit()};
}

std::optional<UnitRecord> UnitRecord::target(std::string_view field) const {
    auto target = record_.target(field);
    if (!target) return {};
    return UnitRecord{std::move(*target), unit()};
}

std::vector<UnitReferenceUse> UnitRecord::incoming() const {
    const auto uses = record_.incoming();
    std::vector<UnitReferenceUse> result;
    result.reserve(uses.size());
    for (const auto& use : uses) result.push_back({UnitRecord{use.source, unit()}, use.name});
    return result;
}

UnitRecord UnitRecord::child(std::string_view kind, std::size_t ordinal) const {
    return UnitRecord{record_.child(kind, ordinal), unit()};
}

std::vector<UnitRecord> UnitRecord::wrap(std::vector<Record> records) const {
    std::vector<UnitRecord> result;
    result.reserve(records.size());
    for (auto& record : records) result.emplace_back(std::move(record), unit());
    return result;
}

std::vector<UnitRecord> UnitRecord::children(std::string_view kind) const {
    return wrap(record_.children(kind));
}

UnitRecord UnitRecord::add(std::string_view kind, const RecordInit& child, std::optional<std::size_t> ordinal) {
    return UnitRecord{record_.add(kind, child, ordinal), unit()};
}

UnitRecord UnitRecord::copy_to(const Record& parent, std::string_view kind, std::optional<std::size_t> ordinal) const {
    return UnitRecord{record_.copy_to(parent, kind, ordinal), unit()};
}

std::vector<UnitRecord> UnitRecord::select(std::string_view path, std::span<const Criterion> where) const {
    return wrap(diptrace::select(record_, path, where, unit()));
}

UnitRecord UnitRecord::one(std::string_view path, std::span<const Criterion> where) const {
    return UnitRecord{diptrace::one(record_, path, where, unit()), unit()};
}

std::vector<UnitRecord> UnitRecord::find_all(std::string_view kind, bool recursive, std::span<const Criterion> where) const {
    return wrap(diptrace::find_all(record_, kind, recursive, where, unit()));
}
} // namespace diptrace
