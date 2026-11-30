#pragma once

#include "pcb_import_routes.hpp"

namespace diptrace::detail {

inline constexpr std::array connection_pad_fields{"Pad1", "Pad2"};
using PcbSavedPadEnds = std::array<PcbImportKey, 2>;

// These board records use only positive saved pad keys. An unavailable
// positive result drops the whole row, while a sentinel leaves that end free.
template<class PadLookup>
auto select_pcb_connection_pads(const PcbSavedPadEnds& keys, PadLookup pad_at) {
    using Targets = std::array<decltype(pad_at(PcbImportKey{})), 2>;
    Targets targets{};
    for (std::size_t end = 0; end < keys.size(); ++end) {
        if (keys[end].second <= 0) continue;
        targets[end] = pad_at(keys[end]);
        if (!targets[end]) return std::optional<Targets>{};
    }
    return std::optional{targets};
}

struct PcbImportRatline {
    double x1, y1, x2, y2;
    PcbSavedPadEnds pads;
    bool enabled, hidden;
};

template<class PadLookup>
bool append_pcb_ratline(LibraryImport& rows, LibraryImport::Node collection, const PcbImportRatline& saved, PadLookup pad_at) {
    if (!saved.enabled) return true;
    const auto pads = select_pcb_connection_pads(saved.pads, pad_at);
    if (!pads) return false;
    const auto row = rows.append("PcbRatline", collection, "Ratline", {{"Enabled", true}, {"Hidden", saved.hidden},
        {"X1", saved.x1}, {"Y1", saved.y1}, {"X2", saved.x2}, {"Y2", saved.y2}});
    for (std::size_t end = 0; end < pads->size(); ++end)
        if (const auto* pad = (*pads)[end]) rows.resolve(row, connection_pad_fields[end], pad->pad);
    return true;
}

struct PcbImportLengthScope {
    std::optional<LibraryImport::Node> owner;
    // Preserve input positions only until saved check targets have bound.
    std::vector<std::optional<LibraryImport::Node>> connections;
};
struct PcbImportLengthConnection {
    std::int64_t net;
    PcbSavedPadEnds pads;
    double length;
    bool error;
};
struct PcbLengthCleanup {
    std::size_t discarded_classes = 0, stale_pads = 0, stale_classes = 0;
};

template<class PadLookup, class NetIndex>
std::optional<LibraryImport::Node> append_pcb_length_connection(LibraryImport& rows, LibraryImport::Node collection,
        const PcbImportLengthConnection& saved, PadLookup pad_at, const NetIndex& nets,
        std::optional<std::size_t> net_class, PcbLengthCleanup& cleanup) {
    const auto pads = select_pcb_connection_pads(saved.pads, pad_at);
    if (!pads) { ++cleanup.stale_pads; return {}; }
    const auto net = saved.net == -1 ? nets.end() : nets.find(saved.net);
    if (saved.net != -1 && net == nets.end()) throw ReferenceError("unresolved length connection net");
    if (net_class && (net == nets.end() || rows.assembler().target_ordinal(net->second, rows.field("PcbNet", "Class")) != net_class)) {
        ++cleanup.stale_classes;
        return {};
    }
    for (const auto* pad : *pads) if (pad && (net == nets.end() || pad->net != saved.net))
        throw ReferenceError("length connection pad contradicts its net");
    const auto row = rows.append("PcbLengthConnection", collection, "Rule", {{"Length", saved.length}, {"Error", saved.error}});
    if (net != nets.end()) rows.resolve(row, "Net", net->second);
    for (std::size_t end = 0; end < pads->size(); ++end)
        if (const auto* pad = (*pads)[end]) rows.resolve(row, connection_pad_fields[end], pad->pad);
    return row;
}

void report_pcb_length_cleanup(const Diagnostics&, std::string_view format, const PcbLengthCleanup&);

} // namespace diptrace::detail
