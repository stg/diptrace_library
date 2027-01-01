#include <diptrace/detail/library_import.hpp>
#include <diptrace/pattern.hpp>
#include <algorithm>
#include <cmath>

namespace diptrace::detail {
LibraryImport::LibraryImport(std::shared_ptr<const Schema> schema, Prototype prototype)
    : output(std::move(schema)), prototype_(prototype) {
    if (!prototype_) throw std::invalid_argument("library import needs a default provider");
}
LibraryImport::Row::Row(Assembler& output, RecordInit prototype)
    : type(output.type(prototype.type)), defaults(std::move(prototype.values)) {}
Field LibraryImport::Row::field(Assembler& output, std::string_view name) {
    if (const auto found = addresses.find(name); found != addresses.end()) return found->second;
    return addresses.emplace(std::string(name), output.field(type, name)).first->second;
}
LibraryImport::Row& LibraryImport::row(std::string_view name) {
    if (const auto found = rows_.find(name); found != rows_.end()) return found->second;
    return rows_.emplace(std::piecewise_construct, std::forward_as_tuple(std::string(name)),
        std::forward_as_tuple(output, prototype_(name))).first->second;
}
LibraryImport::Node LibraryImport::append(std::string_view type, std::optional<Node> parent,
        std::string_view kind, std::span<const NamedValue> supplied) {
    auto& declared = row(type); values.clear();
    for (const auto& item : declared.defaults) values.emplace_back(declared.field(output, item.name), item.value);
    for (const auto& item : supplied) {
        const auto address = declared.field(output, item.name);
        const auto found = std::find_if(values.begin(), values.end(), [&](const auto& v) { return v.field == address; });
        if (found == values.end()) values.emplace_back(address, item.value); else found->value = item.value;
    }
    return output.append(declared.type, values, parent, kind);
}
LibraryImport::Node LibraryImport::append_tree(const RecordInit& record, Node parent, std::string_view kind) {
    const auto result = append(record.type, parent, kind, record.values);
    for (const auto& child : record.children) (void)append_tree(child.record, result, child.name);
    return result;
}
Field LibraryImport::field(std::string_view type, std::string_view name) { return row(type).field(output, name); }
const FieldDefinition& LibraryImport::definition(std::string_view type, std::string_view name) {
    auto& declared = row(type); return output.definition(declared.type, declared.field(output, name));
}
Value LibraryImport::get(std::string_view type, Node node, std::string_view name) { return output.get(node, field(type, name)); }
double LibraryImport::number(std::string_view type, Node node, std::string_view name) {
    const auto current = get(type, node, name);
    if (const auto* real = std::get_if<double>(&current)) return *real;
    if (const auto* integer = std::get_if<std::int64_t>(&current)) return static_cast<double>(*integer);
    throw std::logic_error("construction property is not numeric");
}
std::int64_t LibraryImport::integer(std::string_view type, Node node, std::string_view name) {
    const auto current = get(type, node, name);
    if (const auto* integer = std::get_if<std::int64_t>(&current)) return *integer;
    if (const auto* real = std::get_if<double>(&current); real && std::isfinite(*real) && std::trunc(*real) == *real && *real >= -0x1p63 && *real < 0x1p63)
        return static_cast<std::int64_t>(*real);
    throw std::logic_error("construction property is not integral");
}
bool LibraryImport::boolean(std::string_view type, Node node, std::string_view name) { return std::get<bool>(get(type, node, name)); }
void LibraryImport::update(std::string_view type, Node node, std::span<const NamedValue> supplied) {
    values.clear(); for (const auto& item : supplied) values.emplace_back(field(type, item.name), item.value);
    output.update(node, values);
}
std::optional<LibraryImport::Node> LibraryImport::child(Node owner, std::string_view kind) {
    const auto found = output.children(owner, kind);
    if (found.empty()) return {};
    if (found.size() != 1) throw std::logic_error("expected one construction child");
    return found.front();
}
RecordInit pattern_import_prototype(std::string_view type) {
    if (type == "Pattern") return pattern::new_pattern();
    if (type == "LibraryPad") return pattern::new_pad();
    if (type == "LibraryPatternDrawing") return pattern::new_drawing();
    if (type == "TextDrawing") return pattern::new_drawing(7);
    if (type == "LibraryDimension") return pattern::new_dimension();
    if (type == "PatternLocalGroup") return pattern::new_group();
    if (type == "PadTerminal") return {"PadTerminal", {{"Type", std::int64_t{0}}, {"Angle", 0.}, {"X", 0.}, {"Y", 0.},
        {"ShapeWidth", 0.}, {"ShapeHeight", 0.}, {"ShapeCorner", 0.}}, {}};
    if (type == "Model3D" || type == "ModelOffset" || type == "ModelRotate" || type == "ModelZoom") {
        const auto prototype = pattern::new_pattern();
        for (const auto& child : prototype.children) if (child.name == "Model3D") {
            if (type == "Model3D") return child.record;
            for (const auto& vector : child.record.children) if (vector.record.type == type) return vector.record;
        }
        throw std::logic_error("3D constructor defaults are unavailable");
    }
    return {std::string(type), {}, {}};
}
bool has_library_hole_data(bool enabled, bool locked, geometry::Point position, double diameter, double drill) {
    // Empty boundary slots can carry a group index without owning a hole.
    return enabled || locked || position.x != 0 || position.y != 0 || diameter != 0 || drill != 0;
}
bool FootprintModel3DFields::configured() const {
    if (!file.empty() || !variable_file.empty() || offset != Vector{} || rotation != Vector{} ||
        ipc_offset != geometry::Point{} || height != 0. || type != 0 || mirror || no_search || keep_pins ||
        (units != 0 && units != -1)) return true;

    // The vacant 3D block uses unit scale and stock gray, or a zero scale
    // that can also carry a cleared color with the default unit selection.
    if (scale == Vector{1., 1., 1.}) return color != default_color;
    return scale != Vector{} || (color != default_color && (color != 0 || units != 0));
}

void append_footprint_model(LibraryImport& build, LibraryImport::Node pattern, const FootprintModel3DFields& fields) {
    const auto model = build.append("Model3D", pattern, "Model3D", {
        {"Model3DFile", fields.file}, {"Model3DFile_Variable", fields.variable_file},
        {"Mirror", fields.mirror}, {"NoSearch", fields.no_search}, {"Units", fields.units},
        {"IPC_XOff", fields.ipc_offset.x}, {"IPC_YOff", fields.ipc_offset.y}, {"AutoHeight", fields.height},
        {"AutoColor", fields.color}, {"Type", fields.type}, {"KeepPins", fields.keep_pins},
    });
    const auto add_vector = [&](std::string_view kind, std::string_view type, const FootprintModel3DFields::Vector& values) {
        (void)build.append(type, model, kind, {{"X", values[0]}, {"Y", values[1]}, {"Z", values[2]}});
    };
    add_vector("Offset", "ModelOffset", fields.offset);
    add_vector("Rotate", "ModelRotate", fields.rotation);
    add_vector("Zoom", "ModelZoom", fields.scale);
}

bool has_footprint_model_settings(LibraryImport& build, LibraryImport::Node model) {
    static constexpr std::string_view type = "Model3D";
    FootprintModel3DFields fields;
    fields.file = std::get<std::u16string>(build.get(type, model, "Model3DFile"));
    fields.variable_file = std::get<std::u16string>(build.get(type, model, "Model3DFile_Variable"));
    fields.mirror = build.boolean(type, model, "Mirror");
    fields.no_search = build.boolean(type, model, "NoSearch");
    fields.units = build.integer(type, model, "Units");
    fields.ipc_offset = {build.number(type, model, "IPC_XOff"), build.number(type, model, "IPC_YOff")};
    fields.height = build.number(type, model, "AutoHeight");
    fields.color = build.integer(type, model, "AutoColor");
    fields.type = build.integer(type, model, "Type");
    fields.keep_pins = build.boolean(type, model, "KeepPins");
    const auto load_vector = [&](std::string_view kind, std::string_view vector_type, FootprintModel3DFields::Vector& values) {
        if (const auto node = build.child(model, kind))
            values = {build.number(vector_type, *node, "X"), build.number(vector_type, *node, "Y"),
                      build.number(vector_type, *node, "Z")};
    };
    load_vector("Offset", "ModelOffset", fields.offset);
    load_vector("Rotate", "ModelRotate", fields.rotation);
    load_vector("Zoom", "ModelZoom", fields.scale);
    return fields.configured();
}

void LocalFootprint::include(std::optional<geometry::Bounds> bounds) { if (bounds) body = body ? body->united(*bounds) : bounds; }
void LocalFootprint::clear() {
    body.reset(); pads.clear(); shapes.clear(); holes.clear(); dimensions.clear(); pending.clear(); group_positions.clear();
}
namespace {
using Node = LibraryImport::Node;
std::optional<Node> at(const std::vector<std::optional<Node>>& items, std::int64_t index) {
    return index >= 0 && static_cast<std::uint64_t>(index) < items.size() ? items[static_cast<std::size_t>(index)] : std::nullopt;
}
std::optional<Node> at(LibraryImport& build, Node owner, std::string_view name, std::int64_t index) {
    const auto items = build.children(owner, name);
    return index >= 0 && static_cast<std::uint64_t>(index) < items.size() ? std::optional<Node>{items[static_cast<std::size_t>(index)]} : std::nullopt;
}
}
LocalAttachment resolve_library_endpoint(LibraryImport& build, const LibraryEndpoint& e, const LocalFootprint& objects,
        std::string_view drawing_type) {
    LocalAttachment hit;
    if (e.mode == 0 || e.mode == 2) hit.target = at(e.mode == 0 ? objects.pads : objects.holes, e.subobject);
    else if (e.mode == 1) {
        hit.target = at(objects.shapes, e.subobject);
        if (hit.target) {
            const auto type = build.integer(drawing_type, *hit.target, "Type");
            if (type == 8 || type == 9) {
                hit.container = hit.target;
                hit.vertex = true;
                const auto points = build.child(*hit.container, "Points_New");
                hit.target = points ? at(build, *points, "pt", e.point) : std::nullopt;
            }
        }
    } else if (e.mode == 3) {
        hit.container = at(objects.pads, e.object);
        if (hit.container) {
            hit.target = at(build, *hit.container, "PadTerminal", e.subobject);
            if (hit.target && build.integer("PadTerminal", *hit.target, "Type") == 3 && e.point > 0) {
                hit.container = hit.target;
                hit.vertex = true;
                const auto points = build.child(*hit.container, "ShapePoints");
                hit.target = points ? at(build, *points, "pt", e.point - 1) : std::nullopt;
            }
        }
    }
    return hit;
}
void bind_library_endpoint(LibraryImport& build, Node source, const LibraryEndpoint& e,
        std::string_view side, const LocalFootprint& objects, std::string_view dimension_type,
        std::string_view drawing_type, bool enabled) {
    if (e.mode < 0) return;
    const auto [target, container, vertex] = enabled ? resolve_library_endpoint(build, e, objects, drawing_type) : LocalAttachment{};
    const auto reference = "Attachment" + std::string(side);
    if (target) {
        build.resolve(source, reference, *target);
        if (!vertex) build.update(dimension_type, source, {{"Anchor" + std::string(side), e.point}});
        return;
    }
    std::vector<NamedValue> selectors{{"Connected", e.mode}, {"Point", e.point}};
    if (!container || (e.mode == 3 && !vertex)) selectors.push_back({"SubObject", e.subobject});
    if (!container && (e.mode >= 3 || e.object != 0)) selectors.push_back({"Object", e.object});
    build.update(dimension_type, source, {{reference, UnresolvedReference{std::move(selectors)}}});
    if (container) build.resolve(source, "AttachmentContainer" + std::string(side), *container);
}
bool index_library_group(LibraryGroupKeys& groups, std::int64_t key, std::optional<Node> group) {
    const auto [row, inserted] = groups.try_emplace(key, LibraryGroupKey{group});
    if (!inserted) row->second = {{}, true};
    return inserted;
}

bool bind_library_group(LibraryImport& build, Node source, std::string_view type,
        std::int64_t key, const LibraryGroupKeys& groups) {
    if (key < 0) return false;
    if (const auto row = groups.find(key); row != groups.end() && !row->second.ambiguous) {
        if (row->second.target) build.resolve(source, "Group", *row->second.target);
        return false;
    }
    build.update(type, source, {{"Group", UnresolvedReference{{{"Index", key}}}}});
    return true;
}

void bind_local_footprint(LibraryImport& build, const LocalFootprint& objects, const LibraryGroupKeys& groups,
        const Diagnostics& diagnostics, std::string_view format) {
    std::size_t unavailable = 0;
    for (const auto& link : objects.pending) {
        if (bind_library_group(build, link.source, link.type, link.group, groups)) ++unavailable;
        if (link.pad >= 0) {
            const auto target = at(objects.pads, link.pad);
            if (target) build.resolve(link.source, "Pad", *target);
            else if (build.integer(link.type, link.source, "Type") == 0)
                build.update(link.type, link.source, {{"Pad", UnresolvedReference{{{"Index", link.pad}}}}});
            else throw std::invalid_argument("drawing pad selection is outside its active collection");
        }
    }
    if (diagnostics.report && unavailable)
        diagnostics.report->notices.push_back({"unresolved-local-reference", std::string(format),
            "Unavailable or ambiguous footprint group selections (" + std::to_string(unavailable) + ").", {},
            "The original selectors remain available in the model.", Severity::warning, Operation::import_,
            diagnostics.file, diagnostics.label});
}
std::optional<Node> select_catalogue_entry(LibraryImport& build, Node source, std::string_view reference,
        std::optional<Node> scope, std::string_view kind, std::int64_t key, std::u16string name, std::string_view category_owner) {
    if (key == -1 && name.empty()) return {};
    std::optional<Node> selected; bool ambiguous = false;
    const auto type = kind == "Category" ? "CatalogCategory" : kind == "Type" ? "CatalogType" : "CatalogSubtype";
    if (scope) for (const auto candidate : build.children(*scope, kind))
        if (build.integer(type, candidate, "Index") == key && std::get<std::u16string>(build.get(type, candidate, "Name")) == name) {
            if (selected) ambiguous = true; else selected = candidate;
        }
    if (selected && !ambiguous) { build.resolve(source, reference, *selected); return selected; }
    build.update(reference == "Category" ? category_owner : "LibraryClassification", source,
        {{std::string(reference), UnresolvedReference{{{"Index", key}, {"Name", std::move(name)}}}}});
    return {};
}
void center_library_footprint(LibraryImport& build, Node p, const LocalFootprint& objects, bool shift_group_positions) {
    center_library_footprint(build, p, objects, objects.body ? objects.body->center() : geometry::Point{}, shift_group_positions);
}
void center_library_footprint(LibraryImport& build, Node p, const LocalFootprint& objects, geometry::Point c,
                             bool shift_group_positions) {
    const auto group_shift = shift_group_positions ? c : geometry::Point{0, 0};
    for (const auto& [group, x, y] : objects.group_positions)
        build.update("PatternLocalGroup", group, {{"Position", Tuple{x ? Value{*x - group_shift.x} : Value{Null{}},
                                                                    y ? Value{*y - group_shift.y} : Value{Null{}}}}});
    if (c.x == 0 && c.y == 0) return;
    std::vector<NamedValue> values; values.reserve(6);
    const auto shift = [&](std::string_view type, Node node, std::initializer_list<std::string_view> names) {
        values.clear();
        for (const auto name : names) values.push_back({std::string(name), build.number(type, node, name) -
            (name.starts_with('X') || name == "OriginX" || name == "IPC_XOff" ? c.x : c.y)});
        build.update(type, node, values);
    };
    shift("Pattern", p, {"OriginX", "OriginY"});
    for (const auto pad : objects.pads) if (pad) shift("LibraryPad", *pad, {"X", "Y"});
    if (const auto holes = build.child(p, "Holes"))
        for (const auto hole : build.children(*holes, "Hole")) shift("LibraryHole", hole, {"X", "Y"});
    if (const auto drawings = build.child(p, "Shapes"))
        for (const auto shape : build.children(*drawings, "Shape"))
            if (const auto points = build.child(shape, "Points_New"))
                for (const auto point : build.children(*points, "pt")) shift("Point", point, {"X", "Y"});
    for (const auto dimension : objects.dimensions) shift("LibraryDimension", dimension, {"X1", "Y1", "X2", "Y2", "XD", "YD"});
    shift("Model3D", *build.child(p, "Model3D"), {"IPC_XOff", "IPC_YOff"});
}
} // namespace diptrace::detail
