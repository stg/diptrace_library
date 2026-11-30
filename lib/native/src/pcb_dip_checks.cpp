#include "pcb_dip_lookup.hpp"
#include "pcb_import.hpp"
#include "pcb_dip_encoder.hpp"
#include "pcb_dip_wire.hpp"

#include <diptrace/validation.hpp>
#include <algorithm>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;
using Domain = PcbCheckDomain;

struct Side { const char* target; const char* scope; const char* mode; };
constexpr std::array sides{Side{"Target1", "TargetScope1", "ObjectType1"}, Side{"Target2", "TargetScope2", "ObjectType2"}};
constexpr std::array selector_names{"Object", "SubObject", "Point", "ExtObject"};

template<class Parent>
std::optional<Record> ancestor(Record row, unsigned depth, const Parent& parent) {
    for (; depth; --depth) {
        const auto owner = parent(row);
        if (!owner) return {};
        row = *owner;
    }
    return row;
}

std::int64_t ordinal(const std::optional<Record>& row) {
    return row ? static_cast<std::int64_t>(row->ordinal()) : -1;
}

std::size_t scoped_prefix(std::string_view type) {
    return type == "PcbTrace" || type == "PcbPairSegment" ? 2 : 1;
}

bool enabled(const ValidationView& view, const Record& row) {
    return !view.has(row, "Enabled") || view.boolean(row, "Enabled");
}

bool length_owner(const ValidationView& view, const Record& policy) {
    const auto parent = view.parent(policy);
    if (!parent) return false;
    if (policy.type() == "PcbLengthRule") return parent->type() == "PcbLengthRules";
    return policy.type() == "PcbClassLengthResults" && parent->type() == "PcbNetClass"
        && view.has(*parent, "CheckLength") && view.boolean(*parent, "CheckLength");
}

bool compatible(const ValidationView& view, const Record& target, Domain kind) {
    const auto parent = [&](const Record& row) { return view.parent(row); };
    const auto enabled_owner = [&](unsigned levels, std::string_view type) {
        const auto owner = ancestor(target, levels, parent);
        return owner && owner->type() == type && enabled(view, *owner);
    };
    const auto type = target.type();
    switch (kind) {
    case Domain::trace:
        return (type == "PcbTrace" && enabled_owner(2, "PcbNet")) ||
            (type == "PcbTracePoint" && enabled_owner(4, "PcbNet") && enabled_owner(2, "PcbTrace"));
    case Domain::outline:
        return type == "Board" || type == "PcbOutlinePoint";
    case Domain::drawing:
        return (type == "PcbBoardDrawing" || type == "PcbComponent") && enabled(view, target);
    case Domain::pad:
        return type == "PcbPad" && enabled_owner(3, "PcbComponent");
    case Domain::hole:
        return type == "Hole" && enabled(view, target) && enabled_owner(3, "PcbComponent");
    case Domain::pour:
        return type == "PcbCopperPour" && enabled(view, target);
    case Domain::teardrop:
        return type == "PcbTeardrop" && enabled_owner(2, "PcbNet");
    case Domain::center:
        return type == "PcbPairCenter" && enabled_owner(4, "PcbDifferentialPair");
    case Domain::length:
        if (type == "PcbLengthConnection")
            if (const auto policy = ancestor(target, 2, parent)) return length_owner(view, *policy);
        return false;
    default:
        return false;
    }
}

bool compatible_scope(const ValidationView& view, const Record& scope, Domain kind) {
    switch (kind) {
    case Domain::trace: case Domain::teardrop:
        return (scope.type() == "PcbNet" && enabled(view, scope)) || (kind == Domain::trace && compatible(view, scope, kind));
    case Domain::center:
        if (scope.type() == "PcbDifferentialPair") return enabled(view, scope);
        if (scope.type() == "PcbPairSegment")
            if (const auto pair = ancestor(scope, 2, [&](const Record& row) { return view.parent(row); }))
                return pair->type() == "PcbDifferentialPair" && enabled(view, *pair);
        return false;
    case Domain::length:
        return length_owner(view, scope);
    default:
        return false;
    }
}

