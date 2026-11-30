#pragma once

#include <diptrace/value.hpp>
#include <diptrace/schema.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace diptrace::detail {

// Operation-boundary values, never one resident variant per stored field.
using Null = diptrace::Null;
using Scalar = diptrace::Value;
using ScalarKind = diptrace::FieldKind;
using FieldSpec = diptrace::FieldDefinition;

class RecordLayout;

// A compiled field address is borrowed from an immutable, shared layout. Keep
// that layout alive while using it. A field from another layout is rejected.
class Field {
public:
    friend bool operator==(Field, Field) = default;

private:
    friend class RecordLayout;
    friend class RecordPool;
    friend class ValueRows;
    Field(const RecordLayout* layout, std::uint32_t index) : layout_(layout), index_(index) {}
    const RecordLayout* layout_;
    std::uint32_t index_;
};

class RecordLayout {
public:
    RecordLayout(std::string name, std::vector<FieldSpec> fields);
    ~RecordLayout();
    RecordLayout(const RecordLayout&) = delete;
    RecordLayout& operator=(const RecordLayout&) = delete;

    [[nodiscard]] std::string_view name() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] Field field(std::string_view name) const;
    [[nodiscard]] Field field(std::size_t index) const;
    [[nodiscard]] const FieldSpec& definition(Field field) const;
    [[nodiscard]] std::size_t row_bytes() const noexcept;

private:
    friend class RecordPool;
    friend class ValueRows;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct FieldValue { Field field; Scalar value; };

// Tokens carry pool identity and a generation, not an address into movable data.
// A deleted row never becomes a different live record through a retained token.
class RecordId {
public:
    RecordId() = default;
    friend bool operator==(RecordId, RecordId) = default;

private:
    friend class RecordPool;
    RecordId(std::uint64_t pool, std::uint32_t slot, std::uint32_t generation)
        : pool_(pool), slot_(slot), generation_(generation) {}
    std::uint64_t pool_ = 0;
    std::uint32_t slot_ = 0;
    std::uint32_t generation_ = 0;
};

struct PoolMemory {
    std::size_t records = 0;
    std::size_t row_bytes = 0;
    std::size_t value_capacity_bytes = 0;
    std::size_t identity_capacity_bytes = 0;
    std::size_t text_capacity_bytes = 0;
    std::size_t selector_capacity_bytes = 0;
};

struct RowMove { std::uint32_t owner; std::uint32_t row; };
struct RowUpdate { std::uint32_t row; std::vector<FieldValue> values; };
struct TargetId {
    std::uint32_t slot, generation;
    friend bool operator==(TargetId, TargetId) = default;
};

// Dense scalar storage with no identity registry of its own. The owning model
// supplies an owner token per row and updates that owner's location after swap
// removal. Row indices are private positions, never retained public handles.
class ValueRows {
public:
    explicit ValueRows(std::shared_ptr<const RecordLayout> layout);
    ~ValueRows();
    ValueRows(ValueRows&&) noexcept;
    ValueRows& operator=(ValueRows&&) noexcept;
    ValueRows(const ValueRows&) = delete;
    ValueRows& operator=(const ValueRows&) = delete;

    [[nodiscard]] const RecordLayout& layout() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    void reserve(std::size_t records);
    [[nodiscard]] std::uint32_t append(std::span<const FieldValue> values, std::uint32_t owner);
    // Decoder-only ingestion of disposable values. Values are normalized and
    // strings/selectors moved into storage; they are not preserved on failure.
    [[nodiscard]] std::uint32_t append_consuming(std::span<FieldValue> values, std::uint32_t owner);
    void normalize(Field field, Scalar& value) const;
    void bind_reference(std::uint32_t row, Field field, TargetId target);
    // row must be live. Erasure allocates nothing, including string release.
    [[nodiscard]] std::optional<RowMove> erase(std::uint32_t row) noexcept;
    [[nodiscard]] std::uint32_t owner(std::uint32_t row) const;
    [[nodiscard]] bool has(std::uint32_t row, Field field) const;
    [[nodiscard]] Scalar get(std::uint32_t row, Field field) const;
    [[nodiscard]] Scalar member(std::uint32_t row, Field field, std::size_t index) const;
    [[nodiscard]] double number(std::uint32_t row, Field field) const;
    [[nodiscard]] std::int64_t integer(std::uint32_t row, Field field) const;
    [[nodiscard]] bool boolean(std::uint32_t row, Field field) const;
    [[nodiscard]] std::u16string_view text(std::uint32_t row, Field field) const;
    // No target for null/unresolved. get() returns their meaningful value;
    // resolved targets need the owning model to construct a Record view.
    [[nodiscard]] std::optional<TargetId> reference(std::uint32_t row, Field field) const;
    void set(std::uint32_t row, Field field, Scalar value);
    void update(std::uint32_t row, std::span<const FieldValue> values);
    void update_consuming(std::uint32_t row, std::span<FieldValue> values);
    // Internal transaction boundary. Prepare validates/normalizes disposable
    // values and reserves all variable storage for the whole batch. No facts
    // change until commit. No pool mutation may intervene between the calls;
    // commit consumes the exact prepared batch and cannot allocate or reject.
    void prepare_updates(std::span<RowUpdate> updates);
    void commit_updates(std::span<RowUpdate> updates) noexcept;
    void remove(std::uint32_t row, Field field);
    [[nodiscard]] PoolMemory memory() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// A small identity facade used to test scalar storage independently of document
// ownership. Document storage uses ValueRows with its own SINGLE registry.
// Private scalar storage, not the document editing API: ownership, units,
// relationships and domain constraints belong above this layer. Rows contain
// primitive payloads, string indices and packed optional/boolean state. No
// per-row map, vector, variant or heap object is needed for a numeric record.
class RecordPool {
public:
    explicit RecordPool(std::shared_ptr<const RecordLayout> layout);
    ~RecordPool();
    RecordPool(RecordPool&&) noexcept;
    RecordPool& operator=(RecordPool&&) noexcept;
    RecordPool(const RecordPool&) = delete;
    RecordPool& operator=(const RecordPool&) = delete;

    [[nodiscard]] const RecordLayout& layout() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool contains(RecordId record) const noexcept;
    [[nodiscard]] RecordId create(std::span<const FieldValue> values);
    [[nodiscard]] RecordId clone(RecordId record);
    void erase(RecordId record);

    [[nodiscard]] bool has(RecordId record, Field field) const;
    [[nodiscard]] Scalar get(RecordId record, Field field) const;
    [[nodiscard]] double number(RecordId record, Field field) const;
    [[nodiscard]] std::int64_t integer(RecordId record, Field field) const;
    [[nodiscard]] bool boolean(RecordId record, Field field) const;
    // Borrowed text is invalidated by mutation of this pool, including reserve
    // and row/string movement. get() provides an independently owned value.
    [[nodiscard]] std::u16string_view text(RecordId record, Field field) const;
    void set(RecordId record, Field field, Scalar value);
    void update(RecordId record, std::span<const FieldValue> values);
    void remove(RecordId record, Field field);

    // Allocated payload capacity, excluding this object, shared layout and
    // allocator bookkeeping. Text is a conservative estimate including string
    // objects and character capacity (inline characters may be counted twice).
    // Use process measurements too; these counters are not a peak-memory claim.
    [[nodiscard]] PoolMemory memory() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace diptrace::detail
