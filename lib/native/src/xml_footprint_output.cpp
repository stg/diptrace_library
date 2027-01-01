#include "xml_footprint_output.hpp"
#include "pad_defaults.hpp"
#include "pcb_markings.hpp"
#include "pcb_static_via.hpp"
#include "pcb_xml_vocabulary.hpp"
#include "xml_catalog_output.hpp"
#include "xml_pad_mask.hpp"
#include "schematic_footprint_projection.hpp"
#include "schematic_output_records.hpp"
#include "schematic_schema.hpp"

#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/schematic.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <numbers>
#include <random>
#include <unordered_map>

namespace diptrace::detail {
namespace {
#include "generated/physical_xml_vocabulary.inc"
constexpr std::int64_t legacy_main_pad_shape = 10;
std::optional<std::string_view> pad_shape_label(std::int64_t value, bool terminal) {
    if (terminal && value == -1) return "None";
    if (!terminal && value == 5) return std::string_view{};
    for (const auto& [code, name] : pad_shapes)
        if (code == value && !(terminal && code == 20)) return name;
    return std::nullopt;
}
bool individual(const Record& value) { return value.type() == "LibraryPad" || value.type() == "Pad" || value.type() == "PcbPad"; }
auto children_if(const Record& source, std::string_view section, std::string_view kind = {}) {
    if (!source.child_count(section)) return std::vector<Record>{};
    const auto child = source.child(section);
    return kind.empty() ? child.children() : child.children(kind);
}
std::array<double, 13> style_reals(const Record& value, const SchematicPadProjection* view, bool reflect = false) {
    return {view ? view->width : value.number(individual(value) ? "PadWidth_New" : "PadWidth"),
        view ? view->height : value.number(individual(value) ? "PadHeight_New" : "PadHeight"),
        value.number("PadHole"), value.number("PadHoleH"), (reflect ? -1. : 1.) * value.number("PadShape_X"), value.number("PadShape_Y"),
        view ? view->corner : value.number("PadCorner"),
        value.number("PadMask_Percent"), value.number("PadMask_EdgeGap"), value.number("PadMask_SegmentGap"), value.number("PadMask_SegmentSide"),
        value.number("CustomSwell_New"), value.number("CustomShrink_New")};
}
std::array<std::int64_t, 8> style_integers(const Record& value, bool swap_sides = false) {
    std::array<std::int64_t, 8> fields{value.integer(individual(value) ? "PadShape_New" : "PadShape"), value.integer("PadHoleType"),
        value.integer(individual(value) ? "DisableTopMask" : "TopMask_State"), value.integer(individual(value) ? "DisableBottomMask" : "BotMask_State"),
        value.integer(individual(value) ? "DisableTopPaste" : "TopPaste_State"), value.integer(individual(value) ? "DisableBottomPaste" : "BotPaste_State"),
        value.boolean("SurfacePad") ? 1 : 0, detail::optional_boolean(value, "Sided", false) ? 1 : 0};
    if (swap_sides) {
        std::swap(fields[2], fields[3]);
        std::swap(fields[4], fields[5]);
    }
    return fields;
}

bool default_mask_paste_settings(const Record& source) {
    const auto states = style_integers(source);
    if (std::ranges::any_of(std::span{states}.subspan(2, 4), [](auto state) { return state != 0; })) return false;
    if (source.number("PadMask_Percent") != 50. || std::ranges::any_of(xml_pad_segment_lengths, [&](const auto& field) {
            return source.number(field.field) != field.default_length;
        }))
        return false;
    for (const auto name : {"PadMask_TopSegments", "PadMask_BotSegments"})
        if (source.child_count(name) && source.child(name).child_count("pt")) return false;
    return true;
}

void mix(std::size_t& hash, std::size_t value) { hash ^= value + 0x9e3779b9u + (hash << 6) + (hash >> 2); }
template<class Visit> void point_values(const Record& owner, std::string_view kind, bool reflect, Visit visit) {
    if (!owner.child_count(kind)) return;
    for (const auto& row : owner.child(kind).children("pt")) {
        visit((reflect ? -1. : 1.) * row.number("X"));
        visit(row.number("Y"));
    }
}
double style_coordinate(const Record& row, std::string_view field, bool reflect) {
    if (reflect) {
        if (field == "X1") return -row.number("X2");
        if (field == "X2") return -row.number("X1");
        if (field == "X" || field == "Angle") return -row.number(field);
    }
    return row.number(field);
}

constexpr std::string_view terminal_reals[]{"X", "Y", "Angle", "ShapeWidth", "ShapeHeight", "ShapeCorner"};
constexpr std::string_view segment_reals[]{"X1", "Y1", "X2", "Y2"};
double terminal_coordinate(const Record& row, std::string_view field, bool reflect, bool swap_sides) {
    if (reflect && !swap_sides && field == "Angle") return reflected_footprint_angle(row.number(field));
    return style_coordinate(row, field, reflect);
}

template<class Real, class Integer>
void style_values(const Record& owner, const SchematicPadProjection* view, bool implicit_top_side, bool reflect,
                  Real real, Integer integer) {
    // Implicit-top library styles exchange the mask sides as well as
    // mirroring the stack.
    const bool swap_sides = implicit_top_side && reflect;
    for (const auto value : style_reals(owner, view, reflect)) real(value);
    const auto states = style_integers(owner, swap_sides);
    // Keep both nominal sides in the same bucket. Equality decides whether
    // the caller may use a style whose declared side differs.
    for (const auto value : std::span{states}.first(states.size() - 1)) integer(value);
    if (view) for (const auto p : view->points) { real(p.x); real(p.y); }
    else point_values(owner, individual(owner) ? "PadPoints_New" : "PadPoints", reflect, real);
    integer(static_cast<std::int64_t>(owner.child_count("PadTerminal")));
    for (const auto& terminal : owner.children("PadTerminal")) {
        integer(terminal.integer("Type"));
        for (const auto name : terminal_reals) real(terminal_coordinate(terminal, name, reflect, swap_sides));
        integer(terminal.child_count("ShapePoints") ? static_cast<std::int64_t>(terminal.child("ShapePoints").child_count("pt")) : 0);
        point_values(terminal, "ShapePoints", reflect, real);
    }
    std::string_view segment_tables[]{"PadMask_TopSegments", "PadMask_BotSegments"};
    if (swap_sides) std::swap(segment_tables[0], segment_tables[1]);
    for (const auto name : segment_tables) {
        const auto list = children_if(owner, name, "pt");
        integer(static_cast<std::int64_t>(list.size()));
        for (const auto& segment : list)
            for (const auto coordinate : segment_reals) real(style_coordinate(segment, coordinate, reflect));
    }
}

bool same_rows(const Record& a, std::string_view ak, const Record& b, std::string_view bk,
               std::span<const std::string_view> fields, bool reflect = false) {
    const auto aa = a.child_count(ak) ? a.child(ak).children("pt") : std::vector<Record>{};
    const auto bb = b.child_count(bk) ? b.child(bk).children("pt") : std::vector<Record>{};
    if (aa.size() != bb.size()) return false;
    for (std::size_t i = 0; i < aa.size(); ++i) for (const auto field : fields)
        if (aa[i].number(field) != style_coordinate(bb[i], field, reflect)) return false;
    return true;
}

enum class StyleSide { exact, ignore, orient, pcb_reflected };

bool same_style(const Record& a, const SchematicPadProjection* av, const Record& b, const SchematicPadProjection* bv,
                StyleSide side = StyleSide::exact) {
    const bool swap_sides = side == StyleSide::orient &&
        optional_boolean(a, "Sided", false) != optional_boolean(b, "Sided", false);
    const bool reflect = swap_sides || side == StyleSide::pcb_reflected;
    if (style_reals(a, av) != style_reals(b, bv, reflect)) return false;
    const auto ai = style_integers(a), bi = style_integers(b, swap_sides);
    const auto count = side == StyleSide::exact || side == StyleSide::pcb_reflected ? ai.size() : ai.size() - 1;
    if (!std::ranges::equal(std::span{ai}.first(count), std::span{bi}.first(count))) return false;
    constexpr std::string_view xy[]{"X", "Y"};
    const auto ak = individual(a) ? "PadPoints_New" : "PadPoints", bk = individual(b) ? "PadPoints_New" : "PadPoints";
    if (av && bv) { if (av->points != bv->points) return false; }
    else if (av) { if (av->points != schematic_points(b, bk)) return false; }
    else if (bv) { if (schematic_points(a, ak) != bv->points) return false; }
    else if (!same_rows(a, ak, b, bk, xy, reflect)) return false;
    const auto aa = a.children("PadTerminal"), bb = b.children("PadTerminal");
    if (aa.size() != bb.size()) return false;
    for (std::size_t i = 0; i < aa.size(); ++i) {
        if (aa[i].integer("Type") != bb[i].integer("Type")) return false;
        for (const auto field : terminal_reals)
            if (aa[i].number(field) != terminal_coordinate(bb[i], field, reflect, swap_sides)) return false;
        if (!same_rows(aa[i], "ShapePoints", bb[i], "ShapePoints", xy, reflect)) return false;
    }
    constexpr std::string_view top = "PadMask_TopSegments", bottom = "PadMask_BotSegments";
    return same_rows(a, top, b, swap_sides ? bottom : top, segment_reals, reflect)
        && same_rows(a, bottom, b, swap_sides ? top : bottom, segment_reals, reflect);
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

bool has_nonzero_drawing_points(const Record& row) {
    return std::ranges::any_of(children_if(row, "Points_New", "pt"), [](const auto& point) {
        return point.number("X") != 0. || point.number("Y") != 0.;
    });
}

bool library_emits_drawing(const Record& row) {
    const auto type = row.integer("Type");
    return type == 0 ? has_nonzero_drawing_points(row) : type > 0;
}

bool empty_inactive_cached_pad(const Record& pad, bool boundary) {
    // Terminals have their own diagnostic. Empty containers carry no pad data.
    if (std::ranges::any_of(pad.children(), [](const Record& child) {
            return child.kind() != "PadTerminal" && (child.child_count() || !child.field_names().empty());
        })) return false;
    static const auto cleared = [] {
        const auto schema = schematic::schema();
        return std::array{Document(schema, default_schematic_pad()).root(),
            Document(schema, cleared_schematic_pad_slot()).root(), Document(schema, schematic_xml_boundary_pad()).root()};
    }();
    const auto fields = pad.field_names();
    const bool clear_mask = boundary && pad.number("CustomSwell_New") == 0. && pad.number("CustomShrink_New") == 0.;
    return std::ranges::any_of(cleared, [&](const Record& blank) {
        return fields == blank.field_names() && std::ranges::all_of(fields, [&](std::string_view field) {
            if (field == "Number_New" || field == "Index" || field == "PadTerminalCount"
                    || pad.get(field) == blank.get(field)) return true;
            if (!boundary) return false;
            // Legacy saves can leave a rotation, an unbound zero group or
            // a cleared mask pair on an otherwise empty boundary pad.
            if (field == "PadAngle") return std::remainder(pad.number(field), std::numbers::pi / 2.) == 0.;
            if (field == "Group") return pad.integer(field) == 0 && std::holds_alternative<Null>(pad.get("GroupRef"));
            return clear_mask && (field == "CustomSwell_New" || field == "CustomShrink_New");
        });
    });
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
        bool implicit_top_side;
    };
    std::vector<Style> sources;
    std::vector<Record> declared;

    void include_named(const Record& source) {
        if (!declared_names_.insert(unicode::to_utf8(source.text("Name"))).second)
            throw ReferenceError("duplicate XML pad style name at " + source.path());
        declared.push_back(source);
    }

    std::string generated_name(std::size_t index) const {
        auto key = "PadT" + std::to_string(index);
        while (declared_names_.contains(key)) key += '_';
        return key;
    }

    std::size_t include(const Record& source, std::optional<std::size_t> excluded = {},
            const SchematicPadProjection* projection = nullptr, bool reflect = false, bool implicit_top_side = false,
            bool share_symmetric_sides = false) {
        std::size_t hash = 0;
        style_values(source, projection, implicit_top_side, reflect,
            [&](double value) { mix(hash, std::hash<double>{}(value)); },
            [&](std::int64_t value) { mix(hash, std::hash<std::int64_t>{}(value)); });
        auto& candidates = candidates_[hash];
        const auto side = implicit_top_side ? StyleSide::orient : StyleSide::exact;
        for (const auto id : candidates) {
            const auto& candidate = sources[id];
            if (id == excluded || candidate.implicit_top_side != implicit_top_side) continue;
            if (!implicit_top_side && candidate.reflect != reflect) {
                const auto* candidate_view = candidate.projection.get();
                const auto matches = reflect
                    ? same_style(candidate.source, candidate_view, source, projection, StyleSide::pcb_reflected)
                    : same_style(source, projection, candidate.source, candidate_view, StyleSide::pcb_reflected);
                if (matches) return id;
                continue;
            }
            const auto matches = [&](StyleSide orientation) {
                return same_style(source, projection, candidate.source, candidate.projection.get(), orientation);
            };
            if (matches(side) || (share_symmetric_sides && matches(StyleSide::ignore) && matches(StyleSide::orient))) return id;
        }
        const auto id = sources.size();
        sources.push_back({source, projection ? std::make_unique<SchematicPadProjection>(*projection) : nullptr,
                           reflect, implicit_top_side});
        candidates.push_back(id);
        return id;
    }
};

std::string xml_label(std::int64_t value, std::span<const std::string_view> names, std::string_view negative) {
    if (value < 0 && !negative.empty()) return std::string(negative);
    return value >= 0 && static_cast<std::uint64_t>(value) < names.size()
        ? std::string(names[static_cast<std::size_t>(value)]) : std::to_string(value);
}

std::string xml_pattern_style_key(std::size_t ordinal) { return "PatType" + std::to_string(ordinal); }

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
    : schematic_(scope == XmlFootprintScope::schematic || scope == XmlFootprintScope::schematic_symbol),
      library_(scope == XmlFootprintScope::library || scope == XmlFootprintScope::library_positional_pads) {
    const bool schematic = schematic_, pcb_placed = scope == XmlFootprintScope::pcb_placement;
    const bool positional_pads = scope == XmlFootprintScope::schematic_symbol ||
        scope == XmlFootprintScope::library_positional_pads;
    std::array<std::unordered_set<std::int64_t>, 4> reserved{std::move(reserved_pads), {}, {}, {}};
    if (schematic && pattern.child_count("InternalConnections"))
        for (const auto& connection : pattern.child("InternalConnections").children("IntCon")) {
            for (const auto [role, field] : {std::pair{"Pad1", "X"}, std::pair{"Pad2", "Y"}}) {
                const auto value = connection.get(role);
                if (std::holds_alternative<Record>(value)) continue;
                const auto key = xml_missing_key(value).value_or(connection.integer(field));
                if (key >= 0) reserved.front().insert(key);
            }
        }
    std::map<std::int64_t, std::size_t> membership;
    for (const auto collection : {"Pads", "Shapes", "Holes", "Dimensions"}) {
        const auto members = children_if(pattern, collection);
        for (const auto& owner : members) {
            if (schematic && !schematic_emits(owner, members.size())) continue;
            if (library_ && owner.kind() == "Shape" && !library_emits_drawing(owner)) continue;
            if ((owner.kind() == "Hole" || (library_ && owner.kind() == "Dimension")) && !owner.boolean("Enabled")) continue;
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
                if (library_ && mode == 3 && !container)
                    if (const auto pad = owner.integer("Object" + std::string(side)); pad >= 0)
                        reserved[0].insert(pad);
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
        const bool active_holes_only = mode == 2;
        if (library_ && mode == 0 && !positional_pads) {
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
            std::int64_t first_unavailable_position = 1;
            for (const auto& pad : entries) {
                if (schematic && !schematic_emits(pad, entries.size())) continue;
                const auto position = first_unavailable_position++;
                if (positional_pads) {
                    result[pad.ordinal()] = position;
                    continue;
                }
                if (!pad.has("Id")) continue;
                const auto id = pad.integer("Id");
                if (id < 0 || !used.insert(id).second)
                    throw ReferenceError("XML pad key is negative, duplicate or required by an unavailable selection at " + pad.path());
                result[pad.ordinal()] = id;
            }
            auto next_unavailable = first_unavailable_position;
            const auto free_unavailable = [&] {
                while (used.contains(next_unavailable)) ++next_unavailable;
                return next_unavailable++;
            };
            if (positional_pads) {
                // Older XML readers can select pins by one-based pad position.
                // Keep unavailable keys outside the active positions.
                for (std::int64_t position = 1; position < first_unavailable_position; ++position) {
                    if (!used.insert(position).second) {
                        const auto replacement = free_unavailable();
                        used.insert(replacement);
                        displaced_pad_keys_.emplace_back(position, replacement);
                    }
                }
            }
            for (const auto ordinal : pin_pads) {
                if (ordinal == 0 || ordinal >= entries.size() || ordinal + 1 == entries.size()
                        || schematic_emits(entries[ordinal], entries.size())
                        || omitted_pad(ordinal)) continue;
                auto id = optional_integer(entries[ordinal], "Id", -1);
                // A missing synthetic key must also be outside the receiving
                // pad positions. Reserving an interior key would shift the live keys.
                if (id < 0 || (id > 0 && id < first_unavailable_position) || used.contains(id))
                    id = free_unavailable();
                used.insert(id);
                omitted_pads_.emplace_back(ordinal, id);
            }
        }
        for (const auto& entry : entries) {
            if (active_holes_only && !entry.boolean("Enabled")) continue;
            if (library_ && mode == 1 && !library_emits_drawing(entry)) continue;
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
std::int64_t XmlFootprintKeys::unavailable_pad_key(std::int64_t key) const {
    const auto found = std::ranges::lower_bound(displaced_pad_keys_, key,
        {}, &std::pair<std::int64_t, std::int64_t>::first);
    return found == displaced_pad_keys_.end() || found->first != key ? key : found->second;
}

std::int64_t XmlFootprintOutput::unavailable_pad_selection(const Record& owner, const XmlFootprintKeys& keys,
        std::int64_t key) const {
    const auto projected = keys.unavailable_pad_key(key);
    if (projected != key)
        notices.add("unavailable-xml-pad-key", "XML renumbers an unavailable pad key to keep it unassigned.",
            owner, "The original unavailable key remains editable.");
    return projected;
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
    if (library_ && mode == 3 && result[1] >= 1 && (!missing || container))
        result[1] = objects.front().at(static_cast<std::size_t>(result[1] - 1));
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
void XmlFootprintOutput::footprint_position(double x, double y, std::string_view x_name, std::string_view y_name) {
    geometry::Point position{(reflect_ ? -x : x) - frame.center.x, y - frame.center.y};
    if (!comparison_) {
        point(position, x_name, y_name);
        return;
    }
    // Compare the exact shared coordinates in the placement frame. All
    // other fields in the footprint still use their actual XML projection.
    if (const auto& center = comparison_->reopened_center) {
        position = scale.from_xml(scale.xml_point(position));
        position.x -= center->x;
        position.y -= center->y;
    }
    out.attribute(x_name, position.x);
    out.attribute(y_name, position.y);
}
void XmlFootprintOutput::rows(const Record& owner, std::string_view collection, bool reflect) {
    if (!owner.child_count(collection) || !owner.child(collection).child_count()) return;
    out.begin("Points");
    for (const auto& row : owner.child(collection).children("pt")) {
        out.begin(pad_point_element_);
        point({(reflect ? -1. : 1.) * row.number("X"), row.number("Y")});
        out.end();
    }
    out.end();
}
void XmlFootprintOutput::stack(const Record& source, bool terminal, const SchematicPadProjection* projection, bool reflect) {
    const bool pad = !terminal && individual(source);
    const auto shape = source.integer(terminal ? "Type" : pad ? "PadShape_New" : "PadShape");
    const auto width = projection ? projection->width : source.number(terminal ? "ShapeWidth" : pad ? "PadWidth_New" : "PadWidth");
    const auto height = projection ? projection->height : source.number(terminal ? "ShapeHeight" : pad ? "PadHeight_New" : "PadHeight");
    if (terminal && shape == -1 && schematic_version_ && profile.version.starts_with("4.")) {
        out.attribute("Shape", "-1");
    } else if (const auto label = pad_shape_label(shape, terminal)) {
        out.attribute("Shape", *label);
    } else if (!terminal && pcb_ && shape == legacy_main_pad_shape && source.type() != "PadStyle") {
        out.attribute("Shape", "Ellipse");
    } else {
        out.attribute("Shape", std::to_string(shape));
    }
    out.attribute("Width", scale.from_shared(width));
    if (!(standalone_ && !terminal && shape == 20 && source.boolean("SurfacePad") && height == width))
        out.attribute("Height", scale.from_shared(height));
    const auto corner = projection ? projection->corner : source.number(terminal ? "ShapeCorner" : "PadCorner");
    if (shape == 2 || corner != 0) out.attribute("Corner", corner);
    if (!terminal && (!source.boolean("SurfacePad") || source.number("PadShape_X") != 0 || source.number("PadShape_Y") != 0))
        point({(reflect ? -1. : 1.) * source.number("PadShape_X"), source.number("PadShape_Y")}, "XOff", "YOff");
    if (!projection) rows(source, terminal ? "ShapePoints" : individual(source) ? "PadPoints_New" : "PadPoints", reflect);
    else if (!projection->points.empty()) {
        out.begin("Points");
        for (const auto vertex : projection->points) {
            out.begin(pad_point_element_);
            point(vertex);
            out.end();
        }
        out.end();
    }
}
void XmlFootprintOutput::pad_style(const Record& source, std::string_view name, const SchematicPadProjection* projection,
                                    bool reflect, bool implicit_top_side) {
    const bool surface = source.boolean("SurfacePad");
    out.begin("PadStyle"); out.attribute("Name", name); out.attribute("Type", surface ? "Surface" : "Through");
    if (!implicit_top_side) out.attribute("Side", detail::optional_boolean(source, "Sided", false) ? "Bottom" : "Top");
    const auto hole_type = source.integer("PadHoleType");
    const auto hole = source.number("PadHole"), hole_height = source.number("PadHoleH");
    const bool round_fiducial = standalone_ && surface && hole_type == 0 &&
        source.integer(individual(source) ? "PadShape_New" : "PadShape") == 20;
    constexpr std::string_view holes[]{"Round", "Obround"};
    const bool unset_schematic_drill = schematic_version_ && surface && hole == -1. && hole_height == -1.
        && source.integer(individual(source) ? "PadShape_New" : "PadShape") != 20;
    if (!round_fiducial && (!unset_schematic_drill || hole_type != 0))
        out.attribute("HoleType", xml_label(hole_type, holes));
    if (!unset_schematic_drill) {
        out.attribute("Hole", scale.from_shared(hole));
        if (!round_fiducial || hole_height != hole) out.attribute("HoleH", scale.from_shared(hole_height));
    }
    out.begin("MainStack"); stack(source, false, projection, reflect); out.end();
    if (source.child_count("PadTerminal")) {
        out.begin("Terminals"); for (const auto& terminal : source.children("PadTerminal")) {
            out.begin("Terminal");
            point({(reflect ? -1. : 1.) * terminal.number("X"), terminal.number("Y")});
            out.attribute("Angle", terminal_coordinate(terminal, "Angle", reflect, implicit_top_side && reflect));
            stack(terminal, true, nullptr, reflect);
            out.end();
        } out.end();
    }
    write_xml_pad_mask(out, source, scale, false, reflect, implicit_top_side && reflect);
    out.end();
}

void write_xml_pad_mask(xml::Writer& out, const Record& source, LengthScale scale, bool placed_override, bool reflect, bool swap_sides) {
    const auto swell = source.number("CustomSwell_New"), shrink = source.number("CustomShrink_New");
    const bool default_settings = default_mask_paste_settings(source);
    if (default_settings && swell == -1000. && shrink == -1000.) return;

    out.begin("MaskPaste");
    // A placed via overlays supplied fields on the default pad. A style's
    // present MaskPaste block defines its segmentation lengths directly.
    if (!placed_override || !default_settings) {
        const auto states = style_integers(source, swap_sides);
        const std::string_view mask_names[]{"TopMask", "BotMask", "TopPaste", "BotPaste"};
        for (std::size_t i = 0; i < 4; ++i) if (placed_override || states[i+2] > 0)
            out.attribute(mask_names[i], xml_label(states[i+2], i < 2 ? std::span<const std::string_view>{mask_states} : std::span<const std::string_view>{paste_states}));
        out.attribute("Segment_Percent", source.number("PadMask_Percent"));
        for (const auto& field : xml_pad_segment_lengths)
            out.attribute(field.attribute, scale.from_shared(source.number(field.field)));
    }
    if (swell != -1000.) out.attribute("CustomSwell", scale.from_shared(swell));
    if (shrink != -1000.) out.attribute("CustomShrink", scale.from_shared(shrink));
    constexpr std::string_view segment_tags[]{"TopSegments", "BotSegments"};
    std::string_view segment_fields[]{"PadMask_TopSegments", "PadMask_BotSegments"};
    if (swap_sides) std::swap(segment_fields[0], segment_fields[1]);
    for (std::size_t index = 0; index < std::size(segment_tags); ++index) {
        const auto own = segment_fields[index];
        const auto elements = source.child_count(own) ? source.child(own).children("pt") : std::vector<Record>{};
        if (elements.empty()) continue;
        out.begin(segment_tags[index]);
        for (const auto& segment : elements) {
            const auto a = scale.xml_point({style_coordinate(segment, "X1", reflect), segment.number("Y1")});
            const auto b = scale.xml_point({style_coordinate(segment, "X2", reflect), segment.number("Y2")});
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
    if (!source.child_count("Category")) return;
    out.begin("Categories");
    for (const auto& category : source.children("Category")) {
        out.begin("Category");
        attr(category, key_name, "Index");
        field(category, "Name");
        out.begin("Types");
        for (const auto& type : category.children("Type")) {
            out.begin("Type");
            attr(type, key_name, "Index");
            field(type, "Name");
            out.begin("SubTypes");
            for (const auto& subtype : type.children("Subtype")) {
                out.begin("SubType");
                attr(subtype, key_name, "Index");
                field(subtype, "Name");
                out.end();
            }
            out.end();
            out.end();
        }
        out.end();
        out.end();
    }
    out.end();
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
    const bool catalogue_by_name = logical && catalogue_by_name_;
    bool adapted = catalogue_by_name && (std::holds_alternative<UnresolvedReference>(source.get("Category"))
        || (name.empty() && (index >= 0 || !kinds.empty())));
    if (!kinds.empty()) {
        out.begin("CategoryTypes");
        for (const auto& kind : kinds) {
            out.begin("CategoryType");
            out.begin("Type"); attr(kind, "Index", "TypeIndex"); out.text(kind.text("Type")); out.end();
            if (!kind.text("SubType").empty() || kind.integer("SubTypeIndex") >= 0) {
                out.begin("SubType"); attr(kind, "Index", "SubTypeIndex"); out.text(kind.text("SubType")); out.end();
            }
            if (catalogue_by_name) adapted |= std::holds_alternative<UnresolvedReference>(kind.get("TypeDefinition"))
                || std::holds_alternative<UnresolvedReference>(kind.get("SubTypeDefinition"));
            out.end();
        }
        out.end();
    }
    out.end();
    if (adapted) notices.add(prefix == "Pattern_" ? "catalogue-selection-by-name" : "library-catalogue-selection",
        "The receiving XML profile resolves classifications by category name.", source,
        "the XML keeps the saved selectors; the receiving editor may change them or omit unnamed classifications");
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
    const bool unresolved = std::holds_alternative<UnresolvedReference>(source.get(role));
    if (unresolved && group >= 0 && std::ranges::find(keys.groups, group) != keys.groups.end()) {
        notices.add("unresolved-local-reference", "An unavailable group exports as unassigned.",
            source, "The original selector remains available in the model.");
        return;
    }
    if (group >= 0) out.attribute("Group", group);
    if (unresolved) notices.add("unresolved-local-reference", "XML retains an unavailable local selection.", source,
        "missing keys remain unassigned; allocated keys avoid unrelated targets");
}
void XmlFootprintOutput::omitted_drawing_lines(const Record& source, std::span<const Record> lines, bool geometric) {
    if (pcb_ && geometric && lines.size() == 1 && lines.front().text("Text").empty()) {
        notices.add("pcb-geometric-empty-line", "DIPXML omits an empty drawing compatibility line.", source,
            "the drawing geometry is retained", Severity::info);
    } else {
        notices.add("non-text-drawing-content", "XML omits text on a geometric drawing.", source,
            "source text remains editable");
    }
}

void XmlFootprintOutput::drawing(const Record& source, std::int64_t key, const XmlFootprintKeys& keys) {
    const auto type = source.integer("Type");
    if (type < 0 || (type == 0 && !standalone_)) throw std::invalid_argument("inactive XML drawing");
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
    const auto association = source.get("Pad");
    const auto selected = xml_selection(source, "Pad", keys.objects[0]);
    if (schematic_version_ && profile.drawing_pad_links && selected < 0 && std::holds_alternative<Record>(association))
        throw ReferenceError("DCHXML drawing targets an omitted pad at " + source.path());
    if (profile.drawing_pad_links) {
        if (selected >= 0) out.attribute("PadId", std::holds_alternative<Record>(association)
            ? selected : unavailable_pad_selection(source, keys, selected));
    }
    else if (selected >= 0) notices.add(schematic_version_ ? "shape-pad-id" : "drawing-pad-reference",
        "This XML revision omits drawing-to-pad associations.", source, "source association remains editable");
    if (std::holds_alternative<UnresolvedReference>(association)) notices.add("unresolved-local-reference", "XML retains an unavailable local selection.", source, "missing keys remain unassigned");
    const auto lines = children_if(source, "TextLine", "pt");
    const bool bound_template = type == 7 && scope_ == XmlFootprintScope::pcb_placement
        && (!pcb_bound_marking_property(source.integer("TextShow")).name.empty()
            || std::holds_alternative<Record>(source.get("UserField")));
    if (bound_template) {
        // A shared template takes the text from each placement when loaded.
        out.begin("Lines"); field("Item", u""); out.end();
    } else if (type == 7 && !lines.empty()) {
        out.begin(schematic_version_ >= 47 ? "TextLines" : "Lines");
        for (const auto& line : lines) field(line, schematic_version_ >= 47 ? "TextLine" : "Item", "Text");
        out.end();
    }
    else if (!lines.empty()) omitted_drawing_lines(source, lines, type < std::ssize(drawing_types));
    const auto points = children_if(source, "Points_New", "pt");
    if (!points.empty()) {
        const bool named_points = schematic_version_ >= 47 ||
            (scope_ == XmlFootprintScope::library && (profile.version == "4.9.5.0" || profile.current_fields));
        const auto element = pcb_ ? pcb_xml_labels::drawing_vertex_element(profile.version) : (named_points ? "Point" : "Item");
        out.begin("Points");
        for (const auto& p : points) {
            out.begin(element);
            footprint_position(p.number("X"), p.number("Y"));
            out.end();
        }
        out.end();
    }
    out.end();
}
void XmlFootprintOutput::dimension(const Record& source, const XmlFootprintKeys& keys) {
    if (!source.boolean("Enabled")) throw std::invalid_argument("inactive XML dimension");
    constexpr std::string_view types[]{"Horizontal", "Vertical", "Free", "Radius", "Pointer"};
    constexpr std::string_view modes[]{"Pad", "Shape", "Hole", "Terminal"};
    constexpr std::string_view units[]{"Common", "inch", "mil", "mm"};
    out.begin("Dimension"); attr(source, "Locked"); out.attribute("Type", xml_label(source.integer("Type"), types));
    for (const auto side : {"1", "2"}) {
        auto values = keys.endpoint(source, side);
        const auto unresolved = std::holds_alternative<UnresolvedReference>(source.get("Attachment"+std::string(side)));
        if (values[0] == 0 && unresolved) values[2] = unavailable_pad_selection(source, keys, values[2]);
        if (scope_ == XmlFootprintScope::library && values[0] == 3 && unresolved &&
                !source.target("AttachmentContainer"+std::string(side)))
            values[1] = unavailable_pad_selection(source, keys, values[1]);
        out.attribute("Connected"+std::string(side), xml_label(values[0], modes,
            schematic_version_ && schematic_version_ < 52 ? "" : "None"));
        std::size_t at = 1; for (const auto name : {"Object", "SubObject", "Point"}) out.attribute(std::string(name)+side, values[at++]);
        if (unresolved) notices.add("unresolved-local-reference", "XML retains an unavailable dimension selection.", source, "source selector and geometry remain editable");
    }
    out.attribute("Layer", xml_label(source.integer("Layer"), layers));
    for (const auto suffix : {"1", "2", "D"}) {
        const auto x = "X"+std::string(suffix), y = "Y"+std::string(suffix);
        footprint_position(source.number(x), source.number(y), x, y);
    }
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
        std::optional<std::string_view> key, const XmlCatalogueOutput* catalogue, bool with_dimensions,
        const PcbFootprintComparison* comparison) {
    const auto& use = uses_.at(index);
    const auto& p = use.pattern;
    scope_ = use.scope;
    reflect_ = use.reflect;
    comparison_ = comparison;
    const bool placed = scope_ == XmlFootprintScope::pcb_placement, pcb_cache = scope_ == XmlFootprintScope::pcb_cache;
    const auto projection = standalone_ ? standalone_xml_footprint_projection(key.has_value()) : PhysicalProjection{};
    frame = schematic_version_ || placed || pcb_cache ? use.frame
        : library_frame(p, projection, standalone_ ? scale : LengthScale{});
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
    if (with_dimensions) {
        out.attribute("Width", scale.from_shared(frame.width));
        out.attribute("Height", scale.from_shared(frame.height));
    }
    for (const auto suffix : {"1", "2", "3"}) out.attribute("Float"+std::string(suffix), scale.from_shared(p.number("Spacing"+std::string(suffix))));
    attr(p, "Int1", "Number1"); attr(p, "Int2", "Number2");
    if (p.has("RefDes") && (scope_ != XmlFootprintScope::library || !p.text("RefDes").empty())) attr(p, "RefDes");
    const bool omit_empty_name = standalone_ && !key && profile.version == "4.3.0.5" && p.text("Name").empty();
    if (!omit_empty_name) field(p, "Name");
    if (!schematic_version_ && p.has("Value")) field(p, "Value");
    constexpr auto manufacturer = std::pair{"Manufacturer", "Pattern_Manufacturer"};
    constexpr auto datasheet = std::pair{"Datasheet", "Datasheet"};
    const auto placement = placed ? p.parent() : std::nullopt;
    bool replaced_footprint_metadata = false;
    for (const auto [name, own] : {std::pair{"Name_Description", "Name_Description"}, {"Name_Unique", "Name_Unique"},
            standalone_ ? manufacturer : datasheet, standalone_ ? datasheet : manufacturer}) {
        const auto footprint_text = std::get<std::u16string>(p.get(own, u""));
        if (placement && (name == std::string_view{"Manufacturer"} || name == std::string_view{"Datasheet"})
                && placement->has(name)) {
            const auto text = placement->text(name);
            if (!text.empty()) field(name, text);
            replaced_footprint_metadata |= !footprint_text.empty() && text != footprint_text;
        } else if (!footprint_text.empty()) field(name, footprint_text);
    }
    if (replaced_footprint_metadata)
        notices.add("placed-pattern-metadata", "DIPXML writes the placed component's manufacturer and datasheet on its selected template.",
            p, "The source footprint retains its independent values.");
    const auto write_category = [&] {
        if (catalogue) catalogue->reference(out, p);
        else {
            // Older Component Editors may give a later unclassified template key 0 when
            // the field is missing. A standalone pattern library needs no sentinel.
            const bool legacy_empty = !profile.current_fields && !schematic_version_ && (!standalone_ || key);
            category(p, "Pattern_", !key && !schematic_version_, legacy_empty);
        }
    };
    if (pcb_) write_category();
    const auto possible = children_if(p, "PossibleNames", "PossibleName");
    if (!possible.empty()) { out.begin("PossibleNames"); for (const auto& row : possible) field(row, "PossibleName", "Name"); out.end(); }
    if (!pcb_) write_category();
    out.begin("Origin"); footprint_position(p.number("OriginX"), p.number("OriginY")); attr(p, "Cross", "OriginCross"); attr(p, "Circle", "OriginCircle");
    out.attribute("Common", xml_label(p.integer("OriginCommon"), origin)); out.attribute("Courtyard", xml_label(p.integer("OriginCourtyard"), courtyard)); out.end();
    if (!p.text("RecoveryCode").empty() || !p.boolean("RecoveryCode_Generator") || !p.boolean("RecoveryCode_Model")) {
        out.begin("RecoveryCode"); attr(p, "Generator", "RecoveryCode_Generator"); attr(p, "Model", "RecoveryCode_Model"); out.text(p.text("RecoveryCode")); out.end();
    }
    const auto local_groups = children_if(p, "Pattern_Groups", "pt");
    if (!local_groups.empty()) { out.begin("Groups"); for (const auto& group : local_groups) {
        if (!group.boolean("Enabled")) {
            if (standalone_ && notices.enabled()) {
                const auto position = group.get("Position", Null{});
                const auto* coordinates = std::get_if<Tuple>(&position);
                const bool saved = coordinates && std::ranges::any_of(*coordinates, [](const Value& axis) {
                    return !std::holds_alternative<Null>(axis);
                });
                notices.add("inactive-footprint-group", "This output omits a disabled footprint group.", group,
                            saved ? "The group's stored position remains editable in the source."
                                  : "The disabled group has no stored position.",
                            saved ? Severity::warning : Severity::info);
            }
            continue;
        }
        out.begin(schematic_version_ || pcb_cache ? "Item" : "Group");
        if (profile.current_fields && !schematic_version_ && !pcb_cache) out.attribute("Enabled", true);
        out.attribute(pcb_cache ? "Number" : "Id", keys.groups.at(group.ordinal()));
        if (schematic_version_ || pcb_cache) point({group.number("X"), group.number("Y")});
        else if (const auto position = footprint_group_position(group)) footprint_position(position->x, position->y);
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
    if (p.child_count("Suppliers")) {
        const auto supplier = p.child("Suppliers");
        out.begin("Suppliers");
        for (const auto name : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"}) field(supplier, name);
        out.end();
        report_supplier_omissions(notices, supplier);
    }
    const bool first_pattern = standalone_ && !key && index == 0;
    const bool legacy_component = standalone_ && key && !profile.current_fields;
    const auto report_main_shape = [&](const Record& owner, const char* field, bool pad) {
        if (owner.integer(field) != legacy_main_pad_shape) return;
        if (pcb_) {
            notices.add("xml-unnamed-pad-shape", "DIPXML exports main pad shape code 10 as an ellipse.",
                owner, "The original shape code remains editable in the source document.");
        } else if (first_pattern || (legacy_component && pad)) {
            notices.add("xml-pad-shape-editor-fallback", first_pattern
                ? "Pattern Editor can load main pad shape code 10 on the first LIBXML footprint as an ellipse."
                : "This Component Editor version loads main pad shape code 10 on a physical pad as an ellipse.",
                owner, "The XML still contains the original shape code.");
        }
    };
    out.begin("DefPad"); out.attribute("Style", style_key(use.default_style)); out.end();
    if (pcb_ || first_pattern) report_main_shape(p, "PadShape", false);
    const auto has_saved_members = [&](std::size_t section) {
        return std::ranges::any_of(keys.objects[section], [](auto id) { return id >= 0; });
    };
    bool changed_default_style = false;
    const bool saved_pads = has_saved_members(0);
    if (saved_pads) out.begin("Pads");
    std::size_t at = 0;
    for (const auto& pad : children_if(p, "Pads", "Pad")) {
        const auto key = keys.objects[0][at];
        const auto& view = use.pads[at++];
        if (key < 0) continue;
        if (pcb_ || first_pattern || legacy_component) report_main_shape(pad, "PadShape_New", true);
        out.begin("Pad"); out.attribute("Id", key); out.attribute("Style", style_key(view.style));
        const auto angle = pad.number("PadAngle");
        out.attribute("Angle", reflect_ ? reflected_footprint_angle(angle) : angle); attr(pad, "Locked"); out.attribute("Side", pad.boolean("Sided") ? "Bottom" : "Top");
        if (profile.current_fields) out.attribute("DefStyle", view.standard);
        else if ((scope_ == XmlFootprintScope::library || pcb_cache)
                && (view.style == use.default_style) != view.standard)
            changed_default_style = true;
        footprint_position(view.anchor.x, view.anchor.y); group_selection(pad, keys);
        if (view.generated_via_number) field("Number", u"1");
        else {
            field(pad, "Number", "StringNumber");
            if (!pad.text("Name").empty()) field(pad, "Note", "Name");
        }
        out.end();
    }
    if (saved_pads) out.end();
    if (changed_default_style)
        notices.add("pad-standard-style", "This XML version cannot carry the independent default-style choice for some pads in this footprint.",
            p, "The selected pad styles retain the saved pad geometry.");
    const bool saved_shapes = has_saved_members(1);
    if (saved_shapes) out.begin("Shapes");
    at = 0;
    for (const auto& shape : children_if(p, "Shapes", "Shape")) {
        const auto key = keys.objects[1][at++];
        if (key >= 0) drawing(shape, key, keys);
        else if (placed) notices.add("generated-marking-geometry", "XML omits calculated footprint markings.", shape,
            "The receiving editor can regenerate the geometry.", Severity::info);
    }
    if (saved_shapes) out.end();
    const bool saved_holes = has_saved_members(2);
    if (saved_holes) out.begin("Holes");
    at = 0;
    for (const auto& hole : children_if(p, "Holes", "Hole")) {
        const auto key = keys.objects[2][at++];
        if (key < 0) {
            if (standalone_ && !hole.boolean("Enabled"))
                notices.add("inactive-footprint-hole", "This output omits a disabled footprint hole.", hole,
                            "The source hole remains editable.");
            continue;
        }
        if (!hole.boolean("Enabled")) throw std::invalid_argument("inactive XML hole");
        out.begin("Hole"); out.attribute("Id", key); attr(hole, "Locked"); footprint_position(hole.number("X"), hole.number("Y"));
        out.attribute("Diam", scale.from_shared(hole.number("Diam"))); out.attribute("HoleDiam", scale.from_shared(hole.number("HoleDiam"))); group_selection(hole, keys); out.end();
    }
    if (saved_holes) out.end();
    const auto dimensions = children_if(p, "Dimensions", "Dimension");
    const bool saved_dimensions = std::ranges::any_of(dimensions, [](const Record& d) {
        return d.boolean("Enabled");
    });
    if (saved_dimensions) out.begin("Dimensions");
    for (const auto& d : dimensions)
        if (d.boolean("Enabled")) dimension(d, keys);
        else if (standalone_ || pcb_) notices.add("inactive-footprint-dimension", "This output omits a disabled footprint dimension.", d,
                                         "The source dimension remains editable.");
        else notices.add("inactive-library-records", "DCHXML omits an inactive footprint dimension.", d, "source dimension remains editable");
    if (saved_dimensions) out.end();
    if (p.child_count("Model3D")) model(p, use.model_path);
    out.end();
    comparison_ = nullptr;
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
      layout((options.text_layout ? *options.text_layout : text::Layout{}).with_default_vector(
          profile.current_fields ? text::VectorProfile::current : text::VectorProfile::earlier)),
      styles_(std::make_unique<Styles>()), schematic_version_(schematic_version),
      standalone_(format == "elixml" || format == "libxml"),
      catalogue_by_name_(standalone_ && pattern_xml_profile(profile.version).catalogue_by_name),
      pcb_(format == "dipxml"),
      pad_point_element_(schematic_version_ >= 47 ||
          (standalone_ && (profile.version == "4.9.5.0" || profile.current_fields))
          ? "Point" : "Item") {}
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

std::size_t XmlFootprintOutput::include(const Record& pattern, XmlFootprintScope scope) {
    const bool implicit_top_side = scope == XmlFootprintScope::library && profile.current_fields;
    const bool default_top = implicit_top_side && !optional_boolean(pattern, "Sided", false);
    const bool share_symmetric_sides = standalone_ && profile.version == "4.3.0.5";
    Use use{pattern, styles_->include(pattern, {}, nullptr, false, default_top), {}};
    use.scope = scope;
    for (const auto& pad : children_if(pattern, "Pads", "Pad")) {
        const auto standard = pad.boolean("Standard");
        const auto excluded = !profile.current_fields && !standard ? std::optional{use.default_style} : std::nullopt;
        // The pad row carries its own Side. Older XML uses the style key
        // for membership, even when the pad overrides the default side.
        const bool reflect = implicit_top_side && pad.boolean("Sided");
        const auto side = scope == XmlFootprintScope::library ? StyleSide::orient : StyleSide::ignore;
        const auto style = !profile.current_fields && standard && same_style(pad, nullptr, pattern, nullptr, side)
            ? use.default_style : styles_->include(pad, excluded, nullptr, reflect, implicit_top_side, share_symmetric_sides);
        use.pads.push_back({style, {pad.number("X"), pad.number("Y")}, standard});
    }
    uses_.push_back(std::move(use));
    return uses_.size() - 1;
}

void XmlFootprintOutput::report_project_hole_omissions(const Record& pattern) {
    if (!notices.enabled()) return;
    const auto holes = children_if(pattern, "Holes", "Hole");
    for (const auto& hole : holes) {
        if (hole.boolean("Enabled")) {
            if (schematic_version_ && !schematic_emits(hole, holes.size()))
                notices.add("schematic-boundary-hole", "DCHXML omits an enabled hole in a reserved footprint slot.",
                    hole, "Its saved values remain available in the source.", Severity::info);
            continue;
        }
        const auto group = hole.get(schematic_version_ ? "GroupRef" : "Group");
        const auto* key = std::get_if<std::int64_t>(&group);
        const bool grouped = key ? *key >= 0 : !std::holds_alternative<Null>(group);
        if (grouped || hole.boolean("Locked") || hole.number("X") != 0. || hole.number("Y") != 0.
                || hole.number("Diam") != 0. || hole.number("HoleDiam") != 0.)
            notices.add("inactive-footprint-hole", "XML omits a disabled footprint hole with stored settings.",
                hole, "The source hole remains editable.");
    }
}

std::size_t XmlFootprintOutput::include_pcb_cache(const Record& pattern) {
    report_project_hole_omissions(pattern);
    const auto index = include(pattern, XmlFootprintScope::pcb_cache);
    uses_[index].frame = {{}, pattern.number("Width"), pattern.number("Height")};
    return index;
}

std::size_t XmlFootprintOutput::include_pcb_placement(const Record& pattern, bool reflect, std::int64_t placement_kind) {
    report_project_hole_omissions(pattern);
    Use use{pattern, styles_->include(pattern), {}};
    use.frame = {{0., 0.}, pattern.number("Width"), pattern.number("Height")};
    if (placement_kind == 15) {
        const auto holes = children_if(pattern, "Holes", "Hole");
        const auto hole = std::ranges::find_if(holes, [](const auto& row) { return row.boolean("Enabled"); });
        if (hole != holes.end()) use.frame.width = use.frame.height = hole->number("Diam");
    }
    use.scope = XmlFootprintScope::pcb_placement;
    use.reflect = reflect;
    // Older PCB XML initializes static via pads as custom on reopen. A second
    // equal style key cannot encode a different inheritance choice for them.
    const bool uses_style_membership = !profile.current_fields && placement_kind != static_via_type;
    for (const auto& pad : children_if(pattern, "Pads", "Pad")) {
        const bool standard = pad.boolean("Standard");
        if (uses_style_membership && pad.integer("PadShape_New") != 20 && notices.enabled()) {
            const bool inherited = matches_pad_defaults(pattern, pad, reflect != pad.boolean("Sided"));
            if (inherited != standard)
                notices.add("pad-style-inheritance", "Destination derives placed pad inheritance from its physical settings.",
                    pad, "Use current DIPXML or DIP to retain the independent inheritance choice.");
        }
        const auto excluded = uses_style_membership && !standard ? std::optional{use.default_style} : std::nullopt;
        const bool generated_number = placement_kind == static_via_type && static_via_uses_generated_pad_number(pad);
        use.pads.push_back({styles_->include(pad, excluded, nullptr, reflect),
            {pad.number("X"), pad.number("Y")}, standard, generated_number});
    }
    uses_.push_back(std::move(use));
    return uses_.size() - 1;
}

std::pair<double, double> XmlFootprintOutput::pcb_saved_extents(std::size_t index) const {
    const auto& saved = uses_.at(index).frame;
    return {scale.from_shared(saved.width), scale.from_shared(saved.height)};
}

std::optional<LibraryFrame> XmlFootprintOutput::pcb_footprint_frame(const Record& pattern, std::int64_t kind,
        bool fiducials, const XmlFootprintKeys* wire_keys) const {
    if (kind == static_via_type) return {};
    PhysicalProjection projection;
    if (wire_keys) projection.xml_readback = scale;
    std::optional<geometry::Bounds> body;
    std::size_t section = 0;
    for (const auto name : {"Pads", "Shapes", "Holes"}) {
        for (const auto& member : children_if(pattern, name)) {
            if (wire_keys && wire_keys->objects[section][member.ordinal()] < 0) continue;
            if (member.kind() == "Pad") {
                const auto shape = member.integer("PadShape_New");
                if (!fiducials && kind != 20 && shape == 20) continue;
                // This shape is written as an ellipse. Its decoded envelope
                // cannot be measured from the unprojected shape record.
                if (wire_keys && shape == legacy_main_pad_shape) return {};
                if (std::holds_alternative<Null>(member.get("PadWidth_New")) ||
                    std::holds_alternative<Null>(member.get("PadHeight_New"))) continue;
            }
            if (const auto bounds = footprint_object_bounds(member, projection))
                body = body ? body->united(*bounds) : *bounds;
        }
        ++section;
    }
    if (!body) return {};
    return LibraryFrame{body->center(), body->width() > 0. ? body->width() : .001,
                        body->height() > 0. ? body->height() : .001};
}

std::size_t XmlFootprintOutput::include_schematic(const Record& pattern, const XmlFootprintKeys& keys,
        std::optional<std::u16string> model_path) {
    report_project_hole_omissions(pattern);
    if (notices.enabled()) {
        for (const auto& drawing : children_if(pattern, "Shapes", "Shape")) {
            if (keys.objects[1][drawing.ordinal()] >= 0 || drawing.integer("Type") != 0) continue;
            if (has_nonzero_drawing_points(drawing) || std::ranges::any_of(children_if(drawing, "TextLine", "pt"),
                    [](const Record& line) { return !line.text("Text").empty(); }))
                notices.add("inactive-library-records", "DCHXML omits stored content on an inactive footprint drawing.",
                    drawing, "The inactive drawing and its content remain editable in the source.");
        }
    }
    const SchematicFootprintProjection selection(pattern, true, SchematicOutputRecords{});
    Use use{pattern, styles_->include(pattern), {}, selection.frame, std::move(model_path), XmlFootprintScope::schematic};
    const auto owner = pattern.parent();
    const bool report_cached_pads = notices.enabled() && owner && owner->type() == "LibraryDefinition";
    use.pads.reserve(selection.pads.size());
    for (std::size_t i = 0; i < selection.pads.size(); ++i) {
        const auto& pad = selection.pads[i];
        if (keys.objects.front()[i] < 0) {
            if (pad.child_count("PadTerminal"))
                notices.add("inactive-pad-terminals", "DCHXML omits the terminals on this inactive pad.",
                    pad, "The source pad and its terminal geometry remain editable.");
            if (report_cached_pads && !empty_inactive_cached_pad(pad, i == 0 || i + 1 == selection.pads.size()))
                notices.add("inactive-cached-pad", "DCHXML omits saved data on this inactive cached pad.",
                    pad, "The inactive pad remains editable in the source.");
            use.pads.push_back({});
            continue;
        }
        auto view = selection.pad(i);
        auto style = use.default_style;
        if (!view.standard || !same_style(pad, &view, pattern, nullptr, StyleSide::ignore)) {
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

void XmlFootprintOutput::include_named_pad_style(const Record& style) { styles_->include_named(style); }

std::string XmlFootprintOutput::style_key(std::size_t index) const {
    return styles_->generated_name(index);
}

void XmlFootprintOutput::pad_styles() {
    out.begin("PadStyles");
    // Named resources remain independent of the copies used by physical pads.
    for (const auto& style : styles_->declared) pad_style(style, unicode::to_utf8(style.text("Name")), nullptr, false);
    for (std::size_t index = 0; index < styles_->sources.size(); ++index) {
        const auto& style = styles_->sources[index];
        pad_style(style.source, style_key(index), style.projection.get(), style.reflect, style.implicit_top_side);
    }
    out.end();
}

void XmlFootprintOutput::standalone_patterns() {
    out.begin("Patterns");
    for (std::size_t index = 0; index < uses_.size(); ++index) {
        const auto& pattern = uses_[index].pattern;
        XmlFootprintKeys keys(pattern);
        if (!profile.current_fields) {
            // The older Pattern Editors only load group keys below the
            // emitted group count. Allocate consecutive keys for live groups.
            std::int64_t key = 0;
            for (const auto& group : children_if(pattern, "Pattern_Groups", "pt"))
                keys.groups[group.ordinal()] = group.boolean("Enabled") ? key++ : -1;
        }
        footprint(index, keys);
    }
    out.end();
}

} // namespace diptrace::detail