void validate_side(const ValidationView& view, const Record& result, const Side& side) {
    const auto selected = view.get(result, side.target);
    const auto scope = view.target(result, side.scope);
    const auto proposed_mode = view.has(result, side.mode) ? view.integer(result, side.mode) : -1;
    const auto kind = pcb_check_domain(proposed_mode);
    if (const auto target = std::get_if<Record>(&selected)) {
        if (scope || !compatible(view, *target, kind)) throw ReferenceError("design-check target does not match its object type");
    } else if (const auto unresolved = std::get_if<UnresolvedReference>(&selected)) {
        if (kind == Domain::none || kind == Domain::invalid || (scope && !compatible_scope(view, *scope, kind)))
            throw ReferenceError("unavailable design-check target has an incompatible scope");
        if (result.has(side.mode) && result.integer(side.mode) != proposed_mode)
            throw ReferenceError("resolve or clear the unavailable check target before changing its object type");
        for (const auto& item : unresolved->selector)
            if (std::ranges::find(selector_names, item.name) == selector_names.end() ||
                !std::holds_alternative<std::int64_t>(item.value))
                throw ReferenceError("invalid design-check selector");
            else if (scope && (item.name == "Object" || (scoped_prefix(scope->type()) == 2 && item.name == "SubObject")))
                throw ReferenceError("unavailable check must derive its scope selectors from the current identity");
    } else if (scope) throw ReferenceError("design-check scope requires an unavailable target");
}

std::int64_t length_position(const Record& board, Record policy) {
    if (policy.type() == "PcbClassLengthResults") policy = *policy.parent();
    std::int64_t index = 0;
    if (board.child_count("NetClasses"))
        for (const auto& candidate : board.child("NetClasses").children("NetClass"))
            if (std::get<bool>(candidate.get("CheckLength", false))) {
                if (candidate == policy) return index;
                ++index;
            }
    return policy.type() == "PcbLengthRule" ? index + static_cast<std::int64_t>(policy.ordinal()) : -1;
}

DipCheckTarget current_selectors(const Record& board, const Record& target, const PcbOutputOrder* output = nullptr) {
    const auto parent = [](const Record& row) { return row.parent(); };
    const auto type = target.type();
    if (type == "PcbPad" || type == "Hole")
        return {ordinal(ancestor(target, 3, parent)), ordinal(target), -1, -1};
    if (type == "PcbTrace" || type == "PcbTracePoint") {
        const auto trace = type == "PcbTrace" ? target : *ancestor(target, 2, parent);
        return {ordinal(ancestor(trace, 2, parent)), ordinal(trace), type == "PcbTracePoint" ? ordinal(target) : -1, -1};
    }
    if (type == "PcbBoardDrawing" || type == "PcbCopperPour") return {ordinal(target), -1, -1, -1};
    if (type == "PcbComponent") return {-1, -1, -1, ordinal(target)};
    if (type == "PcbTeardrop") return {ordinal(ancestor(target, 2, parent)), ordinal(target), -1, -1};
    if (type == "PcbPairCenter") return {ordinal(ancestor(target, 4, parent)), ordinal(ancestor(target, 2, parent)), ordinal(target), -1};
    if (type == "PcbLengthConnection") {
        const auto policy = *ancestor(target, 2, parent);
        const auto saved = output ? output->length_policy_number(policy) : length_position(board, policy);
        return {saved, ordinal(target), -1, -1};
    }
    if (type == "PcbOutlinePoint") return {-1, -1, ordinal(target), -1};
    return {-1, -1, -1, -1};
}

