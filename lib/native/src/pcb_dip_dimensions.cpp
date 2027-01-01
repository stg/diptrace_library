#include "pcb_dip_lookup.hpp"
#include "pcb_import.hpp"
#include "pcb_import_dimensions.hpp"

#include <diptrace/validation.hpp>
#include <algorithm>
#include <unordered_map>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

using enum PcbDimensionTarget;
constexpr auto radius_dimension = 3;

struct Side { const char* attachment; const char* container; const char* anchor; const char* panel_anchor; };
constexpr std::array sides{
    Side{"Attachment1", "AttachmentContainer1", "Anchor1", "PanelAnchor1"},
    Side{"Attachment2", "AttachmentContainer2", "Anchor2", "PanelAnchor2"}};

bool drawing_vertex(std::int64_t type) { return type == 0 || type == 1 || type == 8 || type == 9; }
bool footprint_vertex(std::int64_t type) { return type == 8 || type == 9; }

template<class Parent>
std::optional<Record> ancestor(Record target, unsigned depth, const Parent& parent) {
    for (; depth; --depth) {
        const auto owner = parent(target);
        if (!owner) return {};
        target = *owner;
    }
    return target;
}

struct TargetPath {
    PcbDimensionTarget mode;
    std::optional<Record> object, member;
    bool vertex = false;
};

template<class Parent, class Kind>
std::optional<TargetPath> attachment_path(const Record& target, const Parent& parent, const Kind& kind) {
    const auto type = target.type();
    if (type == "PcbPad") return TargetPath{pad, ancestor(target, 3, parent), target};
    if (type == "Hole") return TargetPath{hole, ancestor(target, 3, parent), target};
    if (type == "PcbPatternDrawing") return TargetPath{footprint_drawing, ancestor(target, 3, parent), target};
    if (type == "PcbTracePoint") {
        const auto owner = ancestor(target, 2, parent), net = ancestor(target, 4, parent);
        if (owner && owner->type() == "PcbTrace" && net && net->type() == "PcbNet")
            return TargetPath{trace, net, owner, true};
    }
    if (type == "PcbBoardDrawing") return TargetPath{drawing, target, {}};
    if (type == "PcbOutlinePoint") return TargetPath{board_outline, {}, {}, true};
    if (type == "PcbComponent") return TargetPath{component, target, {}};
    if (type == "Point" && kind(target) == "pt") {
        const auto points = parent(target), owner = ancestor(target, 2, parent);
        if (!points || !owner) return {};
        const auto collection = kind(*points);
        if (collection == "PadPoints_New" && owner->type() == "PcbPad")
            return TargetPath{pad, ancestor(*owner, 3, parent), owner, true};
        if (collection == "Points_New" && owner->type() == "PcbPatternDrawing")
            return TargetPath{footprint_drawing, ancestor(*owner, 3, parent), owner, true};
        if (collection == "Points" && owner->type() == "PcbBoardDrawing")
            return TargetPath{drawing, owner, {}, true};
        if (collection == "Points" && owner->type() == "PcbCopperPour")
            return TargetPath{pour, owner, {}, true};
    }
    return {};
}

std::optional<std::int64_t> selector(const UnresolvedReference& unresolved, std::string_view field) {
    for (const auto& value : unresolved.selector) if (value.name == field) {
        if (const auto* number = std::get_if<std::int64_t>(&value.value)) return *number;
        throw ReferenceError("board dimension selectors must be integers");
    }
    return {};
}

bool enabled(const ValidationView& view, const Record& record) {
    return !view.has(record, "Enabled") || view.boolean(record, "Enabled");
}

bool valid_vertex_drawing(const ValidationView& view, const Record& record, bool board) {
    return board ? enabled(view, record) && drawing_vertex(view.integer(record, "Type"))
                 : footprint_vertex(view.integer(record, "Type"));
}

