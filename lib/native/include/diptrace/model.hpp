#pragma once

#include <diptrace/schema.hpp>

#include <initializer_list>
#include <optional>
#include <stdexcept>

namespace diptrace {
namespace detail { class Assembler; struct ComparisonProjection; struct EditPreview; }
class ValidationView;
struct ComputedField;
using RecordValidation = void (*)(const ValidationView&, const Record&);
using ReferenceValidation = void (*)(const ValidationView&, const Record&, const Record&);
using FieldCalculation = Value (*)(const Record&, const ComputedField&);
using FieldOwner = std::optional<Record> (*)(const ValidationView&, const Record&);
using FieldProjection = std::optional<Value> (*)(const ValidationView&, const Record&);
using ChoiceCondition = bool (*)(const ValidationView&, const Record&);
using ProjectionDependents = void (*)(const ValidationView&, const Record&, std::span<const NamedValue>, std::vector<Record>&);

class ReferenceError : public std::invalid_argument {
public:
    using std::invalid_argument::invalid_argument;
};

// A definition selected from a particular owner's children. The owner can be
// the ownership root, a nearest ancestor or the source itself, optionally
// following one of that owner's references before walking singleton children.
struct SelectionScope {
    bool root = false;
    std::string ancestor;
    std::string through;
    std::vector<std::string> path;
    std::string kind;
    // An unavailable target may be reported against the nearest existing
    // owner when an optional collection (such as a footprint) is absent.
    bool allow_missing_path = false;
    // A fixed route to the owner, useful when two parent types share a
    // common child record. Use this or an ancestor type.
    std::uint8_t parents = 0;
};
// The selection ancestor owns this link collection and a required integer
// giving its last active position. Later entries are authored literal codes.
struct IndexedChoicePrefix {
    std::string collection;
    std::string last_active;
};
// A public integer view and a reference view over one compact choice. By
// default, codes below offset are literals and other codes select a child
// ordinal. When binding is explicit, integer input always denotes a literal.
// The reference view still projects a resolved target's current ordinal.
// An inactive choice retains its authored integer until activation. Optional
// absence is distinct from a present literal and an unavailable selection.
struct IndexedChoice {
    std::string field;
    std::int64_t offset = 0;
    std::int64_t cleared = 0;
    bool optional = false;
    std::optional<NamedValue> active_if = {};
    bool bind_ordinal = true;
    std::optional<IndexedChoicePrefix> prefix = {};
    ChoiceCondition condition = nullptr;
    FieldProjection number_projection = nullptr;
};
struct ReferenceDefinition {
    std::string name;
    std::vector<std::string> types;
    // An empty scope means the ownership root. Otherwise both ends must share
    // the nearest ancestor of this type, for example a footprint's Pattern.
    std::string scope;
    bool required = false;
    std::optional<SelectionScope> selection = {};
    ReferenceValidation validate = nullptr;
    std::optional<IndexedChoice> indexed = {};
};

enum class Calculation { ordinal, child_count, reference_ordinal, reference_property, reference_selector, selection_property, ancestor_property, function, indexed_choice, related_property };
struct ComputedField {
    std::string name;
    Calculation calculation;
    std::string source;   // child kind, reference name or forwarding target type
    std::string property; // target property or unresolved selector name
    std::int64_t offset = 0;
    Value fallback;
    FieldCalculation calculate = nullptr;
    FieldOwner owner = nullptr;
    bool read_only = false;
};
// ancestor_property forwards reads/writes to the nearest strict ancestor of
// source type. A detached read returns fallback; writes require that owner.
// related_property uses its owner callback and forwards to a stored property.
// A read-only alias still exposes the stored property's type and units.
// Mixed owner/local Record::update calls share one atomic transaction.

struct ChildDefinition {
    std::string name;
    std::vector<std::string> types;
    std::uint32_t minimum = 0;
    std::optional<std::uint32_t> maximum = 1;
};

struct ComputedFieldDefinition {
    std::string name;
    bool writable;
};
struct ProjectedField {
    std::string name;
    // A value replaces the stored property while the projection is active.
    // No value leaves the property's authored storage in control.
    FieldProjection calculate;
};

struct RecordDefinition {
    std::string name;
    std::vector<FieldDefinition> fields;
    std::vector<ChildDefinition> children;
    std::vector<ReferenceDefinition> references;
    std::vector<ComputedField> computed;
    RecordValidation validate = nullptr;
    // Stored inputs whose changes may affect incoming/outgoing relationships
    // anywhere in this record's subtree, for example Type or Enabled.
    std::vector<std::string> reference_inputs = {};
    std::vector<ProjectedField> projections = {};
    ProjectionDependents projection_dependents = nullptr;
};

// Immutable definitions shared by all documents using this catalogue. Family
// catalogues will be generated from the authoritative declarations; callers do
// not need a separate schema for each instance or serialization.
class Schema {
public:
    explicit Schema(std::vector<RecordDefinition> records);
    ~Schema();
    Schema(const Schema&) = delete;
    Schema& operator=(const Schema&) = delete;

    // Names borrow this catalogue. Field and child definitions are owned
    // snapshots of the declarations used by the validator and storage.
    [[nodiscard]] std::vector<std::string_view> record_types() const;
    [[nodiscard]] std::vector<FieldDefinition> field_definitions(std::string_view type) const;
    [[nodiscard]] std::vector<ComputedFieldDefinition> computed_fields(std::string_view type) const;
    [[nodiscard]] std::vector<ChildDefinition> child_definitions(std::string_view type) const;
    [[nodiscard]] std::vector<std::string_view> reference_targets(std::string_view type, std::string_view field) const;

private:
    friend class Document;
    friend class Record;
    friend class ModelStore;
    friend class detail::Assembler;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct ChildInit;
struct RecordInit {
    std::string type;
    std::vector<NamedValue> values;
    std::vector<ChildInit> children;
};
struct ChildInit { std::string name; RecordInit record; };

struct ModelMemory {
    std::size_t records = 0;
    std::size_t identity_capacity_bytes = 0;
    std::size_t value_capacity_bytes = 0;
    std::size_t child_capacity_bytes = 0;
    std::size_t text_capacity_bytes = 0;
    std::size_t reference_capacity_bytes = 0;
    std::size_t selector_capacity_bytes = 0;
    std::size_t selection_index_capacity_bytes = 0;
    std::size_t calculation_capacity_bytes = 0;
};

// Native ownership/field foundation. Family factories, domain references,
// units, queries and file adapters are still being integrated; this header
// currently exposes an experimental API, not complete DipTrace support.
class Document {
public:
    Document(std::shared_ptr<const Schema> schema, const RecordInit& root);
    Document(Document&&) noexcept = default;
    Document& operator=(Document&&) noexcept = default;
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;

    [[nodiscard]] Record root() const;
    [[nodiscard]] std::shared_ptr<const Schema> schema() const noexcept;
    [[nodiscard]] Record create(const RecordInit& record);
    [[nodiscard]] Document clone() const;
    [[nodiscard]] ModelMemory memory() const noexcept;
    void validate() const;

private:
    friend class detail::Assembler;
    friend struct detail::ComparisonProjection;
    explicit Document(std::shared_ptr<ModelStore> store) : store_(std::move(store)) {}
    std::shared_ptr<ModelStore> store_;
};

} // namespace diptrace