DipCheckTarget unresolved_selectors(const Record& board, const std::optional<Record>& scope,
                                     const UnresolvedReference& unresolved, const PcbOutputOrder* output = nullptr) {
    DipCheckTarget result{-1, -1, -1, -1};
    if (scope) {
        const auto parent = [](const Record& row) { return row.parent(); };
        const auto type = scope->type();
        if (type == "PcbNet" || type == "PcbDifferentialPair") result.object = ordinal(scope);
        else if (type == "PcbTrace" || type == "PcbPairSegment") {
            result.object = ordinal(ancestor(*scope, 2, parent));
            result.member = ordinal(scope);
        } else result.object = output ? output->length_policy_number(*scope) : length_position(board, *scope);
    }
    for (const auto& field : unresolved.selector) {
        const auto value = std::get<std::int64_t>(field.value);
        if (field.name == "Object") result.object = value;
        else if (field.name == "SubObject") result.member = value;
        else if (field.name == "Point") result.point = value;
        else if (field.name == "ExtObject") result.extended = value;
    }
    return result;
}

Value check_selector(const Record& result, const ComputedField& field) {
    const auto& side = field.source == sides[0].target ? sides[0] : sides[1];
    const auto selected = result.get(side.target);
    if (std::holds_alternative<Null>(selected)) return std::int64_t{-1};
    const auto board = ancestor(result, 2, [](const Record& record) { return record.parent(); }).value_or(Record{});
    const auto indices = std::holds_alternative<Record>(selected)
        ? current_selectors(board, std::get<Record>(selected))
        : unresolved_selectors(board, result.target(side.scope), std::get<UnresolvedReference>(selected));
    if (field.property == "Object") return indices.object;
    if (field.property == "SubObject") return indices.member;
    if (field.property == "Point") return indices.point;
    return indices.extended;
}

void imported_notice(const Diagnostics& diagnostics, std::string_view format, std::size_t count, std::string rule,
                     std::string text, std::string recovery, Severity severity = Severity::info) {
    if (count && diagnostics.report)
        diagnostics.report->notices.push_back({std::move(rule), std::string(format), std::move(text) + " (" + std::to_string(count) + ").", {},
            std::move(recovery), severity, Operation::import_, diagnostics.file, diagnostics.label});
}
} // namespace

PcbCheckDomain pcb_check_domain(std::int64_t mode) {
    switch (mode) {
    case 0: case 3: case 12: case 16: return PcbCheckDomain::trace;
    case 1: return PcbCheckDomain::outline;
    case 2: case 8: case 14: case 15: case 19: return PcbCheckDomain::drawing;
    case 4: case 6: case 9: case 10: case 13: case 20: return PcbCheckDomain::pad;
    case 5: case 11: return PcbCheckDomain::hole;
    case 7: return PcbCheckDomain::pour;
    case 17: return PcbCheckDomain::center;
    case 18: return PcbCheckDomain::length;
    case 21: return PcbCheckDomain::teardrop;
    case 22: case 23: return PcbCheckDomain::panel_hole;
    case 24: case 25: case 26: case 27: return PcbCheckDomain::paused;
    default: return mode < 0 ? PcbCheckDomain::none : PcbCheckDomain::invalid;
    }
}

std::int64_t pcb_check_from_file(std::int64_t saved) {
    for (const auto& [code, current] : check_object_codes) if (code == saved) return current;
    return saved;
}

void PcbCheckSelection::use_scope(Node parent, std::string_view type) {
    scope = parent;
    prefix = scoped_prefix(type);
}

PcbCheckOutput pcb_check_output(const Record& result, bool first, const PcbOutputOrder& order,
                               const ExportNotices& notices, PcbCheckEncoding encoding) {
    const auto& side = sides[first ? 0 : 1];
    const auto selected = result.get(side.target);
    auto type = optional_integer(result, side.mode, -1);
    const auto kind = pcb_check_domain(type);
    if (kind == Domain::invalid) throw ReferenceError("design-check target domain is unavailable at " + result.path());
    DipCheckTarget keys{-1, -1, -1, -1};
    // The output order supplies length-policy positions. Other selectors
    // already follow their current board records.
    if (const auto* current = std::get_if<Record>(&selected)) {
        keys = current_selectors({}, *current, &order);
        if (encoding == PcbCheckEncoding::binary && (kind == Domain::pad || kind == Domain::hole)) ++keys.member;
    } else if (const auto* missing = std::get_if<UnresolvedReference>(&selected)) {
        keys = unresolved_selectors({}, result.target(side.scope), *missing, &order);
        const auto rule = kind == Domain::paused ? "paused-design-error-targets" :
            kind == Domain::panel_hole ? "generated-panel-hole-targets" : "unresolved-design-error-targets";
        notices.add(rule, "Retained the unavailable check target.", result,
            "The supplied selectors and measurement remain.",
            kind == Domain::paused || kind == Domain::panel_hole ? Severity::info : Severity::warning);
    } else if (kind == Domain::outline) {
        type = -1;
        notices.add("detached-outline-check", "Wrote a detached outline check without a target.", result,
            "The check measurement remains.", Severity::info);
    }
    if (encoding == PcbCheckEncoding::binary)
        for (const auto& [saved, current] : check_object_codes)
            if (type == current) { type = saved; break; }
    return {type, {keys.object, keys.member, keys.point, keys.extended}};
}

