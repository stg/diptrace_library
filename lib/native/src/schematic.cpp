#include <diptrace/schematic.hpp>

#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/design_refdes.hpp>
#include <diptrace/validation.hpp>

#include "schematic_schema.hpp"
#include "schematic_simulation_layout.hpp"

#include <algorithm>

namespace diptrace::detail {
namespace {
Value simulation_kind(const Record& signal, const ComputedField&) {
    const auto selection = signal.get("SignalTarget");
    if (const auto* target = std::get_if<Record>(&selection)) return std::int64_t{target->type() == "Net" ? 1 : 0};
    if (const auto* missing = std::get_if<UnresolvedReference>(&selection))
        for (const auto& item : missing->selector)
            if (item.name == "Type") return item.value;
    return std::int64_t{0};
}

void validate_simulation_signal(const ValidationView& view, const Record& signal) {
    const auto selection = view.get(signal, "SignalTarget");
    if (const auto* missing = std::get_if<UnresolvedReference>(&selection)) {
        const auto has_integer = [&](std::string_view name) {
            return std::ranges::any_of(missing->selector, [&](const NamedValue& item) {
                return item.name == name && std::holds_alternative<std::int64_t>(item.value);
            });
        };
        if (missing->selector.size() != 2 || !has_integer("Type") || !has_integer("Index"))
            throw ReferenceError("unresolved simulation signals require a type and an index");
    }
}

void validate_simulation_target(const ValidationView& view, const Record&, const Record& target) {
    const auto owner = view.parent(target);
    if (!owner || view.kind(*owner) != (target.type() == "Net" ? "Nets" : "Components"))
        throw ReferenceError("simulation signals require a placed component or schematic net");
}
}

void declare_simulation_signal(RecordDefinition& row) {
    row.validate = validate_simulation_signal;
    row.references.push_back({"SignalTarget", {"Part", "Net"}, "Schematic", false, {}, validate_simulation_target});
    row.computed.push_back({"signal_tp", Calculation::function, {}, {}, 0, Null{}, simulation_kind});
    row.computed.push_back({"signal_num", Calculation::reference_ordinal, "SignalTarget", "Index", 0, std::int64_t{-1}});
}

void bind_simulation_signal(LibraryImport& rows, LibraryImport::Node row, std::int64_t kind, std::int64_t key,
                            std::optional<LibraryImport::Node> target) {
    if (target) rows.resolve(row, "SignalTarget", *target);
    else if (kind != 0 || key != -1) rows.update("SimulationSignal", row, {{"SignalTarget",
        UnresolvedReference{{{"Type", kind}, {"Index", key}}}}});
}

void bind_simulation_ground(LibraryImport& rows, LibraryImport::Node simulator, std::int64_t key,
                            std::optional<LibraryImport::Node> target) {
    if (target) rows.resolve(simulator, "GroundNet", *target);
    else if (key != -1)
        rows.update("Simulator", simulator, {{"GroundNet", UnresolvedReference{{{"Index", key}}}}});
}
const RecordInit& cleared_schematic_pad_slot() {
    static const auto slot = [] {
        auto pad = default_schematic_pad();
        constexpr std::string_view mask_and_paste[]{
            "CustomSwell_New", "CustomShrink_New", "PadMask_Percent",
            "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"};
        for (auto& field : pad.values)
            if (std::ranges::find(mask_and_paste, field.name) != std::end(mask_and_paste)) field.value = 0.;
        return pad;
    }();
    return slot;
}

const RecordInit& schematic_xml_boundary_pad() {
    static const auto slot = [] {
        auto pad = default_schematic_pad();
        for (auto& field : pad.values) {
            if (field.name == "Number_New") field.value = std::int64_t{-1};
            else if (field.name == "Standard") field.value = true;
            else if (field.name == "PadWidth_New" || field.name == "PadHeight_New"
                     || field.name == "PadHole" || field.name == "PadHoleH") field.value = -1.;
        }
        return pad;
    }();
    return slot;
}

} // namespace diptrace::detail