void validate_attachment(const ValidationView& view, const Record& dimension, const Side& side) {
    const auto selected = view.get(dimension, side.attachment);
    const auto scope = view.target(dimension, side.container);
    const auto anchor = view.get(dimension, side.anchor);
    const auto* fixed = std::get_if<std::int64_t>(&anchor);
    const auto parent = [&](const Record& record) { return view.parent(record); };
    const auto board = ancestor(dimension, 2, parent);
    if (std::holds_alternative<Null>(selected)) {
        if (scope || fixed) throw ReferenceError("an unattached board dimension has no target anchor");
        if (view.has(dimension, side.panel_anchor) && (!board || board->type() != "Board"))
            throw ReferenceError("panel anchor requires a board dimension");
        return;
    }
    if (view.has(dimension, side.panel_anchor) || !board || board->type() != "Board" || !enabled(view, dimension))
        throw ReferenceError("board dimension requires one enabled attachment");
    if (const auto* unavailable = std::get_if<UnresolvedReference>(&selected)) {
        const auto mode = selector(*unavailable, "Connected");
        if (!mode || *mode < 0 || *mode == std::int64_t(panel) || fixed || !selector(*unavailable, "Point"))
            throw ReferenceError("invalid unavailable board dimension selector");
        if (!scope) {
            if (!selector(*unavailable, "Object") || !selector(*unavailable, "SubObject"))
                throw ReferenceError("unavailable board dimension requires its object and member selectors");
        } else {
            const bool board_drawing = *mode == std::int64_t(drawing) && scope->type() == "PcbBoardDrawing";
            const bool local_drawing = *mode == std::int64_t(footprint_drawing) && scope->type() == "PcbPatternDrawing";
            const auto owner = local_drawing ? ancestor(*scope, 3, parent) : std::nullopt;
            if ((!board_drawing && !local_drawing) || !valid_vertex_drawing(view, *scope, board_drawing)
                || (local_drawing && (!owner || owner->type() != "PcbComponent" || !enabled(view, *owner)))
                || selector(*unavailable, "Object") || selector(*unavailable, "SubObject"))
                throw ReferenceError("unavailable vertex requires a compatible drawing identity");
            const auto index = *selector(*unavailable, "Point");
            if (index >= 0)
                for (const auto& points : view.children(*scope, board_drawing ? "Points" : "Points_New"))
                    if (static_cast<std::uint64_t>(index) < view.children(points, "pt").size())
                        throw ReferenceError("resolve or clear an unavailable vertex before changing its scope");
        }
        return;
    }

    const auto& target = std::get<Record>(selected);
    const auto path = attachment_path(target, parent, [&](const Record& record) { return view.kind(record); });
    if (scope || !path || path->vertex == bool(fixed))
        throw ReferenceError("board dimension requires a compatible target and anchor");
    if (path->object && !enabled(view, *path->object))
        throw ReferenceError("dimension cannot attach to a disabled board object");
    switch (path->mode) {
    case pad:
        if (!path->object || (path->vertex && view.integer(*path->member, "PadShape_New") != 3)
            || (fixed && *fixed >= 10)) throw ReferenceError("invalid board pad dimension anchor");
        break;
    case hole:
        if (!path->object || !enabled(view, *path->member)) throw ReferenceError("invalid board hole dimension anchor");
        break;
    case footprint_drawing: case drawing: {
        const auto& shape = path->mode == drawing ? *path->object : *path->member;
        const auto kind = view.integer(shape, "Type");
        if (!path->object || (path->mode == footprint_drawing && kind <= 0)
            || path->vertex != (path->mode == drawing ? drawing_vertex(kind) : footprint_vertex(kind)))
            throw ReferenceError("dimension drawing target must match the drawing's vertex mode");
        break;
    }
    case trace:
        if (view.integer(dimension, "Type") == radius_dimension) {
            const auto points = view.children(*parent(target), "Point");
            if (points.size() < 3 || points.front() == target || points.back() == target)
                throw ReferenceError("trace radius dimension requires an interior point");
        }
        break;
    case board_outline:
        if (!enabled(view, *board)) throw ReferenceError("outline dimension requires an enabled board");
        break;
    default:
        break;
    }
}

Value board_dimension_selector(const Record& dimension, const ComputedField& field) {
    const auto& side = field.source == sides[0].attachment ? sides[0] : sides[1];
    if (dimension.has(side.panel_anchor)) {
        if (field.property == "Connected") return std::int64_t(panel);
        return dimension.member(side.panel_anchor, field.property);
    }
    const auto selected = dimension.get(side.attachment);
    if (std::holds_alternative<Null>(selected))
        return std::int64_t{field.property == "Connected" ? -1 : 0};
    const auto parent = [](const Record& record) { return record.parent(); };
    if (const auto* unavailable = std::get_if<UnresolvedReference>(&selected)) {
        if (const auto scope = dimension.target(side.container)) {
            if (field.property == "Object") {
                if (scope->type() == "PcbBoardDrawing") return static_cast<std::int64_t>(scope->ordinal());
                return static_cast<std::int64_t>(ancestor(*scope, 3, parent)->ordinal());
            }
            if (field.property == "SubObject" && scope->type() == "PcbPatternDrawing")
                return static_cast<std::int64_t>(scope->ordinal());
        }
        return selector(*unavailable, field.property).value_or(0);
    }
    const auto& target = std::get<Record>(selected);
    const auto path = attachment_path(target, parent, [](const Record& record) { return record.kind(); });
    if (!path) throw ReferenceError("unrecognized board dimension target");
    if (field.property == "Connected") return std::int64_t(path->mode);
    if (field.property == "Object") return path->object ? static_cast<std::int64_t>(path->object->ordinal()) : 0;
    if (field.property == "SubObject")
        return path->member ? static_cast<std::int64_t>(path->member->ordinal()) + (path->mode == pad ? 1 : 0) : 0;
    return path->vertex ? Value{static_cast<std::int64_t>(target.ordinal()) + (path->mode == pad ? 10 : 0)}
                        : dimension.get(side.anchor);
}