std::vector<bool> pcb_check_layer_mask(const Record& check, std::size_t copper_layers, const ExportNotices& notices) {
    const auto layers = pcb_children(check, "Layers", "Layer");
    std::vector<bool> mask(copper_layers, false);
    for (const auto& layer : layers) {
        const auto key = layer.integer("Index");
        if (key < 0) {
            notices.add("empty-design-error-layer", "Omitted an empty check-layer selection.", layer,
                "No layer was associated with this entry.", Severity::info);
            continue;
        }
        if (key >= 1'000'000) throw ReferenceError("PCB check layer index exceeds its supported extent at " + layer.path());
        const auto index = static_cast<std::size_t>(key);
        if (std::holds_alternative<UnresolvedReference>(layer.get("Layer"))) {
            if (index < copper_layers) throw ReferenceError("check layer selection would resolve to a different layer at " + layer.path());
            notices.add("unresolved-design-error-layer", "Retained the unavailable layer index.", layer,
                "The index remains in the saved layer mask.");
        }
        if (index >= mask.size()) mask.resize(index + 1);
        if (mask[index]) throw ReferenceError("duplicate check-layer selection at " + layer.path());
        mask[index] = true;
    }
    return mask;
}

void declare_check_targets(RecordDefinition& row) {
    row.validate = [](const ValidationView& view, const Record& result) {
        for (const auto& side : sides) validate_side(view, result, side);
    };
    constexpr std::array<ReferenceValidation, 2> validators{
        +[](const ValidationView& view, const Record& source, const Record&) { validate_side(view, source, sides[0]); },
        +[](const ValidationView& view, const Record& source, const Record&) { validate_side(view, source, sides[1]); }};
    for (std::size_t i = 0; i < sides.size(); ++i) {
        const auto& side = sides[i];
        row.references.push_back({side.target, {"Board", "PcbOutlinePoint", "PcbPad", "Hole", "PcbTrace",
            "PcbTracePoint", "PcbBoardDrawing", "PcbComponent", "PcbCopperPour", "PcbTeardrop", "PcbPairCenter",
            "PcbLengthConnection"}, "Board", false, {}, validators[i]});
        row.references.push_back({side.scope, {"PcbNet", "PcbTrace", "PcbDifferentialPair", "PcbPairSegment",
            "PcbClassLengthResults", "PcbLengthRule"}, "Board", false, {}, validators[i]});
        for (const auto* name : selector_names)
            row.computed.push_back({name + std::to_string(i + 1), Calculation::function, side.target, name, 0,
                std::int64_t{-1}, check_selector});
    }
}

void validate_unavailable_check_scope(const ValidationView& view, const Record& collection) {
    const auto owner = view.parent(collection);
    if (!owner) return;
    for (const auto& use : view.incoming(*owner)) if (use.source.type() == "PcbDesignError")
        for (const auto& side : sides) if (use.name == side.scope && view.children(collection) != collection.children())
            throw ReferenceError("resolve or clear the unavailable check target before editing its collection");
}

