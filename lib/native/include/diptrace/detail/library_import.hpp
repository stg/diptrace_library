#pragma once

#include <diptrace/detail/assembly.hpp>
#include <diptrace/geometry.hpp>
#include <map>

namespace diptrace::detail {

// Schema-aware bulk construction shared by library importers. Values go into
// final native pools; this cache contains one address/default set per type.
class LibraryImport {
public:
    using Node = Assembler::Node;
    using Fields = std::vector<FieldValue>;
    using Prototype = RecordInit (*)(std::string_view);
    LibraryImport(std::shared_ptr<const Schema> schema, Prototype prototype);
    [[nodiscard]] Node append(std::string_view type, std::optional<Node> parent = {},
        std::string_view kind = {}, std::span<const NamedValue> supplied = {});
    [[nodiscard]] Node append(std::string_view type, std::optional<Node> parent,
        std::string_view kind, std::initializer_list<NamedValue> supplied) {
        return append(type, parent, kind, std::span<const NamedValue>{supplied});
    }
    [[nodiscard]] Node append_tree(const RecordInit& record, Node parent, std::string_view kind);
    [[nodiscard]] Field field(std::string_view type, std::string_view name);
    [[nodiscard]] const FieldDefinition& definition(std::string_view type, std::string_view name);
    [[nodiscard]] Value get(std::string_view type, Node node, std::string_view name);
    [[nodiscard]] double number(std::string_view type, Node node, std::string_view name);
    [[nodiscard]] std::int64_t integer(std::string_view type, Node node, std::string_view name);
    [[nodiscard]] bool boolean(std::string_view type, Node node, std::string_view name);
    void update(std::string_view type, Node node, std::span<const NamedValue> supplied);
    void update(std::string_view type, Node node, std::initializer_list<NamedValue> supplied) {
        update(type, node, std::span<const NamedValue>{supplied});
    }
    [[nodiscard]] std::optional<Node> child(Node owner, std::string_view kind);
    [[nodiscard]] std::vector<Node> children(Node owner, std::string_view kind = {}) const { return output.children(owner, kind); }
    void resolve(Node source, std::string_view field, Node target) { output.resolve(source, field, target); }
    [[nodiscard]] Document finish() { return output.finish(); }
    [[nodiscard]] Assembler& assembler() noexcept { return output; }

protected:
    Assembler output;
    Fields values;

private:
    struct Row {
        Assembler::Type type;
        std::vector<NamedValue> defaults;
        std::map<std::string, Field, std::less<>> addresses;
        Row(Assembler& output, RecordInit prototype);
        Field field(Assembler& output, std::string_view name);
    };
    Prototype prototype_;
    std::map<std::string, Row, std::less<>> rows_;
    Row& row(std::string_view name);
};

RecordInit pattern_import_prototype(std::string_view type);

struct LibraryEndpoint { std::int64_t mode = -1, object = 0, subobject = 0, point = 0; };
struct LocalFootprint {
    struct Pending { LibraryImport::Node source; std::int64_t group, pad; };
    std::vector<std::optional<LibraryImport::Node>> pads, shapes, holes;
    std::vector<LibraryImport::Node> dimensions;
    std::vector<Pending> pending;
    std::optional<geometry::Bounds> body;
    void include(std::optional<geometry::Bounds> bounds);
    void clear();
};
struct LocalAttachment {
    std::optional<LibraryImport::Node> target, container;
    bool vertex = false;
};
LocalAttachment resolve_library_endpoint(LibraryImport&, const LibraryEndpoint&, const LocalFootprint&,
    std::string_view drawing_type = "LibraryPatternDrawing");
void bind_library_endpoint(LibraryImport& build, LibraryImport::Node source,
    const LibraryEndpoint& endpoint, std::string_view side, const LocalFootprint& objects,
    std::string_view dimension_type = "LibraryDimension", std::string_view drawing_type = "LibraryPatternDrawing",
    bool enabled = true);
void bind_local_footprint(LibraryImport& build, const LocalFootprint& objects,
    std::span<const LibraryImport::Node> groups);
void center_library_footprint(LibraryImport& build, LibraryImport::Node pattern, const LocalFootprint& objects);
std::optional<LibraryImport::Node> select_catalogue_entry(LibraryImport& build,
    LibraryImport::Node source, std::string_view reference, std::optional<LibraryImport::Node> scope,
    std::string_view kind, std::int64_t key, std::u16string name, std::string_view category_owner = "Pattern");

} // namespace diptrace::detail
