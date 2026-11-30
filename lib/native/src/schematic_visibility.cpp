#include "schematic_visibility.hpp"

#include <diptrace/detail/record_hash.hpp>
#include <diptrace/value.hpp>

#include <array>
#include <unordered_set>

namespace diptrace::detail {

std::optional<std::vector<bool>> project_wire_visibility(std::span<const Record> wires, bool hide_power) {
    std::vector<bool> hidden(wires.size(), false);
    if (!hide_power) return hidden;

    constexpr std::array endpoints{"Endpoint1", "Endpoint2"};
    constexpr std::array modes{"ConnectMode1", "ConnectMode2"};
    std::unordered_set<Record, RecordHash> hidden_wires;
    std::vector<Record> pending;
    for (const auto& wire : wires) {
        bool hide = wire.boolean("Hidden");
        for (std::size_t side = 0; side != endpoints.size(); ++side) {
            const auto selection = wire.get(endpoints[side]);
            if (const auto* target = std::get_if<Record>(&selection); target && target->type() == "Pin")
                hide |= target->parent()->parent()->integer("Type") == 1;
            else if (std::holds_alternative<UnresolvedReference>(selection)) {
                const auto mode = wire.integer(modes[side]);
                if (mode == 0 || mode == 1) return {};
            }
        }
        if (hide) {
            hidden_wires.insert(wire);
            pending.push_back(wire);
        }
    }
    while (!pending.empty()) {
        const auto wire = std::move(pending.back());
        pending.pop_back();
        if (!wire.child_count("Points")) continue;
        for (const auto& point : wire.child("Points").children("pt"))
            for (auto& edge : point.incoming()) {
                if (edge.source.type() != "Wire" || (edge.name != endpoints[0] && edge.name != endpoints[1])) continue;
                if (hidden_wires.insert(edge.source).second)
                    pending.push_back(std::move(edge.source));
            }
    }
    if (!hidden_wires.empty())
        for (std::size_t index = 0; index != wires.size(); ++index)
            hidden[index] = hidden_wires.contains(wires[index]);
    return hidden;
}

} // namespace diptrace::detail