namespace diptrace::schematic {
namespace {
using namespace diptrace::detail;

template<class Parent, class Kind>
std::optional<Record> owning_schematic(Record row, std::initializer_list<std::string_view> path,
                                       Parent parent, Kind kind) {
    for (const auto name : path) {
        if (kind(row) != name) return {};
        if (name == "Schematic") return row;
        const auto owner = parent(row);
        if (!owner) return {};
        row = *owner;
    }
    return {};
}

std::optional<Record> owning_schematic(const Record& row, std::initializer_list<std::string_view> path) {
    return owning_schematic(row, path, [](const Record& r) { return r.parent(); },
        [](const Record& r) { return r.kind(); });
}

void validate_pin_membership(const ValidationView& view, const Record& member, const Record& pin) {
    const auto parent = [&](const Record& row) { return view.parent(row); };
    const auto kind = [&](const Record& row) { return view.kind(row); };
    const auto owner = owning_schematic(member, {"pt", "Parts", "Net", "Nets", "Schematic"}, parent, kind);
    if (!owner || owning_schematic(pin, {"Pin", "Pins", "Part", "Components", "Schematic"}, parent, kind) != owner)
        throw ReferenceError("net membership requires a placed pin and net in the same schematic");
    for (const auto& use : view.incoming(pin))
        if (use.name == "Pin" && use.source.type() == "NetMember" && use.source != member) {
            // Imported contradictory membership is inspectable. An edit may
            // resolve it but cannot introduce another contradictory link.
            if (member.parent() == view.parent(member) && member.target("Pin") == pin) continue;
            throw ReferenceError("pin already belongs to a net membership");
        }
}

void validate_pin_pad(const ValidationView& view, const Record& pin, const Record&) {
    const auto pins = view.parent(pin);
    const auto part = pins ? view.parent(*pins) : std::nullopt;
    if (!part || !view.boolean(pin, "Enabled") || !view.boolean(*part, "Enabled") || view.integer(*part, "PartType") != 0)
        throw ReferenceError("pad assignment requires an enabled pin on an enabled component symbol");
}

std::optional<Record> net_member(const Record& pin) {
    std::optional<Record> member;
    for (const auto& use : pin.incoming()) if (use.name == "Pin" && use.source.type() == "NetMember") {
        if (member) throw ReferenceError("pin has contradictory net memberships");
        member = use.source;
    }
    return member;
}

Record net_owner(const Record& member) {
    return member.parent().value().parent().value();
}

Value pin_net(const Record& pin, const ComputedField&) {
    const auto member = net_member(pin);
    auto claim = pin.get("UnconfirmedNet");
    if (std::holds_alternative<UnresolvedReference>(claim)) return claim;
    if (const auto* observed = std::get_if<Record>(&claim)) {
        if (member && net_owner(*member) != *observed) throw ReferenceError("pin has contradictory net memberships");
        return claim;
    }
    return member ? Value{net_owner(*member)} : Value{Null{}};
}

Value selector_number(const UnresolvedReference& unresolved, std::string_view name) {
    for (const auto& item : unresolved.selector) if (item.name == name) return item.value;
    return std::int64_t{-1};
}

Value pin_net_number(const Record& pin, const ComputedField& field) {
    const auto selection = pin_net(pin, field);
    if (const auto* net = std::get_if<Record>(&selection)) return static_cast<std::int64_t>(net->ordinal());
    if (const auto* unresolved = std::get_if<UnresolvedReference>(&selection)) return selector_number(*unresolved, "Index");
    return std::int64_t{-1};
}

Value member_part_index(const Record& member, const ComputedField&) {
    const auto selection = member.get("Pin");
    if (const auto* pin = std::get_if<Record>(&selection))
        return static_cast<std::int64_t>(pin->parent().value().parent().value().ordinal());
    if (const auto* unresolved = std::get_if<UnresolvedReference>(&selection)) return selector_number(*unresolved, "PartIndex");
    return std::int64_t{-1};
}

std::vector<RecordDefinition> schematic_definitions() {
    auto records = catalogue_definitions();
    const SchematicSchemaHooks hooks{validate_schematic_refdes, validate_pin_membership, validate_pin_pad,
        grid_cell_position, pin_net, pin_net_number, member_part_index};
    append_schematic_library(records, hooks);
    append_schematic_layout(records, hooks);
    append_schematic_simulation(records, hooks);
    append_schematic_design(records, hooks);
    return records;
}

void seed(RecordInit& record, std::string_view name, Value value) {
    const auto found = std::find_if(record.values.begin(), record.values.end(), [&](const NamedValue& item) {
        return item.name == name;
    });
    if (found == record.values.end()) throw std::logic_error("schematic constructor is missing a required default");
    found->value = std::move(value);
}
} // namespace

std::shared_ptr<const Schema> schema() {
    static const auto definitions = std::make_shared<Schema>(schematic_definitions());
    return definitions;
}

Document new_schematic(std::u16string sheet_name) {
    auto document = Document(schema(), detail::default_schematic_document());
    auto drawing = document.root().child("Schematic");
    auto first = drawing.child("Pages").child("Page");
    first.set("Name", std::move(sheet_name));
    drawing.set("ActivePage", first);
    return document;
}

RecordInit new_page(std::u16string name) {
    auto result = detail::default_schematic_page();
    seed(result, "Name", std::move(name));
    return result;
}

RecordInit new_part(const Record& sheet, std::u16string name, std::u16string reference) {
    auto result = detail::default_schematic_part();
    seed(result, "BaseName", name);
    seed(result, "BaseRefDes", reference);
    seed(result, "Name", std::move(name));
    seed(result, "RefDes", std::move(reference));
    result.values.push_back({"Sheet", sheet});
    return result;
}

RecordInit new_pin() { return detail::default_schematic_pin(); }

RecordInit new_net(std::u16string name) {
    auto result = detail::default_schematic_net();
    seed(result, "Name", std::move(name));
    return result;
}

RecordInit new_shape(const Record& sheet) {
    auto result = detail::default_schematic_sheet_drawing();
    result.values.push_back({"Sheet", sheet});
    return result;
}

RecordInit new_wire(const Record& sheet, bool bus) {
    RecordInit result{bus ? "BusWire" : "Wire", {{"Sheet", sheet}, {"Region", std::int64_t{0}}, {"Selected", false}},
        {{"Points", {"WirePoints", {}, {}}}}};
    if (!bus) result.values.insert(result.values.end(), {{"Hidden", false}, {"CanUnhide", false}, {"Arrows", std::int64_t{0}}});
    return result;
}

RefDesFamily refdes(const Document& document, std::u16string prefix) {
    if (document.schema() != schema()) throw std::invalid_argument("RefDes requires a schematic document");
    return {std::move(prefix), document.root().child("Schematic").child("Components"), "Part", schematic_refdes_member};
}

void assign_net(const Record& pin, std::optional<Record> net) {
    const auto owner = owning_schematic(pin, {"Pin", "Pins", "Part", "Components", "Schematic"});
    if (!owner) throw ReferenceError("net membership requires a placed schematic pin");
    if (net && owning_schematic(*net, {"Net", "Nets", "Schematic"}) != owner)
        throw ReferenceError("net target is outside this schematic");
    for (const auto& use : pin.incoming())
        if (use.source.type() == "Wire" && (use.name == "Endpoint1" || use.name == "Endpoint2")
                && use.source.parent()->parent() != net)
            throw ReferenceError("pin net change would contradict an attached wire");
    if (!std::holds_alternative<Null>(pin.get("UnconfirmedNet")))
        throw ReferenceError("resolve the imported net claim before changing membership");
    auto former = net_member(pin);
    if (!net) {
        if (former) former->erase();
        return;
    }
    if (former && net_owner(*former) == *net) return;
    auto members = net->child("Parts");
    if (former) former->move_to(members, "pt");
    else (void)members.add("pt", {"NetMember", {{"Pin", pin}}, {}});
}

} // namespace diptrace::schematic
