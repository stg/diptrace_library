#include "schematic_dch_input.hpp"
#include "schematic_schema.hpp"
#include "schematic_dch_revisions.hpp"
#include "schematic_simulation_layout.hpp"

#include <algorithm>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;
using Keys = std::unordered_map<std::int32_t, std::optional<Node>>;

constexpr int simulation_since = 46;
using simulation_layout::ArgumentGroup;
using simulation_layout::arguments;
using simulation_layout::options;

template<class Records, class Identity>
std::optional<Node> lookup(std::optional<Keys>& keys, const Records& records, std::int32_t key, Identity identity) {
    if (key < 0) return {};
    if (!keys) {
        keys.emplace();
        for (const auto& record : records) {
            const auto [saved, node] = identity(record);
            if (saved < 0) continue;
            const auto [found, inserted] = keys->emplace(saved, node);
            if (!inserted) found->second.reset();
        }
    }
    const auto found = keys->find(key);
    return found == keys->end() ? std::nullopt : found->second;
}

void read_arguments(DchInput& decoder, Node simulator, const ArgumentGroup& group) {
    auto& rows = decoder.rows();
    const auto count = decoder.cursor().count("simulation arguments");
    const auto named = std::min<std::size_t>(count, group.fields.size());
    std::vector<NamedValue> values;
    values.reserve(named);
    for (std::size_t i = 0; i != named; ++i)
        values.push_back({std::string(group.fields[i]), decoder.text()});
    const auto owner = rows.append(group.type, simulator, group.name, values);
    for (std::size_t i = named; i != count; ++i)
        (void)rows.append("SimulationItem", owner, "Item", {{"Value", decoder.text()}});
}
}

Node DchInput::simulation(const DchPreamble& head, const DchTopology& topology, std::span<const DchPlacedSymbol> symbols) {
    static const auto defaults = default_schematic_simulator();
    if (version_ < simulation_since) return rows_.append_tree(defaults, head.schematic, "ssimulator");

    const auto simulator = rows_.append("Simulator", head.schematic, "ssimulator", {{"tp", integer() & 255}, {"gndname", u""}});
    const auto signals = rows_.append("Signals", simulator, "signals");
    std::optional<Keys> part_keys, net_keys;
    const auto net = [&](std::int32_t key) {
        return lookup(net_keys, topology.nets, key, [](const DchSavedKey& item) { return std::pair{item.key, item.object}; });
    };
    for (auto count = input_.count("simulation signals"); count; --count) {
        const auto kind = input_.integer(), key = input_.integer();
        const auto row = rows_.append("SimulationSignal", signals, "signal", {{"signal_display_name", text()},
            {"signal_plotted", input_.boolean()}, {"signal_visible", input_.boolean()}, {"signal_color", std::int64_t{input_.color()}}});
        std::optional<Node> target;
        if (kind == 0)
            target = lookup(part_keys, symbols, key, [](const DchPlacedSymbol& item) { return std::pair{item.component_key, item.part}; });
        else if (kind == 1) target = net(key);
        bind_simulation_signal(rows_, row, kind, key, target);
    }
    for (const auto& group : arguments)
        if (group.name != "sim_digital") read_arguments(*this, simulator, group);

    const auto key = input_.integer();
    rows_.update("Simulator", simulator, {{"gndname", text()}});
    bind_simulation_ground(rows_, simulator, key, net(key));
    if (version_ < advanced_simulation_since)
        for (const auto& child : defaults.children)
            if (child.name == "sim_digital" || child.name.starts_with("Options"))
                (void)rows_.append_tree(child.record, simulator, child.name);
    return simulator;
}

void DchInput::advanced_simulation(Node simulator) {
    if (version_ < advanced_simulation_since) return;
    read_arguments(*this, simulator, arguments.back());
    std::vector<NamedValue> values;
    for (const auto& group : options) {
        values.clear();
        values.reserve(group.fields.size());
        for (const auto& field : group.fields) {
            Value value;
            switch (field.kind) {
            case FieldKind::text: value = text(); break;
            case FieldKind::integer: value = integer(); break;
            case FieldKind::boolean: value = input_.boolean(); break;
            default: throw std::logic_error("unsupported simulation option field");
            }
            values.push_back({std::string(field.name), std::move(value)});
        }
        (void)rows_.append(group.name, simulator, group.name, values);
    }
}

} // namespace diptrace::detail
