#include "schematic_asc_input.hpp"
#include "schematic_schema.hpp"
#include "schematic_simulation_layout.hpp"

#include <algorithm>

namespace diptrace::detail::schematic_asc {

void Input::simulation(Reader input, Node schematic) {
    static const auto defaults = default_schematic_simulator();
    auto fields = index_fields(input);
    input.end();
    auto signals = require(fields, u"signals", input);
    const auto ground = integer(fields, u"gndnum");
    const auto simulator = rows_.append("Simulator", schematic, "ssimulator", {
        {"tp", integer(fields, u"tp", 0)}, {"gndname", text(fields, u"gndname")}});
    bind_simulation_ground(rows_, simulator, ground, connectivity_.nets.target(ground));
    simulation_signals(signals, simulator);
    for (const auto& group : simulation_layout::arguments) {
        const std::u16string name(group.name.begin(), group.name.end());
        if (auto arguments = take(fields, name)) {
            simulation_arguments(*arguments, simulator, group.type, group.name, group.fields);
        } else if (group.name == "sim_digital") {
            const auto digital = std::ranges::find(defaults.children, group.name, &ChildInit::name);
            (void)rows_.append_tree(digital->record, simulator, group.name);
        }
    }
    for (const auto& group : simulation_layout::options) {
        const std::u16string name(group.name.begin(), group.name.end());
        const auto initial = std::ranges::find(defaults.children, group.name, &ChildInit::name);
        const auto options = rows_.append_tree(initial->record, simulator, group.name);
        if (auto block = take(fields, name)) {
            Values values;
            named(group.name, index_fields(*block), values);
            block->end();
            rows_.update(group.name, options, values);
        }
    }
    if (!fields.empty()) throw asc::Error(fields.begin()->second.position(), "unknown schematic ASC simulator field");
}

void Input::simulation_signals(Reader input, Node simulator) {
    const auto signals = rows_.append("Signals", simulator, "signals");
    for (auto count = input.count(); count; --count) {
        input.begin(u"signal");
        auto fields = index_fields(input);
        input.end();
        const auto kind = integer(fields, u"signal_tp", 0), key = integer(fields, u"signal_num");
        Values values;
        named("SimulationSignal", std::move(fields), values);
        const auto signal = rows_.append("SimulationSignal", signals, "signal", values);
        std::optional<Node> target;
        if (kind == 0) {
            if (const auto part = part_keys_.find(key)) target = parts_[*part].object;
        } else if (kind == 1) {
            target = connectivity_.nets.target(key);
        }
        bind_simulation_signal(rows_, signal, kind, key, target);
    }
    input.end();
}

void Input::simulation_arguments(Reader input, Node simulator, std::string_view type,
                                 std::string_view kind, std::span<const std::string_view> names) {
    const auto count = input.count();
    const auto named_count = std::min<std::size_t>(count, names.size());
    Values values;
    values.reserve(named_count);
    const auto argument = [&]() {
        input.begin(u"pt");
        const auto expression = input.text();
        input.end();
        return expression;
    };
    for (std::size_t index = 0; index != named_count; ++index)
        values.push_back({std::string(names[index]), argument()});
    const auto group = rows_.append(type, simulator, kind, values);
    for (std::size_t index = named_count; index != count; ++index)
        (void)rows_.append("SimulationItem", group, "Item", {{"Value", argument()}});
    input.end();
}

} // namespace diptrace::detail::schematic_asc