LocalAttachment drawing_attachment(LibraryImport& rows, std::optional<Node> target, std::int64_t index, bool board) {
    if (!target) return {};
    const auto kind = rows.integer(board ? "PcbBoardDrawing" : "PcbPatternDrawing", *target, "Type");
    if (board ? drawing_vertex(kind) : footprint_vertex(kind))
        return {pcb_owned_row(rows, *target, board ? "Points" : "Points_New", "pt", index), target, true};
    return {*target, {}, false};
}

void bind_resolved(LibraryImport& rows, Node source, const Side& side, std::string_view type,
        const LocalAttachment& hit, std::int64_t point) {
    rows.resolve(source, side.attachment, *hit.target);
    if (!hit.vertex) rows.update(type, source, {{side.anchor, point}});
}
} // namespace

std::int64_t pcb_dimension_stream_member(const Record& dimension, std::string_view side, std::int64_t mode) {
    const std::string suffix(side);
    const auto current = dimension.integer("SubObject" + suffix);
    if (mode == std::int64_t(footprint_drawing) || mode == std::int64_t(hole)) {
        if (std::holds_alternative<Record>(dimension.get("Attachment" + suffix)) ||
            (mode == std::int64_t(footprint_drawing) && dimension.target("AttachmentContainer" + suffix))) return current + 1;
    }
    return current;
}

void declare_board_dimension_attachments(RecordDefinition& row) {
    row.validate = [](const ValidationView& view, const Record& dimension) {
        for (const auto& side : sides) validate_attachment(view, dimension, side);
    };
    constexpr std::array<ReferenceValidation, 2> validators{
        +[](const ValidationView& view, const Record& source, const Record&) { validate_attachment(view, source, sides[0]); },
        +[](const ValidationView& view, const Record& source, const Record&) { validate_attachment(view, source, sides[1]); }};
    for (std::size_t i = 0; i < sides.size(); ++i) {
        const auto& side = sides[i];
        row.fields.push_back({side.anchor, FieldKind::integer, true, true, {}, {}, {}, {}, Value{Null{}}});
        FieldDefinition panel_anchor{side.panel_anchor, FieldKind::tuple};
        for (const auto* name : {"Object", "SubObject", "Point"})
            panel_anchor.members.push_back({name, FieldKind::integer, true});
        row.fields.push_back(std::move(panel_anchor));
        row.references.push_back({side.attachment,
            {"PcbPad", "PcbPatternDrawing", "Hole", "PcbTracePoint", "Point", "PcbBoardDrawing",
             "PcbOutlinePoint", "PcbComponent"}, "Board", false, {}, validators[i]});
        row.references.push_back({side.container, {"PcbBoardDrawing", "PcbPatternDrawing"}, "Board", false, {}, validators[i]});
        for (const auto* name : {"Connected", "Object", "SubObject", "Point"})
            row.computed.push_back({name + std::to_string(i + 1), Calculation::function, side.attachment,
                name, 0, Null{}, board_dimension_selector});
    }
}

void validate_radius_trace_boundary(const ValidationView& view, const Record& points) {
    const auto children = view.children(points, "Point");
    if (children.empty()) return;
    for (const auto* edge : {&children.front(), &children.back()})
        for (const auto& use : view.incoming(*edge))
            if (use.source.type() == "PcbDimension" && view.integer(use.source, "Type") == radius_dimension)
                throw ReferenceError("trace edit exposes a radius dimension at the path boundary");
}

void validate_dimension_vertex_collection(const ValidationView& view, const Record& points) {
    const auto owner = view.parent(points);
    if (!owner || (owner->type() != "PcbBoardDrawing" && owner->type() != "PcbPatternDrawing")) return;
    for (const auto& use : view.incoming(*owner)) if (use.source.type() == "PcbDimension")
        for (const auto& side : sides)
            if (use.name == side.container) validate_attachment(view, use.source, side);
}

