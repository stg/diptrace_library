#include "pcb_xml_input.hpp"
#include "pcb_teardrop_fields.hpp"
#include "xml_pad_mask.hpp"

namespace diptrace::detail {
namespace {
constexpr auto teardrop_type = "TeardropParameters";

std::vector<NamedValue> teardrop_fields(XMLFields& fields) {
    std::vector<NamedValue> result;
    result.reserve(pcb_teardrop_fields.size());
    for (const auto& field : pcb_teardrop_fields) {
        auto value = std::holds_alternative<std::int64_t>(field.default_value)
            ? Value{fields.integer(field.name, 0)} : Value{fields.number(field.name, 0.)};
        result.push_back({std::string(field.name), std::move(value)});
    }
    return result;
}
} // namespace

PcbXmlInput::PlacedPadOptions& PcbXmlInput::pad_options() {
    auto& options = placements_.back().overrides.back().options;
    if (!options) options = std::make_unique<PlacedPadOptions>();
    return *options;
}

bool PcbXmlInput::pad_options_record(Frame& row, const Frame& parent) {
    auto& f = row.fields;
    switch (row.tag) {
    case Tag::pad_mask: pad_options().mask = read_xml_pad_mask(f, units_); break;
    case Tag::pad_segments: {
        auto& options = pad_options();
        auto& segments = row.name == "TopSegments" ? options.top_segments : options.bottom_segments;
        if (!segments) segments.emplace();
        break;
    }
    case Tag::pad_segment: {
        auto& options = pad_options();
        auto& segments = parent.name == "TopSegments" ? options.top_segments : options.bottom_segments;
        if (!segments) segments.emplace();
        const auto [x1, y1] = point(f, "X1", "Y1", true);
        const auto [x2, y2] = point(f, "X2", "Y2", true);
        segments->push_back({x1, y1, x2, y2});
        break;
    }
    case Tag::pad_layers: {
        auto& options = pad_options();
        auto& target = row.name == "HideRingLay" ? options.hidden : options.blind;
        if (!target) target.emplace();
        break;
    }
    case Tag::pad_layer: {
        auto& options = pad_options();
        auto& target = parent.name == "HideRingLay" ? options.hidden : options.blind;
        if (!target) target.emplace();
        const auto key = XMLValue(row.content, XMLRole::number, row.position).integer();
        if (key < 0) throw xml::Error(row.position, "PCB XML pad layer requires an available layer");
        target->push_back({key, row.position});
        break;
    }
    case Tag::pad_thermal: {
        const auto type = f.take("Type"), spoke = f.take("Spoke");
        pad_options().thermals.push_back({{f.integer("Lay", -1), row.position}, type ? type->choice({}) : 0,
            spoke ? spoke->choice({}) : 0, units_.to_shared(f.number("Width", 0.))});
        break;
    }
    case Tag::pad_teardrop: pad_options().teardrop = teardrop_fields(f); break;
    case Tag::net_teardrop: {
        const auto values = teardrop_fields(f);
        if (default_pcb_teardrop_fields(values)) rows_.assembler().erase_leaf(row.node);
        else rows_.update(teardrop_type, row.node, values);
        break;
    }
    case Tag::pad_thermals: break;
    default: return false;
    }
    return true;
}

void PcbXmlInput::apply_pad_options(Node pad, const PlacedPadOptions& input) {
    if (!input.mask.empty()) rows_.update("PcbPad", pad, input.mask);
    const auto segments = [&](std::string_view kind, const auto& source) {
        if (!source) return;
        const auto existing = rows_.child(pad, kind);
        if (source->empty()) {
            if (existing) rows_.assembler().erase_closed_subtrees(std::span{&*existing, 1});
            return;
        }
        const auto list = existing ? *existing : rows_.append("PasteSegments", pad, kind);
        if (existing) rows_.assembler().erase_closed_subtrees(rows_.children(list, "pt"));
        for (const auto& [x1, y1, x2, y2] : *source)
            (void)rows_.append("PasteSegment", list, "pt", {{"X1", x1}, {"Y1", y1}, {"X2", x2}, {"Y2", y2}});
    };
    segments("PadMask_TopSegments", input.top_segments);
    segments("PadMask_BotSegments", input.bottom_segments);
    const auto layers = [&](std::string_view kind, std::string_view type, const auto& source) {
        if (!source) return;
        const auto list = rows_.append(type, pad, kind);
        for (const auto& layer : *source) {
            const auto row = rows_.append("PcbPadLayer", list, "Item");
            resolved({row, layer.key, layer.position}, layer_keys_, "Layer", "pad layer");
        }
    };
    layers("HideLayer", "HiddenPadLayers", input.hidden);
    layers("BlindLayer", "BlindPadLayers", input.blind);
    if (!input.thermals.empty()) {
        const auto list = rows_.append("PadThermals", pad, "CustomSpokes");
        for (const auto& thermal : input.thermals) {
            const auto row = rows_.append("PcbPadThermal", list, "CustomSpoke",
                {{"Type", thermal.type}, {"Spoke", thermal.spoke}, {"Width", thermal.width}});
            resolved({row, thermal.layer.key, thermal.layer.position}, layer_keys_, "Layer", "pad thermal layer");
        }
    }
    if (!input.teardrop.empty() && !default_pcb_teardrop_fields(input.teardrop))
        (void)rows_.append(teardrop_type, pad, "TeardropParams", input.teardrop);
}

} // namespace diptrace::detail
