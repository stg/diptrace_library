#pragma once

#include <diptrace/model.hpp>
#include <diptrace/detail/record_pool.hpp>

namespace diptrace::detail {

// Append-only decoder transaction, not an alternate editable model. It writes
// the final rows directly, exposes no Record views before validation and drops
// the whole unpublished design on an error. Family importers still own their
// modernization and domain rules. No input spelling or source tree is retained.
class Assembler {
public:
    class Type {
        friend class Assembler;
        Type(const Schema* owner, std::uint16_t index) : owner_(owner), index_(index) {}
        const Schema* owner_;
        std::uint16_t index_;
    };
    class Node {
        friend class Assembler;
        Node(std::uint64_t owner, std::uint32_t index) : owner_(owner), index_(index) {}
        std::uint64_t owner_;
        std::uint32_t index_;
    };
    struct CopyType {
        Type source, target;
        std::vector<std::pair<Field, Field>> fields;
        std::vector<FieldValue> defaults;
        std::vector<std::string_view> omitted_children;
    };

    explicit Assembler(std::shared_ptr<const Schema> schema);
    ~Assembler();
    Assembler(const Assembler&) = delete;
    Assembler& operator=(const Assembler&) = delete;
    [[nodiscard]] Type type(std::string_view name) const;
    [[nodiscard]] Field field(Type type, std::string_view name) const;
    [[nodiscard]] const FieldDefinition& definition(Type type, Field field) const;
    // Reuse a field buffer between rows. Values are consumed; absent optional
    // relationships are appended as null. Required relationships need an
    // explicit selector, then may be resolved after their target is appended.
    [[nodiscard]] Node append(Type type, std::vector<FieldValue>& values,
        std::optional<Node> parent = {}, std::string_view kind = {});
    // Duplicate an owned subtree during import. All live targets must belong
    // to that subtree and are rebound to the new identities.
    [[nodiscard]] Node copy_subtree(Node source, Node parent, std::string_view kind, std::span<const CopyType> types = {});
    // A family adapter can project a definition into a related placed type.
    // Compile the shared fields once, then copy rows into their final pools.
    [[nodiscard]] CopyType copy_type(std::string_view source, std::string_view target,
        std::initializer_list<NamedValue> defaults = {}, std::initializer_list<std::string_view> omitted_children = {}) const;
    void resolve(Node source, std::string_view field, Node target);
    // Modernization edits final unpublished rows in place. These scalar reads
    // expose no Record/store, and construction tokens expire at finish/abort.
    [[nodiscard]] Value get(Node node, Field field) const;
    [[nodiscard]] bool has(Node node, Field field) const;
    [[nodiscard]] std::optional<std::size_t> target_ordinal(Node node, Field field) const;
    [[nodiscard]] bool unresolved(Node node, Field field) const;
    [[nodiscard]] std::vector<Node> children(Node node, std::string_view kind = {}) const;
    [[nodiscard]] std::string path(Node node) const;
    void update(Node node, std::vector<FieldValue>& values);
    void remove_optional(Node node, Field field);
    // Reorder all children of an unpublished collection, keeping their identities.
    void reorder_children(Node parent, std::span<const Node> order);
    // Split a homogeneous collection into an empty sibling of the same type.
    // Preserve child identities while giving the suffix its own ordinals.
    void move_collection_suffix(Node source, Node destination, std::size_t first);
    // Construction leaves in a reference domain cannot be erased.
    void erase_leaf(Node node);
    // Import modernization can discard a batch of disjoint owned subtrees.
    // Domain rules preflight unavailable selectors. Resolved incoming links
    // from retained rows are checked here before any row is removed.
    void erase_closed_subtrees(std::span<const Node> roots);
    void abort() noexcept;
    [[nodiscard]] Document finish();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace diptrace::detail