bool PcbDimensionImport::bind(LibraryImport& rows, Node board, Node dimension,
        const std::array<LibraryEndpoint, 2>& ends, const PcbDimensionLookup& lookup) {
    constexpr auto type = "PcbDimension";
    const bool radius = rows.integer(type, dimension, "Type") == radius_dimension;
    for (std::size_t i = 0; i < sides.size(); ++i) {
        const auto& side = sides[i];
        const auto& end = ends[i];
        if (end.mode < 0) continue;
        const auto mode = static_cast<PcbDimensionTarget>(end.mode);
        if (mode == panel) {
            rows.update(type, dimension, {{side.panel_anchor, Tuple{end.object, end.subobject, end.point}}});
            continue;
        }
        LocalAttachment found;
        const auto owner = mode == board_outline ? std::optional{board} : lookup(mode, end.object, end.subobject);
        if (owner) switch (mode) {
        case pad:
            if (end.point < 10) found.target = owner;
            else if (rows.integer("PcbPad", *owner, "PadShape_New") == 3)
                found = {pcb_owned_row(rows, *owner, "PadPoints_New", "pt", end.point - 10), {}, true};
            break;
        case footprint_drawing: case drawing:
            found = drawing_attachment(rows, owner, end.point, mode == drawing);
            break;
        case trace:
            found = {pcb_owned_row(rows, *owner, "Points", "Point", end.point, radius), {}, true};
            break;
        case board_outline:
            if (rows.assembler().has(board, rows.field("Board", "Enabled")) && !rows.boolean("Board", board, "Enabled")) break;
            [[fallthrough]];
        case pour:
            found = {pcb_owned_row(rows, *owner, "Points", "pt", end.point), {}, true};
            break;
        case component: case hole:
            found.target = owner;
            break;
        default: break;
        }
        if (found.target) bind_resolved(rows, dimension, side, type, found, end.point);
        else if (found.container || mode > panel) {
            UnresolvedReference missing{{{"Connected", end.mode}, {"Point", end.point}}};
            if (found.container) rows.resolve(dimension, side.container, *found.container);
            else {
                missing.selector.emplace_back(NamedValue{"Object", end.object});
                missing.selector.emplace_back(NamedValue{"SubObject", end.subobject});
            }
            rows.update(type, dimension, {{side.attachment, std::move(missing)}});
            ++unavailable;
        } else if (radius) {
            ++removed;
            return false;
        } else ++detached;
    }
    return true;
}

void PcbDimensionImport::report(const Diagnostics& diagnostics, std::string_view format) const {
    if (diagnostics.report && (detached || removed))
        diagnostics.report->notices.push_back({"dimension-attachment-normalization", std::string(format),
            "Detached unavailable dimension endpoints (" + std::to_string(detached) + ") and removed invalid radius dimensions ("
            + std::to_string(removed) + ").", {}, "Surviving dimensions retain their coordinates.", Severity::info,
            Operation::import_, diagnostics.file, diagnostics.label});
    if (diagnostics.report && unavailable)
        diagnostics.report->notices.push_back({"unresolved-dimension-attachment", std::string(format),
            "Retained unavailable dimension selections (" + std::to_string(unavailable) + ").", {},
            "Unavailable selections can be repaired using the current design records.", Severity::warning,
            Operation::import_, diagnostics.file, diagnostics.label});
}

bool PcbDimensionImport::bind_local(LibraryImport& rows, Node node, const std::array<LibraryEndpoint, 2>& ends,
        const LocalFootprint& objects, std::string_view type, std::string_view drawing_type) {
    const bool requires_attachment = rows.boolean(type, node, "Enabled")
        && rows.integer(type, node, "Type") == radius_dimension;
    for (std::size_t i = 0; i < sides.size(); ++i) {
        const auto& end = ends[i];
        if (end.mode < 0) continue;
        if (end.mode > 3) {
            bind_library_endpoint(rows, node, end, i == 0 ? "1" : "2", objects, type, drawing_type);
            ++unavailable;
            continue;
        }
        const auto found = resolve_library_endpoint(rows, end, objects, drawing_type);
        if (found.target) bind_resolved(rows, node, sides[i], type, found, end.point);
        else if (requires_attachment) { ++removed; return false; }
        else ++detached;
    }
    return true;
}

