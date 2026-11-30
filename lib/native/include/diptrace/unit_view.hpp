#pragma once

#include <diptrace/query.hpp>

namespace diptrace {

struct UnitReferenceUse;

// An owning view of an existing record. Only declared lengths and areas are
// projected, with no change to stored coordinate axes or display settings.
class UnitRecord {
public:
    explicit UnitRecord(Record record, LengthUnit unit = LengthUnit::mm)
        : record_(std::move(record)), scale_(unit) {}

    [[nodiscard]] Record model() const { return record_; }
    [[nodiscard]] LengthUnit unit() const noexcept { return scale_.unit(); }
    [[nodiscard]] const FieldDefinition* field_definition(std::string_view field) const {
        return record_.field_definition(field);
    }
    [[nodiscard]] bool has(std::string_view field) const { return record_.has(field); }
    [[nodiscard]] Value get(std::string_view field) const;
    [[nodiscard]] Value get(std::string_view field, Value fallback) const;
    void set(std::string_view field, Value value);
    void update(std::span<const NamedValue> values);
    void update(std::initializer_list<NamedValue> values) { update(std::span{values.begin(), values.size()}); }
    void remove(std::string_view field) { record_.remove(field); }

    [[nodiscard]] std::optional<UnitRecord> parent() const;
    [[nodiscard]] std::optional<UnitRecord> target(std::string_view field) const;
    [[nodiscard]] std::vector<UnitReferenceUse> incoming() const;
    [[nodiscard]] std::size_t child_count(std::string_view kind = {}) const { return record_.child_count(kind); }
    [[nodiscard]] UnitRecord child(std::string_view kind, std::size_t ordinal = 0) const;
    [[nodiscard]] std::vector<UnitRecord> children(std::string_view kind = {}) const;
    [[nodiscard]] std::vector<UnitRecord> select(std::string_view path, std::span<const Criterion> where = {}) const;
    [[nodiscard]] UnitRecord one(std::string_view path, std::span<const Criterion> where = {}) const;
    [[nodiscard]] std::vector<UnitRecord> find_all(std::string_view kind = {}, bool recursive = false,
                                                    std::span<const Criterion> where = {}) const;
    // RecordInit drafts use canonical values, including nested drafts.
    // Returned records carry the same unit view as the caller.
    [[nodiscard]] UnitRecord add(std::string_view kind, const RecordInit& child, std::optional<std::size_t> ordinal = {});
    void append(std::string_view kind, const Record& child) { record_.append(kind, child); }
    void append(std::string_view kind, const UnitRecord& child) { append(kind, child.record_); }
    void move_to(const Record& parent, std::string_view kind, std::optional<std::size_t> ordinal = {}) {
        record_.move_to(parent, kind, ordinal);
    }
    void move_to(const UnitRecord& parent, std::string_view kind, std::optional<std::size_t> ordinal = {}) {
        move_to(parent.record_, kind, ordinal);
    }
    [[nodiscard]] UnitRecord copy_to(const Record& parent, std::string_view kind, std::optional<std::size_t> ordinal = {}) const;
    [[nodiscard]] UnitRecord copy_to(const UnitRecord& parent, std::string_view kind, std::optional<std::size_t> ordinal = {}) const {
        return copy_to(parent.record_, kind, ordinal);
    }
    void detach() { record_.detach(); }
    void erase() { record_.erase(); }
    [[nodiscard]] UnitRecord clone() const { return UnitRecord{record_.clone(), unit()}; }
private:
    Record record_;
    LengthScale scale_;
    [[nodiscard]] std::vector<UnitRecord> wrap(std::vector<Record> records) const;
};

struct UnitReferenceUse {
    UnitRecord source;
    std::string name;
};
} // namespace diptrace
