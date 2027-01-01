#pragma once

#include <diptrace/asc.hpp>
#include <diptrace/detail/library_import.hpp>

#include <set>

namespace diptrace::detail {

// The two standalone ASC library families share physical record grammar.
// Family-level defaults, positional headers and logical selections stay
// explicit. The cursor writes to the model's construction pools.
class AscFootprintInput : protected LibraryImport, protected LocalFootprint {
protected:
    AscFootprintInput(asc::Reader reader, std::shared_ptr<const Schema> schema, Prototype prototype, bool attached,
        const Diagnostics&);

    using Seen = std::set<std::u16string_view, std::less<>>;
    using Endpoint = LibraryEndpoint;
    struct ClassKeys { std::u16string type, subtype; std::int64_t type_key, subtype_key; };
    struct Classification { Node node; ClassKeys keys; };
    struct Category { Node owner; std::u16string name; std::int64_t key = -1; std::vector<Classification> rows; };

    asc::Reader input;
    const Diagnostics& diagnostics_;
    std::vector<Node> unallocated_footprints;
    [[noreturn]] void error(std::string message) const;
    static std::string ascii(std::u16string_view name);
    std::u16string_view open(Seen* seen = nullptr);
    bool more() const;
    void required(const Seen& seen, std::initializer_list<std::u16string_view> names) const;
    double real();
    Value scalar(std::string_view type, std::string_view name);
    void field(std::string_view type, std::optional<Node> node, std::string_view name);
    static void put(RecordInit& record, std::string name, Value value);
    RecordInit point_rows(bool counted);
    void discard_points();
    void points(Node owner, std::string_view kind, bool counted = false);
    void layers(bool symbol = false);
    void users(std::optional<Node> owner, bool keep_empty = true);
    void suppliers(std::optional<Node> owner, bool retain_empty = false);
    void classifications(std::optional<Node> owner, std::string_view kind, Category* category);
    void resolve_category(Category& request, std::optional<Node> catalogue, std::string_view type);
    std::optional<Category> footprint(Node parent);

private:
    struct Dimension { Node node; Endpoint first, second; };
    std::vector<Dimension> endpoints;
    LibraryGroupKeys groups;
    const bool attached_;

    std::vector<ChildInit> terminals();
    RecordInit mask_segments();
    std::vector<geometry::Point> polygon(Node owner, std::string_view kind);
    void include_pad(Node node);
    void read_pads(std::optional<Node> owner);
    void shape(std::optional<Node> collection, std::optional<geometry::Point> extent);
    void read_shapes(std::optional<Node> owner, std::optional<geometry::Point> extent);
    void read_holes(std::optional<Node> owner);
    void read_dimensions(std::optional<Node> owner);
    void read_groups(std::optional<Node> owner);
    void possible_names(std::optional<Node> owner);
};

} // namespace diptrace::detail