void DipInput::bind_footprint_dimensions(std::span<DipPlacement> placements, std::span<DipCachedDefinition> definitions,
        PcbDimensionImport& imported) {
    std::vector<Node> discard;
    const auto local = [&](auto& footprint, std::string_view type, std::string_view drawing_type) {
        if (footprint.dimensions.empty()) return;
        LocalFootprint objects;
        for (const auto& entry : footprint.pads) {
            if constexpr (std::is_same_v<std::decay_t<decltype(entry)>, std::optional<DipPadSlot>>)
                objects.pads.push_back(entry ? std::optional{entry->pad} : std::nullopt);
            else objects.pads.push_back(entry);
        }
        for (const auto& entry : footprint.drawings) objects.shapes.push_back(entry.drawing);
        objects.holes = footprint.holes;
        // Footprint selectors number the stream positions strictly between the
        // boundary records, even if a boundary shape or hole was enabled.
        for (auto* collection : {&objects.pads, &objects.shapes, &objects.holes}) if (!collection->empty()) {
            collection->front().reset();
            collection->back().reset();
        }
        for (auto& dimension : footprint.dimensions) {
            if (!dimension.dimension) continue;
            const auto node = *dimension.dimension;
            if (!imported.bind_local(rows_, node, dimension.ends, objects, type, drawing_type)) {
                discard.push_back(node);
                dimension.dimension.reset();
            }
        }
    };
    for (auto& placed : placements) local(placed, "PcbPatternDimension", "PcbPatternDrawing");
    for (auto& cached : definitions) local(cached, "LibraryDimension", "LibraryPatternDrawing");
    rows_.assembler().erase_closed_subtrees(discard);
}

void DipInput::bind_board_dimensions(const DipPreamble& head, const DipBoardLayout& layout,
        std::span<const DipPlacement> placements, std::span<const DipNetSlot> nets, std::span<const DipPourSlot> pours,
        std::span<DipBoardDimension> board_dimensions, PcbDimensionImport& imported) {
    std::vector<Node> discard;
    if (std::ranges::any_of(board_dimensions, [](const auto& slot) { return slot.measure.dimension.has_value(); })) {
        const auto offset = input_.position();
        const DipSavedTraces traces(nets);
        std::unordered_multimap<std::int64_t, const DipPlacement*> components;
        for (const auto& placed : placements) if (placed.component) components.emplace(placed.key, &placed);
        std::unordered_map<std::int64_t, Node> drawings, copper;
        for (const auto& row : layout.drawings) if (row.drawing) drawings.emplace(row.key, *row.drawing);
        for (const auto& row : pours) if (row.pour) copper.emplace(row.key, *row.pour);
        const auto named = [](const auto& index, std::int64_t key) -> std::optional<Node> {
            const auto found = index.find(key);
            return found == index.end() ? std::nullopt : std::optional{found->second};
        };
        const PcbDimensionLookup lookup = [&](PcbDimensionTarget mode, std::int64_t object, std::int64_t member) -> std::optional<Node> {
            switch (mode) {
            case pad: case footprint_drawing: case hole: case component: {
                const auto [first, last] = components.equal_range(object);
                if (first == last) return {};
                const auto* placed = first->second;
                if (std::next(first) != last) throw wire::ReadError(offset, "ambiguous saved dimension component");
                if (mode == component) return placed->component;
                if (mode == pad) {
                    const auto* entry = dip_saved_at(placed->pads, member);
                    if (entry && *entry) return (*entry)->pad;
                } else if (mode == footprint_drawing) {
                    if (const auto* entry = dip_saved_at(placed->drawings, member);
                            entry && member > 0 && std::uint64_t(member) + 1 < placed->drawings.size()) return entry->drawing;
                } else if (const auto* entry = dip_saved_at(placed->holes, member);
                        entry && member > 0 && std::uint64_t(member) + 1 < placed->holes.size()) return *entry;
                return {};
            }
            case trace:
                if (const auto* route = traces.find(object, member)) return route->trace;
                return {};
            case pour: return named(copper, object);
            case drawing: return named(drawings, object);
            default: return {};
            }
        };
        for (auto& slot : board_dimensions) if (auto& measure = slot.measure; measure.dimension) {
            const auto node = *measure.dimension;
            if (imported.bind(rows_, head.board, node, measure.ends, lookup)) bind_board_group(node, layout.groups, slot.group);
            else {
                discard.push_back(node);
                measure.dimension.reset();
            }
        }
    }
    rows_.assembler().erase_closed_subtrees(discard);
}
} // namespace diptrace::detail
