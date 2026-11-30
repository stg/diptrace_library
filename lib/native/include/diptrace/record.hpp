#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace diptrace {
class Value;
struct NamedValue;
struct RecordInit;
struct FieldDefinition;
class ModelStore;
class Document;
class RecordWalk;
class ValidationView;
struct ReferenceUse;
namespace detail { class ValueRows; struct LeafDetach; struct RecordHash; }

// An owning view into one native store. Copies share identity. Retaining any
// descendant retains its ownership tree; detach preserves data and explicit
// erase invalidates views. Views survive Document wrapper moves/destruction.
class Record {
public:
    Record() = default;
    ~Record();
    Record(const Record&);
    Record& operator=(const Record&);
    Record(Record&&) noexcept;
    Record& operator=(Record&&) noexcept;

    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] std::string_view type() const;
    [[nodiscard]] std::string_view kind() const;
    [[nodiscard]] std::optional<Record> parent() const;
    // Zero-based position within the parent's children of this kind. A
    // detached record has position zero; this is derived, not stored identity.
    [[nodiscard]] std::size_t ordinal() const;
    [[nodiscard]] std::string path() const;
    // Stored fields, primary references and calculated properties in declaration
    // order. Optional absent values are omitted unless requested. Names borrow
    // the immutable schema, retained by this record's store; no values are copied.
    [[nodiscard]] std::vector<std::string_view> field_names(bool include_absent = false) const;
    // Borrow a field declaration, including those of forwarded properties.
    // Purely calculated properties and references have no scalar declaration.
    [[nodiscard]] const FieldDefinition* field_definition(std::string_view field) const;
    [[nodiscard]] bool has(std::string_view field) const;
    // True when an ordinal-capable integer currently follows the record.
    [[nodiscard]] bool follows_ordinal(std::string_view field) const;
    [[nodiscard]] Value get(std::string_view field) const;
    [[nodiscard]] Value get(std::string_view field, Value fallback) const;
    [[nodiscard]] double number(std::string_view field) const;
    [[nodiscard]] std::int64_t integer(std::string_view field) const;
    [[nodiscard]] bool boolean(std::string_view field) const;
    [[nodiscard]] std::u16string text(std::string_view field) const;
    [[nodiscard]] Value member(std::string_view field, std::size_t index) const;
    [[nodiscard]] Value member(std::string_view field, std::string_view name) const;
    void set_member(std::string_view field, std::size_t index, Value value);
    void set_member(std::string_view field, std::string_view name, Value value);
    void set(std::string_view field, Value value);
    void update(std::span<const NamedValue> values);
    void update(std::initializer_list<NamedValue> values);
    void remove(std::string_view field);
    [[nodiscard]] std::optional<Record> target(std::string_view field) const;
    [[nodiscard]] std::vector<ReferenceUse> incoming() const;

    [[nodiscard]] std::size_t child_count(std::string_view kind = {}) const;
    [[nodiscard]] Record child(std::string_view kind, std::size_t ordinal = 0) const;
    // An explicit snapshot of views, rather than a resident wrapper per child.
    [[nodiscard]] std::vector<Record> children(std::string_view kind = {}) const;
    // Lazy depth-first traversal in ownership order.
    [[nodiscard]] RecordWalk walk(bool include_self = false) const;
    void append(std::string_view kind, const Record& child);
    // Create an attached subtree atomically. Its references may point to
    // existing records in the destination tree.
    [[nodiscard]] Record add(std::string_view kind, const RecordInit& child,
                             std::optional<std::size_t> ordinal = {});
    // Ordinal is within kind, after removal from the previous position.
    void move_to(const Record& parent, std::string_view kind,
                 std::optional<std::size_t> ordinal = std::nullopt);
    void detach();
    void erase();
    [[nodiscard]] Record clone() const;
    [[nodiscard]] Record copy_to(const Record& parent, std::string_view kind,
                                 std::optional<std::size_t> ordinal = std::nullopt) const;
    friend bool operator==(const Record& a, const Record& b) noexcept {
        return a.store_ == b.store_ && a.slot_ == b.slot_ && a.generation_ == b.generation_;
    }

private:
    friend class Document;
    friend class ModelStore;
    friend class RecordWalk;
    friend class ValidationView;
    friend class detail::ValueRows;
    friend struct detail::LeafDetach;
    friend struct detail::RecordHash;
    Record(std::shared_ptr<ModelStore> store, std::uint32_t slot);
    std::shared_ptr<ModelStore> store_;
    std::uint32_t slot_ = 0;
    std::uint32_t generation_ = 0;
};

// An unfinished walk is invalidated by structural edits in its document.
// Field edits can be made through yielded records without invalidating it.
class RecordWalk {
public:
    [[nodiscard]] std::optional<Record> next();

private:
    friend class Record;
    RecordWalk(const Record& start, bool include_self);
    struct Frame { std::uint32_t parent; std::size_t next_child; };
    Record start_;
    std::vector<Frame> frames_;
    std::uint64_t ownership_revision_;
    bool include_self_;
};

struct ReferenceUse { Record source; std::string name; };
} // namespace diptrace