void DipInput::bind_design_checks(const DipPreamble& head, const DipBoardLayout& layout, std::span<DipPlacement> placements,
        std::span<const DipNetSlot> nets, std::span<const DipPourSlot> pours, const DipPairRouting& routing,
        std::span<const DipLengthScope> lengths, const DipSettings& settings, const Diagnostics& diagnostics) {
    if (std::ranges::none_of(settings.results, [](const auto& row) { return row.error.has_value(); })) return;
    const auto offset = input_.position();
    const DipSavedPads pads(placements, offset);
    const DipSavedTraces traces(nets);
    std::unordered_multimap<std::int64_t, const DipPlacement*> by_component;
    std::unordered_map<std::int64_t, const DipNetSlot*> by_net;
    std::unordered_map<std::int64_t, Node> by_drawing, by_pour;
    std::vector<Node> current_components;
    std::vector<const DipPairSlot*> current_pairs;
    for (const auto& place : placements) if (place.component) {
        by_component.emplace(place.key, &place);
        current_components.push_back(*place.component);
    }
    for (const auto& net : nets) if (net.net) by_net.emplace(net.key, &net);
    for (const auto& shape : layout.drawings) if (shape.drawing) by_drawing.emplace(shape.key, *shape.drawing);
    for (const auto& pour : pours) if (pour.pour) by_pour.emplace(pour.key, *pour.pour);
    for (const auto& pair : routing.current) if (pair.pair) current_pairs.push_back(&pair);
    const auto named = [](const auto& index, std::int64_t key) -> std::optional<Node> {
        const auto found = index.find(key);
        return found != index.end() ? std::optional{found->second} : std::nullopt;
    };
    const PcbCheckLookup locate = [&](Domain kind, const DipCheckTarget& saved) {
        PcbCheckSelection result;
        switch (kind) {
        case Domain::pad:
            if (const auto* found = pads.find({saved.object, saved.member})) result.target = found->pad;
            break;
        case Domain::hole: {
            const auto [first, end] = by_component.equal_range(saved.object);
            if (first != end) {
                if (std::next(first) != end) throw wire::ReadError(offset, "ambiguous saved design-check component");
                if (const auto* found = dip_saved_at(first->second->holes, saved.member)) result.target = *found;
            }
            break;
        }
        case Domain::trace:
            if (const auto* found = traces.find(saved.object, saved.member)) {
                result.target = saved.point < 0 ? found->trace : pcb_owned_row(rows_, *found->trace, "Points", "Point", saved.point);
                if (!result.target) result.use_scope(*found->trace, "PcbTrace");
            } else if (const auto net = by_net.find(saved.object); net != by_net.end()) result.use_scope(*net->second->net, "PcbNet");
            break;
        case Domain::drawing:
            if (saved.extended < 0) result.target = named(by_drawing, saved.object);
            else if (const auto* found = dip_saved_at(current_components, saved.extended)) result.target = *found;
            break;
        case Domain::pour:
            result.target = named(by_pour, saved.object);
            break;
        case Domain::outline:
            result.target = saved.point < 0 ? std::optional{head.board} : pcb_owned_row(rows_, head.board, "Points", "pt", saved.point);
            break;
        case Domain::teardrop:
            if (const auto net = by_net.find(saved.object); net != by_net.end()) {
                result.known_teardrop_scope = rows_.child(*net->second->net, "Teardrops").has_value();
                if (const auto* found = dip_saved_at(net->second->teardrops, saved.member)) result.target = *found;
            }
            break;
        case Domain::center:
            if (const auto* pair = dip_saved_at(current_pairs, saved.object)) {
                if (const auto* segment = dip_saved_at((*pair)->segments, saved.member)) {
                    if (const auto* center = dip_saved_at(segment->centers, saved.point)) result.target = center->center;
                    else result.use_scope(*segment->segment, "PcbPairSegment");
                } else result.use_scope(*(*pair)->pair, "PcbDifferentialPair");
            }
            break;
        case Domain::length:
            if (const auto* policy = dip_saved_at(lengths, saved.object); policy && policy->owner) {
                if (const auto* connection = dip_saved_at(policy->connections, saved.member)) result.target = *connection;
                if (!result.target) result.use_scope(*policy->owner, "PcbLengthRule");
            }
            break;
        default:
            break;
        }
        return result;
    };
    PcbCheckImport importer;
    try {
        for (const auto& slot : settings.results) if (slot.error) importer.bind(rows_, *slot.error, slot.targets, locate);
    } catch (const ReferenceError& error) { throw wire::ReadError(offset, error.what()); }
    importer.report(diagnostics, "dip");
}

