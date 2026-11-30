#include "xml_footprint_output.hpp"
#include "xml_catalog_output.hpp"
#include "schematic_footprint_projection.hpp"
#include "schematic_output_records.hpp"

#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <random>
#include <unordered_map>

namespace diptrace::detail {
namespace {
#include "generated/physical_xml_vocabulary.inc"
std::string pad_shape(std::int64_t value, bool terminal) {
    if (value == (terminal ? -1 : 5)) return {};
    for (const auto& [code, name] : pad_shapes) if (code == value && !(terminal && code == 20)) return std::string(name);
    return std::to_string(value);
}
bool individual(const Record& value) { return value.type() == "LibraryPad" || value.type() == "Pad" || value.type() == "PcbPad"; }
auto children_if(const Record& source, std::string_view section, std::string_view kind = {}) {
    if (!source.child_count(section)) return std::vector<Record>{};
    const auto child = source.child(section);
    return kind.empty() ? child.children() : child.children(kind);
}
std::array<double, 13> style_reals(const Record& value, const SchematicPadProjection* view) {
    return {view ? view->width : value.number(individual(value) ? "PadWidth_New" : "PadWidth"),
        view ? view->height : value.number(individual(value) ? "PadHeight_New" : "PadHeight"),
        value.number("PadHole"), value.number("PadHoleH"), value.number("PadShape_X"), value.number("PadShape_Y"),
        view ? view->corner : value.number("PadCorner"),
        value.number("PadMask_Percent"), value.number("PadMask_EdgeGap"), value.number("PadMask_SegmentGap"), value.number("PadMask_SegmentSide"),
        value.number("CustomSwell_New"), value.number("CustomShrink_New")};
}
std::array<std::int64_t, 8> style_integers(const Record& value) {
    return {value.integer(individual(value) ? "PadShape_New" : "PadShape"), value.integer("PadHoleType"),
        value.integer(individual(value) ? "DisableTopMask" : "TopMask_State"), value.integer(individual(value) ? "DisableBottomMask" : "BotMask_State"),
        value.integer(individual(value) ? "DisableTopPaste" : "TopPaste_State"), value.integer(individual(value) ? "DisableBottomPaste" : "BotPaste_State"),
        value.boolean("SurfacePad") ? 1 : 0, detail::optional_boolean(value, "Sided", false) ? 1 : 0};
}
void mix(std::size_t& hash, std::size_t value) { hash ^= value + 0x9e3779b9u + (hash << 6) + (hash >> 2); }
template<class Visit> void point_values(const Record& owner, std::string_view kind, Visit visit) {
    if (!owner.child_count(kind)) return;
    for (const auto& row : owner.child(kind).children("pt")) { visit(row.number("X")); visit(row.number("Y")); }
}
constexpr std::string_view terminal_reals[]{"X", "Y", "Angle", "ShapeWidth", "ShapeHeight", "ShapeCorner"};
constexpr std::string_view segment_reals[]{"X1", "Y1", "X2", "Y2"};
template<class Real, class Integer> void style_values(const Record& owner, const SchematicPadProjection* view, Real real, Integer integer) {
    for (const auto value : style_reals(owner, view)) real(value);
    for (const auto value : style_integers(owner)) integer(value);
    if (view) for (const auto p : view->points) { real(p.x); real(p.y); }
    else point_values(owner, individual(owner) ? "PadPoints_New" : "PadPoints", real);
    integer(static_cast<std::int64_t>(owner.child_count("PadTerminal")));
    for (const auto& terminal : owner.children("PadTerminal")) {
        integer(terminal.integer("Type")); for (const auto name : terminal_reals) real(terminal.number(name));
        integer(terminal.child_count("ShapePoints") ? static_cast<std::int64_t>(terminal.child("ShapePoints").child_count("pt")) : 0);
        point_values(terminal, "ShapePoints", real);
    }
    for (const auto name : {"PadMask_TopSegments", "PadMask_BotSegments"}) {
        const auto list = children_if(owner, name, "pt");
        integer(static_cast<std::int64_t>(list.size()));
        for (const auto& segment : list) for (const auto coordinate : segment_reals) real(segment.number(coordinate));
    }
}
bool same_rows(const Record& a, std::string_view ak, const Record& b, std::string_view bk, std::span<const std::string_view> fields) {
    const auto aa = a.child_count(ak) ? a.child(ak).children("pt") : std::vector<Record>{};
    const auto bb = b.child_count(bk) ? b.child(bk).children("pt") : std::vector<Record>{};
    if (aa.size() != bb.size()) return false;
    for (std::size_t i = 0; i < aa.size(); ++i) for (const auto field : fields) if (aa[i].number(field) != bb[i].number(field)) return false;
    return true;
}
bool same_style(const Record& a, const SchematicPadProjection* av, const Record& b, const SchematicPadProjection* bv,
        bool ignore_side = false) {
    if (style_reals(a, av) != style_reals(b, bv)) return false;
    const auto ai = style_integers(a), bi = style_integers(b);
    if (!std::ranges::equal(std::span{ai}.first(ignore_side ? ai.size() - 1 : ai.size()),
                           std::span{bi}.first(ignore_side ? bi.size() - 1 : bi.size()))) return false;
    constexpr std::string_view xy[]{"X", "Y"};
    const auto ak = individual(a) ? "PadPoints_New" : "PadPoints", bk = individual(b) ? "PadPoints_New" : "PadPoints";
    if (av && bv) { if (av->points != bv->points) return false; }
    else if (av) { if (av->points != schematic_points(b, bk)) return false; }
    else if (bv) { if (schematic_points(a, ak) != bv->points) return false; }
    else if (!same_rows(a, ak, b, bk, xy)) return false;
    const auto aa = a.children("PadTerminal"), bb = b.children("PadTerminal");
    if (aa.size() != bb.size()) return false;
    for (std::size_t i = 0; i < aa.size(); ++i) {
        if (aa[i].integer("Type") != bb[i].integer("Type")) return false;
        for (const auto field : terminal_reals) if (aa[i].number(field) != bb[i].number(field)) return false;
        if (!same_rows(aa[i], "ShapePoints", bb[i], "ShapePoints", xy)) return false;
    }
    for (const auto name : {"PadMask_TopSegments", "PadMask_BotSegments"}) if (!same_rows(a, name, b, name, segment_reals)) return false;
    return true;
}

bool schematic_emits(const Record& row, std::size_t count) {
    if (row.kind() == "Dimension") return row.boolean("Enabled");
    if (row.ordinal() == 0 || row.ordinal() + 1 == count) return false;
    if (row.kind() == "Shape") return row.integer("Type") > 0;
    if (row.kind() == "Hole") return row.boolean("Enabled");
    // Placed pad slots use the active ordinal marker. Cached pads can also
    // carry an authored positive code without being an inactive slot.
    const auto owner = row.parent()->parent()->parent();
    const auto number = row.get("Number_New");
    const auto* index = std::get_if<std::int64_t>(&number);
    return !index || (owner && owner->type() == "Part" ? row.follows_ordinal("Number_New") : *index >= 0);
}

bool generated_pcb_marking(const Record& record) {
    return record.kind() == "Shape" && record.integer("Type") == 7 && optional_boolean(record, "MarkingGenerated", false);
}
} // namespace

class XmlFootprintOutput::Styles {
    std::unordered_map<std::size_t, std::vector<std::size_t>> candidates_;
    std::unordered_set<std::string> declared_names_;
public:
    struct Style {
        Record source;
        std::unique_ptr<SchematicPadProjection> projection;
        bool reflect;
    };
    std::vector<Style> sources;
    std::vector<Record> declared;

