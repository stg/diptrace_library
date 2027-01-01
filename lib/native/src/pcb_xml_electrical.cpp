#include "pcb_xml_input.hpp"
#include "pcb_net_members.hpp"
#include "pcb_xml_vocabulary.hpp"

namespace diptrace::detail {

bool PcbXmlInput::electrical_record(Frame& row) {
    auto& f = row.fields;
    const auto node = row.node;
    switch (row.tag) {
    case Tag::net: {
        const auto mode = f.take("RouteMode");
        const auto meander = f.take("MeanderGap");
        nets_.back().key = f.required("Id").integer();
        remember(net_keys_, row, nets_.back().key, "net", true);
        net_positions_.emplace(nets_.back().key, nets_.size() - 1);
        if (const auto key = f.integer("NetClass", -1); key != -1) net_classes_.push_back({node, key, row.position});
        rows_.update("PcbNet", node, {{"Name", f.text("Name", u"")}, {"Enabled", true},
            {"RouteMode", mode ? mode->choice(pcb_xml_labels::route_modes) : 0},
            {"Highlighted", f.boolean("Highlighted", false)}, {"MeanderGap", meander ? units_.to_shared(meander->number()) : -1.}});
        fields(row, node, "PcbNet", Measure::boolean, {"Locked", "HideRatlines", "ShowLength", "CustomColor", "AllowLoops"});
        fields(row, node, "PcbNet", Measure::integer, {"TraceColor", "ActiveLine", "ActivePoint", "HiddenId"});
        if (const auto copy = f.take("Width")) nets_.back().routing_copy.width = std::get<double>(value(*copy, Measure::length));
        if (const auto copy = f.take("Clearance")) nets_.back().routing_copy.clearance = std::get<double>(value(*copy, Measure::length));
        if (!rows_.child(node, "Pads")) (void)rows_.append("PcbNetMembers", node, "Pads");
        if (!rows_.child(node, "Traces")) (void)rows_.append("PcbTraces", node, "Traces");
        if (!rows_.child(node, "Teardrops")) (void)rows_.append("PcbTeardrops", node, "Teardrops");
        break;
    }
    case Tag::net_pad:
        nets_.back().members.push_back({f.required("Comp").integer(), f.required("Pad").integer(), row.position});
        break;
    case Tag::teardrop: {
        auto& keys = nets_.back().teardrops;
        const auto ordinal = static_cast<std::int64_t>(keys.size());
        auto key = f.integer("Id", ordinal);
        if (key < 0) key = ordinal;
        if (!keys.emplace(key, nets_.back().polygons.size()).second)
            throw xml::Error(row.position, "duplicate PCB XML teardrop Id");
        nets_.back().polygons.emplace_back(node);
        const auto layer = f.required("Lay").integer();
        if (layer < 0) throw xml::Error(row.position, "unresolved teardrop copper layer");
        teardrop_layers_.push_back({node, layer, row.position});
        const auto [x, y] = point(f, "DrawX", "DrawY", true);
        rows_.update("PcbTeardrop", node, {{"DrawX", x}, {"DrawY", y}});
        break;
    }
    case Tag::teardrop_point: {
        (void)f.integer("Id", 0);
        const auto [x, y] = point(f, "X", "Y", true);
        rows_.update("Point", node, {{"X", x}, {"Y", y}});
        break;
    }
    case Tag::nets: case Tag::net_pads: case Tag::teardrops: case Tag::teardrop_points: break;
    default: return false;
    }
    return true;
}

const PcbXmlInput::NetInput* PcbXmlInput::saved_net(std::int64_t key) const {
    const auto found = net_positions_.find(key);
    return found == net_positions_.end() ? nullptr : &nets_[found->second];
}

const PcbImportTrace* PcbXmlInput::saved_trace(std::int64_t net_key, std::int64_t trace_key) const {
    const auto* net = saved_net(net_key);
    if (!net) return nullptr;
    const auto key = net->trace_keys.find(trace_key);
    if (key == net->trace_keys.end()) return nullptr;
    const auto& trace = net->routes[key->second];
    return trace.trace ? &trace : nullptr;
}

PcbXmlInput::SavedPad* PcbXmlInput::saved_pad(std::int64_t component, std::int64_t key) {
    const auto placement = component_keys_.find(component);
    if (placement == component_keys_.end()) return nullptr;
    const auto& keys = placements_[placement->second].pads;
    const auto selected = keys.find(key);
    return selected == keys.end() ? nullptr : &pads_[selected->second];
}

void PcbXmlInput::finish_net_members() {
    for (const auto& layer : teardrop_layers_) resolved(layer, layer_keys_, "Layer", "teardrop copper layer");
    for (const auto& pad : pads_)
        if (pad.net >= 0 && !net_keys_.contains(pad.net))
            throw xml::Error(pad.position, "unresolved saved pad net key");

    std::size_t repaired = 0;
    const auto has_component = [&](std::int64_t key) { return component_keys_.contains(key); };
    const auto lookup_pad = [&](const PcbImportKey& key) { return saved_pad(key.first, key.second); };
    for (auto& net : nets_) {
        for (const auto& member : net.members)
            if (!saved_pad(member.component, member.pad)) throw xml::Error(member.position, "unresolved saved net pad");
        for (std::size_t i = 0; i < net.routes.size(); ++i) for (const auto& end : net.routes[i].ends)
            if (end.kind == pad_end && has_component(end.object) && !saved_pad(end.object, end.member))
                throw xml::Error(net.trace_inputs[i].position, "unresolved XML pad reference");
        if (const auto recovered = recover_pcb_members(net.routes, net.key, has_component, lookup_pad)) {
            net.members.clear();
            for (const auto& [component, pad] : *recovered) net.members.push_back({component, pad, net.position});
            ++repaired;
        }
    }

    std::unordered_set<const SavedPad*> listed;
    for (const auto& net : nets_) {
        const auto collection = *rows_.child(net.node, "Pads");
        for (const auto& member : net.members) {
            const SavedPad* pad = saved_pad(member.component, member.pad);
            if (const auto error = bind_pcb_net_member(rows_, collection, pad, net.key, listed))
                throw xml::Error(member.position, error);
        }
    }
    for (const auto& pad : pads_)
        if (pad.net >= 0 && !listed.contains(&pad)) rows_.resolve(pad.pad, "DirectNet", net_keys_.at(pad.net));
    if (repaired && diagnostics_.report) diagnostics_.report->notices.push_back({"missing-component-route-target", "dipxml",
        "Freed routing endpoints to absent components and reconciled the affected net members.", {},
        "Trace geometry and surviving pad connections are retained.", Severity::info,
        Operation::import_, diagnostics_.file, diagnostics_.label});
}

} // namespace diptrace::detail
