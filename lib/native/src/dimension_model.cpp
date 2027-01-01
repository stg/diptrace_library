#include <diptrace/detail/dimension_model.hpp>

#include <array>
#include <limits>

namespace diptrace::detail {
namespace {
struct Side {
    std::string_view attachment, container, anchor;
};
constexpr Side first{"Attachment1", "AttachmentContainer1", "Anchor1"};
constexpr Side second{"Attachment2", "AttachmentContainer2", "Anchor2"};
struct Path {
    int mode;
    Record member;
    std::optional<Record> terminal;
    bool vertex;
};
std::optional<Record> owner(const ValidationView& view, Record record) {
    for (;;) {
        if (view.kind(record) == "Pattern") return record;
        const auto parent = view.parent(record);
        if (!parent) return {};
        record = *parent;
    }
}
bool in(const ValidationView& view, const Record& record, const Record& pattern, std::string_view collection) {
    const auto parent = view.parent(record);
    return parent && view.kind(*parent) == collection && view.parent(*parent) == pattern;
}
bool polygon_terminal(const ValidationView& view, const Record& record) {
    const auto type = view.get(record, "Type");
    const auto* code = std::get_if<std::int64_t>(&type);
    return code && *code == 3;
}
std::optional<Path> path(const ValidationView& view, const Record& target, const Record& pattern) {
    const auto kind = view.kind(target);
    if (kind == "Pad" && in(view, target, pattern, "Pads")) return Path{0, target, {}, false};
    if (kind == "Hole" && in(view, target, pattern, "Holes") && view.boolean(target, "Enabled")) return Path{2, target, {}, false};
    if (kind == "Shape" && in(view, target, pattern, "Shapes")) {
        const auto type = view.integer(target, "Type");
        if (type > 0 && type != 8 && type != 9) return Path{1, target, {}, false};
        return {};
    }
    const auto parent = view.parent(target);
    if (kind == "PadTerminal" && parent && view.kind(*parent) == "Pad" && in(view, *parent, pattern, "Pads"))
        return Path{3, *parent, target, false};
    if (kind != "pt" || !parent) return {};
    const auto defining = view.parent(*parent);
    if (!defining) return {};
    if (view.kind(*parent) == "Points_New" && view.kind(*defining) == "Shape" && in(view, *defining, pattern, "Shapes")) {
        const auto type = view.integer(*defining, "Type");
        if (type == 8 || type == 9) return Path{1, *defining, {}, true};
    }
    if (view.kind(*parent) == "ShapePoints" && view.kind(*defining) == "PadTerminal" && polygon_terminal(view, *defining)) {
        const auto pad = view.parent(*defining);
        if (pad && view.kind(*pad) == "Pad" && in(view, *pad, pattern, "Pads")) return Path{3, *pad, *defining, true};
    }
    return {};
}
std::int64_t integer(const Value& value) {
    if (const auto* number = std::get_if<std::int64_t>(&value)) return *number;
    throw ReferenceError("dimension selectors require integer codes");
}
std::optional<std::int64_t> selector(const UnresolvedReference& unresolved, std::string_view key) {
    for (const auto& item : unresolved.selector) if (item.name == key) return integer(item.value);
    return {};
}
std::int64_t required(const UnresolvedReference& unresolved, std::string_view key) {
    const auto value = selector(unresolved, key);
    if (!value) throw ReferenceError("dimension attachment lacks a required selector");
    return *value;
}
void no_selector(const UnresolvedReference& unresolved, std::string_view key) {
    if (selector(unresolved, key)) throw ReferenceError("resolved dimension container must not retain its old selector");
}
void validate_side(const ValidationView& view, const Record& source, const Side& side) {
    const auto value = view.get(source, side.attachment);
    const auto container = view.target(source, side.container);
    const auto anchor = view.get(source, side.anchor);
    if (std::holds_alternative<Null>(value)) {
        if (container || !std::holds_alternative<Null>(anchor)) throw ReferenceError("unattached dimension endpoint has no container or anchor");
        return;
    }
    const auto pattern = owner(view, source);
    if (!pattern || !in(view, source, *pattern, "Dimensions"))
        throw ReferenceError("dimension attachment requires a local footprint");
    if (source.type() != "LibraryDimension" && !view.boolean(source, "Enabled") &&
            (std::holds_alternative<Record>(value) || container))
        throw ReferenceError("disabled dimension cannot have a live attachment");
    if (const auto* target = std::get_if<Record>(&value)) {
        const auto selected = path(view, *target, *pattern);
        if (!selected || container) throw ReferenceError("dimension target must belong to its physical pattern and have one representation");
        if (selected->vertex) {
            if (!std::holds_alternative<Null>(anchor)) throw ReferenceError("a vertex attachment has no separate fixed anchor");
        } else {
            const auto point = integer(anchor);
            if (selected->terminal && polygon_terminal(view, *selected->terminal) && point > 0)
                throw ReferenceError("a polygon terminal vertex must select the vertex identity");
        }
        return;
    }
    const auto* unavailable = std::get_if<UnresolvedReference>(&value);
    if (!unavailable || !std::holds_alternative<Null>(anchor)) throw ReferenceError("unavailable dimension attachment owns its selectors");
    const auto mode = required(*unavailable, "Connected");
    if (mode < 0) throw ReferenceError("an unattached endpoint is null, not an unavailable selector");
    for (const auto& item : unavailable->selector)
        if (item.name != "Connected" && item.name != "Object" && item.name != "SubObject" && item.name != "Point")
            throw ReferenceError("unknown dimension attachment selector");
    (void)required(*unavailable, "Point");
    if (!container) {
        (void)required(*unavailable, "SubObject");
        if (mode == 3) (void)required(*unavailable, "Object");
    } else {
        const auto kind = view.kind(*container);
        no_selector(*unavailable, "Object");
        if (kind == "Shape" && mode == 1 && in(view, *container, *pattern, "Shapes") &&
                (view.integer(*container, "Type") == 8 || view.integer(*container, "Type") == 9)) {
            no_selector(*unavailable, "SubObject");
        } else if (kind == "Pad" && mode == 3 && in(view, *container, *pattern, "Pads")) {
            (void)required(*unavailable, "SubObject");
        } else if (kind == "PadTerminal" && mode == 3 && polygon_terminal(view, *container)) {
            const auto selected = path(view, *container, *pattern);
            if (!selected || required(*unavailable, "Point") <= 0) throw ReferenceError("unavailable terminal vertex requires its local polygon container");
            no_selector(*unavailable, "SubObject");
        } else throw ReferenceError("unavailable dimension child requires its known local container");
    }
    // Missing selections are scoped facts. Moving their source to another
    // footprint must not reinterpret them in a different local namespace.
    auto actual = source;
    std::optional<Record> previous;
    for (;;) {
        if (actual.kind() == "Pattern") { previous = actual; break; }
        const auto parent = actual.parent();
        if (!parent) break;
        actual = *parent;
    }
    if (previous && previous != pattern) throw ReferenceError("resolve or clear an unavailable endpoint before changing its pattern");
}
void validate_attachment(const ValidationView& view, const Record& source, const Record& target, const Side& side, bool container) {
    if (view.target(source, container ? side.container : side.attachment) != target)
        throw ReferenceError("dimension validator requires the complete proposed attachment");
    validate_side(view, source, side);
}
std::int64_t index(const Record& record, std::int64_t offset) {
    const auto position = record.ordinal();
    if (position > static_cast<std::size_t>(std::numeric_limits<std::int64_t>::max()) ||
            (offset > 0 && position > static_cast<std::size_t>(std::numeric_limits<std::int64_t>::max() - offset)))
        throw std::overflow_error("dimension position exceeds integer range");
    return static_cast<std::int64_t>(position) + offset;
}
}
void validate_dimension(const ValidationView& view, const Record& source) { validate_side(view, source, first); validate_side(view, source, second); }
void validate_dimension_attachment_1(const ValidationView& view, const Record& source, const Record& target) { validate_attachment(view, source, target, first, false); }
void validate_dimension_attachment_2(const ValidationView& view, const Record& source, const Record& target) { validate_attachment(view, source, target, second, false); }
void validate_dimension_container_1(const ValidationView& view, const Record& source, const Record& target) { validate_attachment(view, source, target, first, true); }
void validate_dimension_container_2(const ValidationView& view, const Record& source, const Record& target) { validate_attachment(view, source, target, second, true); }

void declare_dimension_endpoints(RecordDefinition& row, std::string_view pad_type,
        std::string_view hole_type, std::string_view drawing_type, std::int64_t position_offset,
        std::string_view pattern_type) {
    row.validate = validate_dimension;
    row.reference_inputs = {"Enabled", "Anchor1", "Anchor2"};
    const std::string pad(pad_type), hole(hole_type), drawing(drawing_type);
    const std::array<ReferenceValidation, 2> attachments{validate_dimension_attachment_1, validate_dimension_attachment_2};
    const std::array<ReferenceValidation, 2> containers{validate_dimension_container_1, validate_dimension_container_2};
    for (std::size_t i = 0; i != attachments.size(); ++i) {
        const auto suffix = std::to_string(i + 1);
        const auto attachment = "Attachment" + suffix;
        row.fields.push_back({"Anchor" + suffix, FieldKind::integer, true, true, {}, {}, {}, {}, Value{Null{}},
            {}, {}, UnitCondition::always, "Fixed anchor on a physical attachment. Vertices have their own identity."});
        row.references.push_back({attachment, {pad, hole, drawing, "PadTerminal", "Point"},
            std::string(pattern_type), false, {}, attachments[i]});
        row.references.push_back({"AttachmentContainer" + suffix, {pad, drawing, "PadTerminal"},
            std::string(pattern_type), false, {}, containers[i]});
        for (const auto property : {"Connected", "Object", "SubObject", "Point"})
            row.computed.push_back({property + suffix, Calculation::function, attachment,
                property, position_offset, Null{}, dimension_selection});
    }
}

Value dimension_selection(const Record& source, const ComputedField& field) {
    const auto& side = field.source == first.attachment ? first : second;
    if (field.source != side.attachment) throw std::invalid_argument("dimension projection requires an endpoint reference");
    if (field.property != "Connected" && field.property != "Object" && field.property != "SubObject" && field.property != "Point")
        throw std::invalid_argument("unknown dimension projection");
    const auto selected = source.get(side.attachment);
    if (std::holds_alternative<Null>(selected)) return std::int64_t{field.property == "Connected" ? -1 : 0};
    if (const auto* unavailable = std::get_if<UnresolvedReference>(&selected)) {
        if (const auto container = source.target(side.container)) {
            const auto kind = container->kind();
            if (field.property == "Object") {
                if (kind == "Pad") return index(*container, field.offset);
                if (kind == "PadTerminal") return index(*container->parent(), field.offset);
                return std::int64_t{0};
            }
            if (field.property == "SubObject") {
                if (kind == "Shape") return index(*container, field.offset);
                if (kind == "PadTerminal") return index(*container, 0);
            }
        }
        return selector(*unavailable, field.property).value_or(0);
    }
    const auto& target = std::get<Record>(selected);
    const auto kind = target.kind();
    int mode;
    auto member = target;
    std::optional<Record> terminal;
    const bool vertex = kind == "pt";
    if (kind == "Pad") mode = 0;
    else if (kind == "Hole") mode = 2;
    else if (kind == "Shape") mode = 1;
    else if (kind == "PadTerminal") { mode = 3; terminal = target; member = *target.parent(); }
    else if (vertex) {
        const auto points = *target.parent();
        if (points.kind() == "Points_New") { mode = 1; member = *points.parent(); }
        else { mode = 3; terminal = points.parent(); member = *terminal->parent(); }
    } else throw ReferenceError("invalid dimension attachment kind");
    if (field.property == "Connected") return std::int64_t{mode};
    if (field.property == "Object") return mode == 3 ? index(member, field.offset) : std::int64_t{0};
    if (field.property == "SubObject") return terminal ? index(*terminal, 0) : index(member, field.offset);
    return vertex ? index(target, terminal ? 1 : 0) : source.get(side.anchor);
}
} // namespace diptrace::detail