void PcbCheckImport::bind(LibraryImport& rows, Node row, const std::array<PcbCheckTarget, 2>& targets,
                          const PcbCheckLookup& locate) {
    const auto unresolved = [&](Node node, std::string_view type, std::string_view field) {
        return rows.assembler().unresolved(node, rows.field(type, field));
    };
    for (const auto* name : {"RuleLayer", "NetClass1", "NetClass2"}) missing_ += unresolved(row, "PcbDesignError", name);
    if (const auto layers = rows.child(row, "Layers"))
        for (const auto layer : rows.children(*layers, "Layer")) missing_ += unresolved(layer, "PcbErrorLayer", "Layer");
    for (std::size_t i = 0; i < sides.size(); ++i) {
        const auto& side = sides[i];
        const auto kind = pcb_check_domain(rows.integer("PcbDesignError", row, side.mode));
        if (kind == Domain::invalid) throw ReferenceError("unsupported design-check target domain");
        if (kind == Domain::none) continue;
        auto saved = targets[i];
        if (kind == Domain::pad || kind == Domain::hole || kind == Domain::drawing ||
                kind == Domain::pour || kind == Domain::teardrop || kind == Domain::length) {
            whole_ += saved.point >= 0;
            saved.point = -1;
        }
        if (kind == Domain::drawing && saved.extended >= 0) {
            qualified_ += saved.object >= 0 || saved.member >= 0 || targets[i].point >= 0;
            saved.object = saved.member = -1;
        }
        const std::array keys{saved.object, saved.member, saved.point, saved.extended};
        if (kind != Domain::outline && std::ranges::all_of(keys, [](auto key) { return key < 0; })) continue;
        const auto found = locate(kind, saved);
        if (found.target) {
            rows.resolve(row, side.target, *found.target);
            continue;
        }
        if (kind == Domain::pad || kind == Domain::hole || found.known_teardrop_scope) { ++cleared_; continue; }
        UnresolvedReference selection;
        for (std::size_t field = found.prefix; field < keys.size(); ++field)
            selection.selector.push_back({selector_names[field], keys[field]});
        rows.update("PcbDesignError", row, {{side.target, std::move(selection)}});
        if (found.scope) rows.resolve(row, side.scope, *found.scope);
        if (kind == Domain::paused) ++paused_;
        else if (kind == Domain::panel_hole) ++panel_;
        else ++missing_;
    }
}

void PcbCheckImport::report(const Diagnostics& diagnostics, std::string_view format) const {
    imported_notice(diagnostics, format, cleared_, "stale-design-error-targets", "Detached unavailable objects from supplied design-check results",
        "The result location and measured values are retained.");
    imported_notice(diagnostics, format, whole_, "unused-design-error-point", "Consumed unused point selectors on whole-object check targets",
        "The object check and its measurements are retained.");
    imported_notice(diagnostics, format, qualified_, "design-error-drawing-detail", "Kept component drawing checks without calculation primitive indices",
        "The component check and its measurements are retained.");
    imported_notice(diagnostics, format, missing_, "unresolved-design-error-targets", "Retained unavailable design-check selections",
        "The selections remain explicit and repairable.", Severity::warning);
    imported_notice(diagnostics, format, paused_, "paused-design-error-targets", "Retained checks that refer to unavailable interactive routing geometry",
        "The measurements and selectors are retained.");
    imported_notice(diagnostics, format, panel_, "generated-panel-hole-targets", "Retained checks that refer to holes generated from panel settings",
        "The measurements and selectors are retained.");
}
} // namespace diptrace::detail