    void include_named(const Record& source) {
        if (!declared_names_.insert(unicode::to_utf8(source.text("Name"))).second)
            throw ReferenceError("duplicate XML pad style name at " + source.path());
        declared.push_back(source);
    }

    std::string generated_name(std::string key) const {
        while (declared_names_.contains(key)) key += '_';
        return key;
    }

    std::size_t include(const Record& source, std::optional<std::size_t> excluded = {},
            const SchematicPadProjection* projection = nullptr, bool reflect = false) {
        std::size_t hash = 0;
        style_values(source, projection, [&](double value) { mix(hash, std::hash<double>{}(value)); },
            [&](std::int64_t value) { mix(hash, std::hash<std::int64_t>{}(value)); });
        auto& candidates = candidates_[hash];
        for (const auto id : candidates) if (id != excluded && sources[id].reflect == reflect &&
            same_style(source, projection, sources[id].source, sources[id].projection.get())) return id;
        const auto id = sources.size();
        sources.push_back({source, projection ? std::make_unique<SchematicPadProjection>(*projection) : nullptr, reflect});
        candidates.push_back(id);
        return id;
    }
};

std::string xml_label(std::int64_t value, std::span<const std::string_view> names, std::string_view negative) {
    if (value < 0 && !negative.empty()) return std::string(negative);
    return value >= 0 && static_cast<std::uint64_t>(value) < names.size()
        ? std::string(names[static_cast<std::size_t>(value)]) : std::to_string(value);
}

double reflected_footprint_angle(double value) {
    constexpr auto turn = 2. * std::numbers::pi;
    const auto angle = std::fmod(-value, turn);
    return angle < 0. ? angle + turn : angle;
}

std::optional<std::int64_t> xml_missing_key(const Value& value) {
    if (const auto* missing = std::get_if<UnresolvedReference>(&value))
        for (const auto& item : missing->selector)
            if (item.name == "Index") return std::get<std::int64_t>(item.value);
    return {};
}

std::vector<std::int64_t> xml_keys(std::size_t count, std::int64_t first, const std::unordered_set<std::int64_t>& reserved) {
    std::vector<std::int64_t> result;
    result.reserve(count);
    while (result.size() < count) {
        while (reserved.contains(first)) ++first;
        result.push_back(first++);
    }
    return result;
}

std::int64_t xml_selection(const Record& owner, std::string_view role, std::span<const std::int64_t> keys) {
    const auto value = owner.get(role);
    if (const auto* target = std::get_if<Record>(&value)) {
        if (target->ordinal() >= keys.size()) throw std::logic_error("XML selection has no key in its owning scope");
        return keys[target->ordinal()];
    }
    return xml_missing_key(value).value_or(-1);
}

XmlFootprintKeys::XmlFootprintKeys(const Record& pattern, std::unordered_set<std::int64_t> reserved_pads,
        XmlFootprintScope scope, std::span<const std::size_t> pin_pads)
    : schematic_(scope == XmlFootprintScope::schematic) {
    const bool schematic = schematic_, pcb_placed = scope == XmlFootprintScope::pcb_placement;
    std::array<std::unordered_set<std::int64_t>, 4> reserved{std::move(reserved_pads), {}, {}, {}};
    if (schematic && pattern.child_count("InternalConnections"))
        for (const auto& connection : pattern.child("InternalConnections").children("IntCon"))
            for (const auto role : {"Pad1", "Pad2"})
                if (const auto key = xml_missing_key(connection.get(role)); key && *key >= 0) reserved.front().insert(*key);
    std::map<std::int64_t, std::size_t> membership;
    for (const auto collection : {"Pads", "Shapes", "Holes", "Dimensions"}) {
        const auto members = children_if(pattern, collection);
        for (const auto& owner : members) {
            if (schematic && !schematic_emits(owner, members.size())) continue;
            if (pcb_placed) {
                if (generated_pcb_marking(owner)) continue;
                if (const auto group = optional_integer(owner, "Group", -1); group >= 0) ++membership[group];
            } else if (const auto key = xml_missing_key(owner.get(schematic ? "GroupRef" : "Group")); key && *key >= 0)
                reserved[3].insert(*key);
            if (owner.kind() == "Shape")
                if (const auto key = xml_missing_key(owner.get("Pad")); key && *key >= 0)
                    reserved[0].insert(*key);
            if (owner.kind() == "Dimension") for (const auto side : {"1", "2"}) {
                const auto value = owner.get("Attachment" + std::string(side));
                if (!std::holds_alternative<UnresolvedReference>(value)) continue;
                const auto mode = owner.integer("Connected" + std::string(side));
                const auto member = owner.integer("SubObject" + std::string(side));
                const auto container = owner.target("AttachmentContainer" + std::string(side));
                if (mode >= 0 && mode <= 2 && member >= 0 && !(mode == 1 && container))
                    reserved[static_cast<std::size_t>(mode)].insert(member);
            }
        }
    }
    // Consecutive destination keys depend on the ordering of active values,
    // even when the edited placement uses sparse group numbers.
    for (const auto& [number, count] : membership) {
        placement_groups_changed_ |= count < 2 || number != static_cast<std::int64_t>(placement_groups_.size());
        if (count >= 2) placement_groups_.push_back(number);
    }
    std::size_t mode = 0;
    for (const auto name : {"Pads", "Shapes", "Holes"}) {
        const auto entries = children_if(pattern, name);
        if (scope == XmlFootprintScope::library) {
            objects[mode] = xml_keys(entries.size(), 1, reserved[mode]);
            ++mode;
            continue;
        }
        auto& result = objects[mode];
        auto& used = reserved[mode];
        result.assign(entries.size(), -1);
        std::int64_t next = 1;
        const auto free_key = [&] {
            while (used.contains(next)) ++next;
            return next++;
        };
        if (mode == 0) {
            for (const auto& pad : entries) {
                if ((schematic && !schematic_emits(pad, entries.size())) || !pad.has("Id")) continue;
                const auto id = pad.integer("Id");
                if (id < 0 || !used.insert(id).second)
                    throw ReferenceError("XML pad key is negative, duplicate or required by an unavailable selection at " + pad.path());
                result[pad.ordinal()] = id;
            }
            for (const auto ordinal : pin_pads) {
                if (ordinal == 0 || ordinal >= entries.size() || ordinal + 1 == entries.size()
                        || schematic_emits(entries[ordinal], entries.size())
                        || omitted_pad(ordinal)) continue;
                auto id = optional_integer(entries[ordinal], "Id", -1);
                if (id < 0 || used.contains(id)) id = free_key();
                used.insert(id);
                omitted_pads_.emplace_back(ordinal, id);
            }
        }
        for (const auto& entry : entries) {
            if (schematic && !schematic_emits(entry, entries.size())) continue;
            if (pcb_placed && generated_pcb_marking(entry))
                continue;
            if (result[entry.ordinal()] < 0) result[entry.ordinal()] = free_key();
        }
        ++mode;
    }
    if (pattern.child_count("Pattern_Groups"))
        groups = xml_keys(pattern.child("Pattern_Groups").child_count(), 0, reserved[3]);
}

std::int64_t XmlFootprintKeys::placement_group(const Record& member) const {
    if (placement_groups_.empty()) return -1;
    const auto number = optional_integer(member, "Group", -1);
    const auto found = std::ranges::lower_bound(placement_groups_, number);
    return found != placement_groups_.end() && *found == number ? found - placement_groups_.begin() : -1;
}

std::optional<std::int64_t> XmlFootprintKeys::omitted_pad(std::size_t ordinal) const {
    const auto found = std::ranges::find(omitted_pads_, ordinal, &std::pair<std::size_t, std::int64_t>::first);
    return found == omitted_pads_.end() ? std::nullopt : std::optional{found->second};
}
std::array<std::int64_t, 4> XmlFootprintKeys::endpoint(const Record& owner, std::string_view side) const {
    const auto mode = owner.integer("Connected" + std::string(side));
    if (mode < 0) return {-1, -1, -1, -1};
    if (mode > 3) throw std::invalid_argument("dimension mode has no standalone XML mapping");
    std::array<std::int64_t, 4> result{mode, owner.integer("Object" + std::string(side)), owner.integer("SubObject" + std::string(side)), owner.integer("Point" + std::string(side))};
    const auto source = owner.get("Attachment" + std::string(side));
    const auto container = owner.target("AttachmentContainer" + std::string(side));
    const auto missing = std::holds_alternative<UnresolvedReference>(source) && !(mode == 1 && container);
    if (mode <= 2 && result[2] >= 1 && !missing) {
        result[2] = objects[static_cast<std::size_t>(mode)].at(static_cast<std::size_t>(result[2] - (schematic_ ? 0 : 1)));
        if (result[2] < 0) throw ReferenceError("DCHXML dimension targets a footprint record omitted by export at " + owner.path());
    }
    if (schematic_ && mode == 3 && result[1] >= 1) {
        const auto& pads = objects.front();
        const auto index = static_cast<std::size_t>(result[1]);
        if (index >= pads.size() || pads[index] < 0)
            throw ReferenceError("DCHXML dimension terminal belongs to an omitted pad at " + owner.path());
        result[1] = 1 + std::count_if(pads.begin(), pads.begin() + index, [](auto key) { return key >= 0; });
    }
    return result;
}

void XmlFootprintOutput::scalar(std::string_view name, const Value& value) {
    if (const auto* flag = std::get_if<bool>(&value)) out.attribute(name, *flag);
    else if (const auto* code = std::get_if<std::int64_t>(&value)) out.attribute(name, *code);
    else if (const auto* number = std::get_if<double>(&value)) out.attribute(name, *number);
    else if (const auto* text = std::get_if<std::u16string>(&value)) out.attribute(name, *text);
    else throw std::invalid_argument("XML scalar has no declared representation");
}
void XmlFootprintOutput::attr(const Record& source, std::string_view name, std::string_view own) { scalar(name, source.get(own.empty() ? name : own)); }
void XmlFootprintOutput::field(std::string_view name, std::u16string_view value) { out.begin(name); out.text(value); out.end(); }
void XmlFootprintOutput::field(const Record& source, std::string_view name, std::string_view own) {
    const auto key = own.empty() ? name : own; field(name, source.has(key) ? source.text(key) : std::u16string{});
}
void XmlFootprintOutput::point(geometry::Point point, std::string_view x, std::string_view y) {
    const auto p = scale.xml_point(point); out.attribute(x, p.x); out.attribute(y, p.y);
}
geometry::Point XmlFootprintOutput::footprint_point(double x, double y) const {
    return {(reflect_ ? -x : x) - frame.center.x, y - frame.center.y};
}
void XmlFootprintOutput::rows(const Record& owner, std::string_view collection, bool reflect) {
    if (!owner.child_count(collection) || !owner.child(collection).child_count()) return;
    out.begin("Points"); for (const auto& row : owner.child(collection).children("pt")) { out.begin(schematic_version_ >= 47 ? "Point" : "Item"); point({(reflect ? -1. : 1.) * row.number("X"), row.number("Y")}); out.end(); } out.end();
}
void XmlFootprintOutput::stack(const Record& source, bool terminal, const SchematicPadProjection* projection, bool reflect) {
    const auto shape = source.integer(terminal ? "Type" : individual(source) ? "PadShape_New" : "PadShape");
    out.attribute("Shape", pad_shape(shape, terminal));
    out.attribute("Width", scale.from_shared(projection ? projection->width : source.number(terminal ? "ShapeWidth" : individual(source) ? "PadWidth_New" : "PadWidth")));
    out.attribute("Height", scale.from_shared(projection ? projection->height : source.number(terminal ? "ShapeHeight" : individual(source) ? "PadHeight_New" : "PadHeight")));
    const auto corner = projection ? projection->corner : source.number(terminal ? "ShapeCorner" : "PadCorner");
    if (shape == 2 || corner != 0) out.attribute("Corner", corner);
    if (!terminal && (!source.boolean("SurfacePad") || source.number("PadShape_X") != 0 || source.number("PadShape_Y") != 0))
        point({(reflect ? -1. : 1.) * source.number("PadShape_X"), source.number("PadShape_Y")}, "XOff", "YOff");
    if (!projection) rows(source, terminal ? "ShapePoints" : individual(source) ? "PadPoints_New" : "PadPoints", reflect);
    else if (!projection->points.empty()) {
        out.begin("Points");
        for (const auto vertex : projection->points) {
            out.begin(schematic_version_ >= 47 ? "Point" : "Item");
            point(vertex);
            out.end();
        }
        out.end();
    }
}
void XmlFootprintOutput::pad_style(const Record& source, std::string_view name, const SchematicPadProjection* projection, bool reflect) {
    out.begin("PadStyle"); out.attribute("Name", name); out.attribute("Type", source.boolean("SurfacePad") ? "Surface" : "Through");
    out.attribute("Side", detail::optional_boolean(source, "Sided", false) ? "Bottom" : "Top");
    constexpr std::string_view holes[]{"Round", "Obround"}; out.attribute("HoleType", xml_label(source.integer("PadHoleType"), holes));
    out.attribute("Hole", scale.from_shared(source.number("PadHole"))); out.attribute("HoleH", scale.from_shared(source.number("PadHoleH")));
    out.begin("MainStack"); stack(source, false, projection, reflect); out.end();
    if (source.child_count("PadTerminal")) {
        out.begin("Terminals"); for (const auto& terminal : source.children("PadTerminal")) {
            out.begin("Terminal");
            point({(reflect ? -1. : 1.) * terminal.number("X"), terminal.number("Y")});
            const auto angle = terminal.number("Angle");
            out.attribute("Angle", reflect ? reflected_footprint_angle(angle) : angle);
            stack(terminal, true, nullptr, reflect);
            out.end();
        } out.end();
    }
    write_xml_pad_mask(out, source, scale, false, reflect);
    out.end();
}

void write_xml_pad_mask(xml::Writer& out, const Record& source, LengthScale scale, bool complete, bool reflect) {
    out.begin("MaskPaste");
    const auto states = style_integers(source);
    const std::string_view mask_names[]{"TopMask", "BotMask", "TopPaste", "BotPaste"};
    for (std::size_t i = 0; i < 4; ++i) if (complete || states[i+2] > 0)
        out.attribute(mask_names[i], xml_label(states[i+2], i < 2 ? std::span<const std::string_view>{mask_states} : std::span<const std::string_view>{paste_states}));
    out.attribute("Segment_Percent", source.number("PadMask_Percent"));
    for (const auto [name, own] : {std::pair{"Segment_EdgeGap", "PadMask_EdgeGap"}, {"Segment_Gap", "PadMask_SegmentGap"}, {"Segment_Side", "PadMask_SegmentSide"}})
        out.attribute(name, scale.from_shared(source.number(own)));
    for (const auto [name, own] : {std::pair{"CustomSwell", "CustomSwell_New"}, {"CustomShrink", "CustomShrink_New"}})
        if (source.number(own) != -1000) out.attribute(name, scale.from_shared(source.number(own)));
    for (const auto [name, own] : {std::pair{"TopSegments", "PadMask_TopSegments"}, {"BotSegments", "PadMask_BotSegments"}}) {
        const auto elements = source.child_count(own) ? source.child(own).children("pt") : std::vector<Record>{};
        if (!complete && elements.empty()) continue;
        out.begin(name);
        for (const auto& segment : elements) {
            const auto a = scale.xml_point({reflect ? -segment.number("X2") : segment.number("X1"), segment.number("Y1")});
            const auto b = scale.xml_point({reflect ? -segment.number("X1") : segment.number("X2"), segment.number("Y2")});
            out.begin("Item");
            out.attribute("X1", a.x);
            out.attribute("Y1", a.y);
            out.attribute("X2", b.x);
            out.attribute("Y2", b.y);
            out.end();
        }
        out.end();
    }
    out.end();
}
void XmlFootprintOutput::catalog(const Record& source, std::string_view key_name) {
    out.begin("Categories"); for (const auto& category : source.children("Category")) {
        out.begin("Category"); attr(category, key_name, "Index"); field(category, "Name");
        if (category.child_count("Type")) { out.begin("Types"); for (const auto& type : category.children("Type")) {
            out.begin("Type"); attr(type, key_name, "Index"); field(type, "Name");
            if (type.child_count("Subtype")) { out.begin("SubTypes"); for (const auto& subtype : type.children("Subtype")) { out.begin("SubType"); attr(subtype, key_name, "Index"); field(subtype, "Name"); out.end(); } out.end(); }
            out.end();
        } out.end(); } out.end();
    } out.end();
}
void XmlFootprintOutput::category(const Record& source, std::string_view prefix, bool logical, bool legacy_empty) {
    const auto name = source.text(std::string(prefix) + "CategoryName");
    const auto index = source.integer(std::string(prefix) + "CategoryIndex");
    const auto section = std::string(prefix) + "CategoryTypes";
    const auto kinds = source.child_count(section) ? source.child(section).children("CategoryType") : std::vector<Record>{};
    if (name.empty() && index < 0 && kinds.empty() && !legacy_empty) return;
    out.begin("Category");
    if (index >= 0 || prefix == "Pattern_") out.attribute("Index", index);
    if (!name.empty()) field("Name", name);
    bool adapted = logical && (std::holds_alternative<UnresolvedReference>(source.get("Category"))
        || (name.empty() && index >= 0));
    if (!kinds.empty()) {
        out.begin("CategoryTypes");
        for (const auto& kind : kinds) {
            out.begin("CategoryType");
            out.begin("Type"); attr(kind, "Index", "TypeIndex"); out.text(kind.text("Type")); out.end();
            if (!kind.text("SubType").empty() || kind.integer("SubTypeIndex") >= 0) {
                out.begin("SubType"); attr(kind, "Index", "SubTypeIndex"); out.text(kind.text("SubType")); out.end();
            }
            if (logical) adapted |= std::holds_alternative<UnresolvedReference>(kind.get("TypeDefinition"))
                || std::holds_alternative<UnresolvedReference>(kind.get("SubTypeDefinition"));
            out.end();
        }
        out.end();
    }
    out.end();
    if (adapted) notices.add(prefix == "Pattern_" ? "catalogue-selection-by-name" : "library-catalogue-selection",
        "XML resolves standalone classifications by name.", source,
        "reference labels remain; unavailable numeric keys may be normalized on import");
}

void XmlFootprintOutput::user_fields(const Record& owner) {
    if (!owner.child_count("UserFields")) return;
    const auto users = owner.child("UserFields").children("UserField");
    if (users.empty()) return;
    constexpr std::string_view kinds[]{"Text", "Link"};
    out.begin("AddFields");
    for (const auto& user : users) {
        out.begin("AddField");
        out.attribute("Type", xml_label(user.integer("Type"), kinds));
        field(user, "Name"); field(user, "Text", "Value"); out.end();
    }
    out.end();
}

void XmlFootprintOutput::font_size(double size, bool mono, std::string_view legacy) {
    const auto rounded = round_integral(size);
    if (rounded < -0x1p63 || rounded >= 0x1p63) throw std::out_of_range("font compatibility size exceeds its integer domain");
    out.attribute(legacy, static_cast<std::int64_t>(rounded));
    if (profile.current_fields) {
        out.attribute("FontSizeFloat", size);
        out.attribute("FontMono", mono);
    }
}

double XmlFootprintOutput::stroke(double width) const {
    return profile.physical_font_width && width >= 0 ? scale.from_shared(width) : width;
}

void XmlFootprintOutput::font(const Record& source) {
    font_size(source.number("FontSize"), optional_boolean(source, "FontMono", false));
    out.attribute("FontWidth", stroke(source.number("FontWidth")));
    report_font_projection(notices, source, profile.current_fields, profile.current_fields);
}

geometry::Bounds XmlFootprintOutput::text_bounds(const Record& source) const {
    const auto family = source.text("FontName");
    const auto style = detail::library_text_style(source, family, profile.current_fields, profile.current_fields);
    const auto anchor = source.child("Points_New").child("pt");
    std::vector<std::u16string> strings; for (const auto& line : source.child("TextLine").children("pt")) strings.push_back(line.text("Text"));
    std::vector<std::u16string_view> lines; for (const auto& value : strings) lines.push_back(value);
    text::Drawing drawing; drawing.anchor = {anchor.number("X"), anchor.number("Y")}; drawing.lines = lines; drawing.style = style;
    drawing.angle = source.number("TextAngle"); drawing.line_spacing = source.number("LineSpacing");
    const auto h = source.integer("TextHorz"), v = source.integer("TextVert"); drawing.horizontal = (h > 0) - (h < 0); drawing.vertical = (v > 0) - (v < 0);
    return layout.bounds(drawing, text::DrawingKind::footprint);
}
void XmlFootprintOutput::group_selection(const Record& source, const XmlFootprintKeys& keys) {
    if (scope_ == XmlFootprintScope::pcb_placement) {
        if (const auto group = keys.placement_group(source); group >= 0) out.attribute("Group", group);
        return;
    }
    const auto role = schematic_version_ ? "GroupRef" : "Group";
    const auto group = xml_selection(source, role, keys.groups);
    if (group >= 0) out.attribute("Group", group);
    if (std::holds_alternative<UnresolvedReference>(source.get(role))) notices.add("unresolved-local-reference", "XML retains an unavailable local selection.", source,
        "missing keys remain unassigned; allocated keys avoid unrelated targets");
}
void XmlFootprintOutput::drawing(const Record& source, std::int64_t key, const XmlFootprintKeys& keys) {
    const auto type = source.integer("Type"); if (type <= 0) throw std::invalid_argument("inactive XML drawing");
    out.begin("Shape"); out.attribute("Id", key); out.attribute("Type", xml_label(type, drawing_types)); attr(source, "Locked"); out.attribute("Layer", xml_label(source.integer("Layer"), layers));
    if (type == 7) {
        for (const auto [name, own] : {std::pair{"FontVector", "VectorFont"}, {"FontName", "FontName"}, {"FontScale", "FontScale"}, {"LineSpacing", "LineSpacing"}}) attr(source, name, own);
        font(source); out.attribute("TextShow", xml_label(source.integer("TextShow"), text_show));
        const auto angle = source.number("TextAngle");
        out.attribute("Angle", reflect_ ? reflected_footprint_angle(angle) : angle);
        out.attribute("HorzAlign", xml_label(source.integer("TextHorz") * (reflect_ ? -1 : 1), horz, horz[2]));
        out.attribute("VertAlign", xml_label(source.integer("TextVert"), vert, vert[2]));
        out.attribute("TextAlign", xml_label(source.integer("TextAlign"), horz, horz[2]));
    } else if (source.number("Width") != -1) out.attribute("LineWidth", scale.from_shared(source.number("Width")));
    attr(source, "AllLayers"); group_selection(source, keys);
    const auto selected = xml_selection(source, "Pad", keys.objects[0]);
    if (schematic_version_ && profile.drawing_pad_links && selected < 0 && source.target("Pad"))
        throw ReferenceError("DCHXML drawing targets an omitted pad at " + source.path());
    if (profile.drawing_pad_links) { if (selected >= 0) out.attribute("PadId", selected); }
    else if (selected >= 0) notices.add(schematic_version_ ? "shape-pad-id" : "drawing-pad-reference",
        "This XML revision omits drawing-to-pad associations.", source, "source association remains editable");
    if (std::holds_alternative<UnresolvedReference>(source.get("Pad"))) notices.add("unresolved-local-reference", "XML retains an unavailable local selection.", source, "missing keys remain unassigned");
    const auto lines = children_if(source, "TextLine", "pt");
    if (type == 7 && !lines.empty()) {
        out.begin(schematic_version_ >= 47 ? "TextLines" : "Lines");
        for (const auto& line : lines) field(line, schematic_version_ >= 47 ? "TextLine" : "Item", "Text");
        out.end();
    }
    else if (type != 7 && !lines.empty()) notices.add("non-text-drawing-content", "XML omits text on a geometric drawing.", source, "source text remains editable");
    const auto points = children_if(source, "Points_New", "pt");
    if (!points.empty()) { out.begin("Points"); for (const auto& p : points) { out.begin(schematic_version_ >= 47 ? "Point" : "Item"); point(footprint_point(p.number("X"), p.number("Y"))); out.end(); } out.end(); }
    out.end();
}
void XmlFootprintOutput::dimension(const Record& source, const XmlFootprintKeys& keys) {
    if (!source.boolean("Enabled")) throw std::invalid_argument("inactive XML dimension");
    constexpr std::string_view types[]{"Horizontal", "Vertical", "Free", "Radius", "Pointer"};
    constexpr std::string_view modes[]{"Pad", "Shape", "Hole", "Terminal"};
    constexpr std::string_view units[]{"Common", "inch", "mil", "mm"};
    out.begin("Dimension"); attr(source, "Locked"); out.attribute("Type", xml_label(source.integer("Type"), types));
    for (const auto side : {"1", "2"}) {
        const auto values = keys.endpoint(source, side);
        out.attribute("Connected"+std::string(side), xml_label(values[0], modes,
            schematic_version_ && schematic_version_ < 52 ? "" : "None"));
        std::size_t at = 1; for (const auto name : {"Object", "SubObject", "Point"}) out.attribute(std::string(name)+side, values[at++]);
        if (std::holds_alternative<UnresolvedReference>(source.get("Attachment"+std::string(side)))) notices.add("unresolved-local-reference", "XML retains an unavailable dimension selection.", source, "source selector and geometry remain editable");
    }
    out.attribute("Layer", xml_label(source.integer("Layer"), layers));
    for (const auto suffix : {"1", "2", "D"}) point(footprint_point(source.number("X"+std::string(suffix)), source.number("Y"+std::string(suffix))), "X"+std::string(suffix), "Y"+std::string(suffix));
    out.attribute("ArrowSize", scale.from_shared(source.number("ArrowSize"))); out.attribute("Units", xml_label(source.integer("Units"), units));
    for (const auto [name, own] : {std::pair{"FontVector", "VectorFont"}, {"FontScale", "FontScale"}, {"ShowUnits", "ShowUnits"}, {"Angle", "Angle"}, {"ExternalRadius", "ExternalRadius"}, {"PointerMode", "PointerMode"}, {"FontName", "FontName"}}) attr(source, name, own);
    font(source); group_selection(source, keys); if (!source.text("PointerText").empty()) field(source, "PointerText"); out.end();
}
void XmlFootprintOutput::model(const Record& source, const std::optional<std::u16string>& path) {
    const auto m = source.child("Model3D"); constexpr std::string_view units[]{"mm", "mil", "inch", "Wings"}, types[]{"File", "IPC-7351", "Outline"};
    out.begin("Model3D"); attr(m, "Mirror"); attr(m, "NoSearch"); out.attribute("Units", xml_label(m.integer("Units"), units, "Wings"));
    const auto shift = schematic_version_ ? geometry::Point{} : frame.center;
    point({m.number("IPC_XOff")-shift.x, m.number("IPC_YOff")-shift.y}, "IPC_XOff", "IPC_YOff");
    out.attribute("AutoHeight", scale.from_shared(m.number("AutoHeight"))); attr(m, "AutoColor"); out.attribute("Type", xml_label(m.integer("Type"), types)); attr(m, "KeepPins");
    const auto actual = m.text("Model3DFile");
    auto variable = path ? *path : m.text("Model3DFile_Variable");
    if (schematic_version_ && variable.find_first_not_of(u' ') == std::u16string::npos) variable = actual;
    if (!actual.empty() || !variable.empty()) {
        out.begin("Filename"); field("Path", actual); field("Var", variable); out.end();
    }
    for (const auto name : {"Rotate", "Offset", "Zoom"}) {
        out.begin(name); const auto vector = m.child(name);
        for (const auto axis : {"X", "Y", "Z"}) out.attribute(axis, name == std::string_view{"Offset"} ? scale.from_shared(vector.number(axis))*(axis == std::string_view{"Y"} ? -1 : 1) : vector.number(axis));
        out.end();
    } out.end();
}
void XmlFootprintOutput::footprint(std::size_t index, const XmlFootprintKeys& keys,
        std::optional<std::string_view> key, const XmlCatalogueOutput* catalogue) {
    const auto& use = uses_.at(index);
    const auto& p = use.pattern;
    scope_ = use.scope;
    reflect_ = use.reflect;
    const bool placed = scope_ == XmlFootprintScope::pcb_placement, pcb_cache = scope_ == XmlFootprintScope::pcb_cache;
    frame = schematic_version_ || placed || pcb_cache ? use.frame : library_frame(p);
    constexpr std::string_view mounting[]{"Through", "SMD", "Chassis", "Mixed"}, origin[]{"Show", "Hide"}, courtyard[]{"Show", "Hide", "Show if not center"};
    out.begin("Pattern");
    if (key) out.attribute("PatternStyle", *key);
    const auto type = p.integer("Type");
    if ((placed || pcb_cache) && type >= static_cast<std::int64_t>(std::size(pattern_types))) {
        out.attribute("Type", pattern_types[0]);
        notices.add("xml-physical-pattern-type", "DIPXML projects PCB-only physical styles as Free.", p,
            placed ? "The placement retains its object type." : "The footprint retains its geometry and lock settings.",
            placed ? Severity::info : Severity::warning);
    } else out.attribute("Type", xml_label(type, pattern_types));
    out.attribute("Mounting", xml_label(p.integer("Mounting"), mounting, schematic_version_ && schematic_version_ < 52 ? "" : "None"));
    const auto orientation = p.number("PatternOrientation");
    const bool quarter_turn = orientation == 0 || orientation == 1 || orientation == 2 || orientation == 3;
    out.attribute("Orientation", quarter_turn ? orientation*90 : orientation); attr(p, "LockTypeChange", "LockProperties");
    out.attribute("Width", scale.from_shared(frame.width)); out.attribute("Height", scale.from_shared(frame.height));
    for (const auto suffix : {"1", "2", "3"}) out.attribute("Float"+std::string(suffix), scale.from_shared(p.number("Spacing"+std::string(suffix))));
    attr(p, "Int1", "Number1"); attr(p, "Int2", "Number2"); if (p.has("RefDes")) attr(p, "RefDes");
    field(p, "Name"); if (!schematic_version_ && p.has("Value")) field(p, "Value");
    for (const auto [name, own] : {std::pair{"Name_Description", "Name_Description"}, {"Name_Unique", "Name_Unique"}, {"Datasheet", "Datasheet"}, {"Manufacturer", "Pattern_Manufacturer"}})
        if (p.has(own) && !p.text(own).empty()) field(p, name, own);
    if (catalogue) catalogue->reference(out, p);
    else category(p, "Pattern_", !key && !schematic_version_, !profile.current_fields && !schematic_version_);
    const auto possible = children_if(p, "PossibleNames", "PossibleName");
    if (!possible.empty()) { out.begin("PossibleNames"); for (const auto& row : possible) field(row, "PossibleName", "Name"); out.end(); }
    out.begin("Origin"); point(footprint_point(p.number("OriginX"), p.number("OriginY"))); attr(p, "Cross", "OriginCross"); attr(p, "Circle", "OriginCircle");
    out.attribute("Common", xml_label(p.integer("OriginCommon"), origin)); out.attribute("Courtyard", xml_label(p.integer("OriginCourtyard"), courtyard)); out.end();
    if (!p.text("RecoveryCode").empty() || !p.boolean("RecoveryCode_Generator") || !p.boolean("RecoveryCode_Model")) {
        out.begin("RecoveryCode"); attr(p, "Generator", "RecoveryCode_Generator"); attr(p, "Model", "RecoveryCode_Model"); out.text(p.text("RecoveryCode")); out.end();
    }
    const auto local_groups = children_if(p, "Pattern_Groups", "pt");
    if (!local_groups.empty()) { out.begin("Groups"); for (const auto& group : local_groups) {
        if (!group.boolean("Enabled")) continue;
        out.begin(schematic_version_ || pcb_cache ? "Item" : "Group");
        if (profile.current_fields && !schematic_version_ && !pcb_cache) out.attribute("Enabled", true);
        out.attribute(pcb_cache ? "Number" : "Id", keys.groups.at(group.ordinal()));
        if (schematic_version_ || pcb_cache) point({group.number("X"), group.number("Y")});
        else {
            const auto callback = [](const Record& record, const void* opaque) -> std::optional<geometry::Bounds> { return static_cast<const XmlFootprintOutput*>(opaque)->text_bounds(record); };
            const auto bounds = detail::footprint_group_bounds(group, callback, this);
            const auto center = bounds ? bounds->center() : geometry::Point{0, 0};
            point({center.x-frame.center.x, center.y-frame.center.y});
        }
        out.end();
    } out.end(); }
    if (const auto count = keys.placement_group_count()) {
        out.begin("Groups");
        for (std::size_t i = 0; i < count; ++i) {
            out.begin("Item"); out.attribute("Number", i); point({0., 0.}); out.end();
        }
        out.end();
    }
    if (keys.placement_groups_changed())
        notices.add("placement-group-normalization", "XML renumbers shared footprint groups and omits single-member selections.", p,
            "Shared membership and physical geometry are retained.", Severity::info);
    user_fields(p);
    if (p.child_count("Suppliers")) { const auto supplier = p.child("Suppliers"); out.begin("Suppliers"); for (const auto name : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"}) field(supplier, name); out.end();
        const auto extra = detail::optional_boolean(supplier, "MainSupplier", false)
            || (supplier.has("SourceLocator") && !supplier.text("SourceLocator").empty())
            || (supplier.child_count("Prices") && supplier.child("Prices").child_count());
        if (extra) notices.add("supplier-details", "XML omits supplier source, primary choice and price breaks.", supplier, "principal supplier strings remain");
    }
    out.begin("DefPad"); out.attribute("Style", style_key(use.default_style)); out.end();
    bool changed_default_style = false;
    out.begin("Pads"); std::size_t at = 0; for (const auto& pad : children_if(p, "Pads", "Pad")) {
        const auto key = keys.objects[0][at];
        const auto& view = use.pads[at++];
        if (key < 0) continue;
        out.begin("Pad"); out.attribute("Id", key); out.attribute("Style", style_key(view.style));
        const auto angle = pad.number("PadAngle");
        out.attribute("Angle", reflect_ ? reflected_footprint_angle(angle) : angle); attr(pad, "Locked"); out.attribute("Side", pad.boolean("Sided") ? "Bottom" : "Top");
        if (profile.current_fields) out.attribute("DefStyle", view.standard);
        else if (scope_ == XmlFootprintScope::library && (view.style == use.default_style) != view.standard)
            changed_default_style = true;
        point(footprint_point(view.anchor.x, view.anchor.y)); group_selection(pad, keys);
        field(pad, "Number", "StringNumber"); if (!pad.text("Name").empty()) field(pad, "Note", "Name"); out.end();
    } out.end();
    if (changed_default_style)
        notices.add("pad-standard-style", "This XML version cannot carry the independent default-style choice for some pads in this footprint.",
            p, "The selected pad styles retain the saved pad geometry.");
    out.begin("Shapes"); at = 0; for (const auto& shape : children_if(p, "Shapes", "Shape")) {
        const auto key = keys.objects[1][at++];
        if (key >= 0) drawing(shape, key, keys);
        else if (placed) notices.add("generated-marking-geometry", "XML omits calculated footprint markings.", shape,
            "The receiving editor can regenerate the geometry.", Severity::info);
    } out.end();
    out.begin("Holes"); at = 0; for (const auto& hole : children_if(p, "Holes", "Hole")) {
        const auto key = keys.objects[2][at++];
        if (key < 0) continue;
        if (!hole.boolean("Enabled")) throw std::invalid_argument("inactive XML hole");
        out.begin("Hole"); out.attribute("Id", key); attr(hole, "Locked"); point(footprint_point(hole.number("X"), hole.number("Y")));
        out.attribute("Diam", scale.from_shared(hole.number("Diam"))); out.attribute("HoleDiam", scale.from_shared(hole.number("HoleDiam"))); group_selection(hole, keys); out.end();
    } out.end();
    out.begin("Dimensions");
    for (const auto& d : children_if(p, "Dimensions", "Dimension"))
        if (!schematic_version_ || d.boolean("Enabled")) dimension(d, keys);
        else notices.add("inactive-library-records", "DCHXML omits an inactive footprint dimension.", d, "source dimension remains editable");
    out.end();
    if (p.child_count("Model3D")) model(p, use.model_path);
    out.end();
    bool options = false; for (const auto name : {"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4", "VariableParameter5"}) options |= p.boolean(name);
    if (options) notices.add("pattern-parameter-options", "XML omits footprint parameter-enable choices.", p, "source parameter choices remain");
    if (p.has("Verification")) {
        const auto flags = std::get<Tuple>(p.get("Verification"));
        if (std::any_of(flags.begin(), flags.end(), [](const auto& value) { return std::get<bool>(value); }))
            notices.add("pattern-verification", "XML omits saved verification states.", p, "verification can be repeated in the editor");
    }
    if (!key && p.child("InternalConnections").child_count()) notices.add("pattern-internal-connections", "Standalone XML omits electrical internal connections.", p, "source connections remain editable");
}

XmlFootprintOutput::XmlFootprintOutput(LibraryApplication application, const xml::OutputContext& options,
        std::string_view format, xml::Writer& output, int schematic_version)
    : out(output), profile(application), scale(options.units), notices(options.diagnostics, format),
      layout(options.text_layout ? *options.text_layout : text::Layout({}, text::builtin_vector_font(
          profile.current_fields ? text::VectorProfile::current : text::VectorProfile::earlier))),
      styles_(std::make_unique<Styles>()), schematic_version_(schematic_version) {}
XmlFootprintOutput::~XmlFootprintOutput() = default;

void XmlFootprintOutput::header(std::string_view type, const Record& library) {
    out.begin("Library");
    out.attribute("Type", type);
    out.attribute("Version", profile.version);
    attr(library, "Name");
    attr(library, "Hint");
    out.attribute("Units", unit_name(scale.unit()));
    if (profile.current_fields) {
        std::random_device entropy;
        out.attribute("UID32", static_cast<std::uint32_t>(entropy()));
    }
}

std::size_t XmlFootprintOutput::include(const Record& pattern) {
    Use use{pattern, styles_->include(pattern), {}};
    for (const auto& pad : children_if(pattern, "Pads", "Pad")) {
        const auto excluded = !profile.current_fields && !pad.boolean("Standard")
            ? std::optional{use.default_style} : std::nullopt;
        use.pads.push_back({styles_->include(pad, excluded), {pad.number("X"), pad.number("Y")}, pad.boolean("Standard")});
    }
    uses_.push_back(std::move(use));
    return uses_.size() - 1;
}

std::size_t XmlFootprintOutput::include_pcb_cache(const Record& pattern) {
    const auto index = include(pattern);
    uses_[index].scope = XmlFootprintScope::pcb_cache;
    uses_[index].frame = {{}, pattern.number("Width"), pattern.number("Height")};
    return index;
}

std::size_t XmlFootprintOutput::include_pcb_placement(const Record& pattern, bool reflect) {
    Use use{pattern, styles_->include(pattern), {}};
    use.frame = {{0., 0.}, pattern.number("Width"), pattern.number("Height")};
    use.scope = XmlFootprintScope::pcb_placement;
    use.reflect = reflect;
    for (const auto& pad : children_if(pattern, "Pads", "Pad")) {
        const bool standard = pad.boolean("Standard");
        const auto excluded = !profile.current_fields && !standard ? std::optional{use.default_style} : std::nullopt;
        use.pads.push_back({styles_->include(pad, excluded, nullptr, reflect), {pad.number("X"), pad.number("Y")}, standard});
    }
    uses_.push_back(std::move(use));
    return uses_.size() - 1;
}

std::size_t XmlFootprintOutput::include_schematic(const Record& pattern, const XmlFootprintKeys& keys,
        std::optional<std::u16string> model_path) {
    const SchematicFootprintProjection selection(pattern, true, SchematicOutputRecords{});
    Use use{pattern, styles_->include(pattern), {}, selection.frame, std::move(model_path), XmlFootprintScope::schematic};
    use.pads.reserve(selection.pads.size());
    for (std::size_t i = 0; i < selection.pads.size(); ++i) {
        const auto& pad = selection.pads[i];
        if (keys.objects.front()[i] < 0) {
            if (pad.child_count("PadTerminal"))
                notices.add("inactive-pad-terminals", "DCHXML omits the terminals on this inactive pad.",
                    pad, "The source pad and its terminal geometry remain editable.");
            use.pads.push_back({});
            continue;
        }
        auto view = selection.pad(i);
        auto style = use.default_style;
        if (!view.standard || !same_style(pad, &view, pattern, nullptr, true)) {
            const auto exclude = !profile.current_fields ? std::optional{use.default_style} : std::nullopt;
            style = styles_->include(pad, exclude, &view);
        }
        if (!profile.current_fields && (style == use.default_style) != view.standard)
            notices.add("pad-standard-style", "This DCHXML revision derives the standard flag from the selected pad style.",
                pad, "Explicit pad geometry remains; the source standard flag is unchanged.");
        use.pads.push_back({style, view.anchor, view.standard});
    }
    uses_.push_back(std::move(use));
    return uses_.size() - 1;
}

void XmlFootprintOutput::include_pad_style(const Record& style) { (void)styles_->include(style); }
void XmlFootprintOutput::include_named_pad_style(const Record& style) { styles_->include_named(style); }

std::string XmlFootprintOutput::style_key(std::size_t index) const {
    return styles_->generated_name((schematic_version_ ? "PadT" : "Pad") + std::to_string(index));
}

void XmlFootprintOutput::pad_styles() {
    out.begin("PadStyles");
    // Named resources remain independent of the copies used by physical pads.
    for (const auto& style : styles_->declared) pad_style(style, unicode::to_utf8(style.text("Name")), nullptr, false);
    for (std::size_t index = 0; index < styles_->sources.size(); ++index) {
        const auto& style = styles_->sources[index];
        pad_style(style.source, style_key(index), style.projection.get(), style.reflect);
    }
    out.end();
}

void XmlFootprintOutput::standalone_patterns() {
    out.begin("Patterns");
    for (std::size_t index = 0; index < uses_.size(); ++index)
        footprint(index, XmlFootprintKeys(uses_[index].pattern));
    out.end();
}

} // namespace diptrace::detail
