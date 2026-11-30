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
void LocalFootprint::include(std::optional<geometry::Bounds> bounds) { if (bounds) body = body ? body->united(*bounds) : bounds; }
void LocalFootprint::clear() { body.reset(); pads.clear(); shapes.clear(); holes.clear(); dimensions.clear(); pending.clear(); }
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
void bind_local_footprint(LibraryImport& build, const LocalFootprint& objects, std::span<const Node> groups) {
    for (const auto& link : objects.pending) {
        if (link.group >= 0) {
            if (static_cast<std::uint64_t>(link.group) >= groups.size()) throw std::invalid_argument("group selection is outside its collection");
            build.resolve(link.source, "Group", groups[static_cast<std::size_t>(link.group)]);
        }
        if (link.pad >= 0) {
            const auto target = at(objects.pads, link.pad);
            if (!target) throw std::invalid_argument("drawing pad selection is outside its active collection");
            build.resolve(link.source, "Pad", *target);
        }
    }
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
void center_library_footprint(LibraryImport& build, Node p, const LocalFootprint& objects) {
    const auto body = objects.body;
    const auto c = body ? body->center() : geometry::Point{0, 0};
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
    for (const auto hole : objects.holes) if (hole) shift("LibraryHole", *hole, {"X", "Y"});
    for (const auto shape : objects.shapes) if (shape)
        for (const auto point : build.children(*build.child(*shape, "Points_New"), "pt")) shift("Point", point, {"X", "Y"});
    for (const auto dimension : objects.dimensions) shift("LibraryDimension", dimension, {"X1", "Y1", "X2", "Y2", "XD", "YD"});
    shift("Model3D", *build.child(p, "Model3D"), {"IPC_XOff", "IPC_YOff"});
}
} // namespace diptrace::detail
