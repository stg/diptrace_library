#pragma once

#include <diptrace/conversion.hpp>
#include <diptrace/detail/assembly.hpp>
#include <diptrace/geometry.hpp>
#include <array>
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
bool has_library_hole_data(bool enabled, bool locked, geometry::Point position, double diameter, double drill);

// Decoded standalone footprint settings, also used to check an unnamed
// component attachment on a borrowed input cursor before allocating records.
struct FootprintModel3DFields {
    static constexpr std::int64_t default_color = 0x4B4B4B;
    using Vector = std::array<double, 3>;

    std::u16string file, variable_file;
    Vector offset{}, rotation{}, scale{1., 1., 1.};
    geometry::Point ipc_offset{};
    double height = 0.;
    std::int64_t units = 0, color = default_color, type = 0;
    bool mirror = false, no_search = false, keep_pins = false;

    [[nodiscard]] bool configured() const;
};

void append_footprint_model(LibraryImport&, LibraryImport::Node pattern, const FootprintModel3DFields&);
[[nodiscard]] bool has_footprint_model_settings(LibraryImport&, LibraryImport::Node model);

struct LibraryEndpoint { std::int64_t mode = -1, object = 0, subobject = 0, point = 0; };
// Old pad selections placed contour vertices immediately after fixed anchors.
// Current physical geometry reserves the next ten positions as well.
inline void modernize_legacy_pad_anchor(LibraryEndpoint& endpoint) {
    if (endpoint.mode == 0 && endpoint.point >= 10) endpoint.point += 10;
}
struct LibraryGroupKey {
    std::optional<LibraryImport::Node> target;
    bool ambiguous = false;
};
using LibraryGroupKeys = std::map<std::int64_t, LibraryGroupKey>;
bool index_library_group(LibraryGroupKeys&, std::int64_t key, std::optional<LibraryImport::Node>);
// Returns true when the selection remains unresolved. A known inactive group has no target.
bool bind_library_group(LibraryImport&, LibraryImport::Node, std::string_view type,
    std::int64_t key, const LibraryGroupKeys&);

struct LocalFootprint {
    struct Pending { LibraryImport::Node source; std::int64_t group, pad; std::string_view type; };
    struct GroupPosition { LibraryImport::Node group; std::optional<double> x, y; };
    std::vector<std::optional<LibraryImport::Node>> pads, shapes, holes;
    std::vector<LibraryImport::Node> dimensions;
    std::vector<Pending> pending;
    std::vector<GroupPosition> group_positions;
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
    const LibraryGroupKeys& groups, const Diagnostics&, std::string_view format);
void center_library_footprint(LibraryImport& build, LibraryImport::Node pattern, const LocalFootprint& objects,
                              bool shift_group_positions = true);
void center_library_footprint(LibraryImport& build, LibraryImport::Node pattern, const LocalFootprint& objects,
                              geometry::Point center, bool shift_group_positions);
std::optional<LibraryImport::Node> select_catalogue_entry(LibraryImport& build,
    LibraryImport::Node source, std::string_view reference, std::optional<LibraryImport::Node> scope,
    std::string_view kind, std::int64_t key, std::u16string name, std::string_view category_owner = "Pattern");

} // namespace diptrace::detail
