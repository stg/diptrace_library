#pragma once

#include "pcb_asc_placement.hpp"
#include "pcb_import_pairs.hpp"

namespace diptrace::detail { class PcbOutputOrder; }

namespace diptrace::detail::pcb_asc {

void read_ratlines(LibraryImport&, Node board, PlacedPads&, std::optional<Reader>, const Diagnostics&);
void bind_route_position(LibraryImport&, Node, std::string_view field, std::int64_t selector,
    std::span<const Node>, std::size_t at);

using SavedRouteKeys = std::vector<std::pair<PcbImportKey, Node>>;
struct SavedRouteTargets { SavedRouteKeys traces, teardrops; };
std::optional<Node> find_saved_route(const SavedRouteKeys&, PcbImportKey);

class RouteInput {
public:
    RouteInput(LibraryImport&, PlacedPads&, std::span<const Node> layers, std::span<const Node> vias,
        const std::unordered_map<std::int64_t, Node>& groups, const Diagnostics&, bool active_pairs);
    void read(Node net, std::int64_t net_key, std::optional<Reader> members, std::optional<Reader> lines,
        std::optional<Reader> polygons);
    void pair_records(Node board, std::optional<Reader>, bool archived);
    void bind(const std::unordered_map<std::int64_t, Node>& nets, std::span<const Node> classes,
        SavedRouteTargets*, bool keep_teardrops);
    bool includes(const SavedPad& pad) const { return listed_.contains(&pad); }

private:
    struct Net;
    void polygons(Net&, Node, std::optional<Reader>);
    void traces(Net&, Node, std::optional<Reader>);
    PcbImportTrace trace(Node owner, std::string_view kind, Fields&, std::size_t at, bool separate);
    void point(PcbImportTrace&, Reader&, Node, bool separate);
    void separate(PcbImportPair&, Node pair, std::size_t side, Reader);
    void pair_segments(PcbImportPair&, Node pair, Reader);
    void pair_centers(PcbImportPairSegment&, Node segment, Reader);
    void pair_side_points(PcbImportPairSide&, Node center, std::size_t side, Reader);
    void bind_pairs(std::span<const PcbImportKey> removed, const std::unordered_map<std::int64_t, Node>& nets,
        std::span<const Node> classes, const PcbImportTraceLookup&, PcbImportPairScopes&);

    struct Net {
        std::int64_t key;
        Node members;
        std::size_t at;
        std::vector<PcbImportKey> saved_members;
        std::vector<PcbImportTrace> traces;
        std::vector<std::size_t> trace_positions;
        std::vector<std::optional<Node>> polygons;
    };
    struct Pair {
        PcbImportPair data;
        std::int64_t class_key;
        std::size_t at;
        bool archived;
        bool automatic;
        std::array<std::vector<std::size_t>, 2> trace_positions{};
    };
    LibraryImport& rows_;
    PlacedPads& pads_;
    std::span<const Node> layers_, vias_;
    const std::unordered_map<std::int64_t, Node>& groups_;
    const Diagnostics& diagnostics_;
    bool active_pairs_;
    std::vector<Net> nets_;
    std::vector<Pair> pairs_;
    std::unordered_set<const SavedPad*> listed_;
    std::size_t stale_polygons_ = 0;
};

class RoutingOutput : protected PlacementOutput {
protected:
    using PlacementOutput::PlacementOutput;
    void routes(const Record& net);
    void ratlines(const Record& board);
    void pairs(const Record& board, const PcbOutputOrder&, bool archived);

private:
    void write_trace(const Record&, std::string_view saved_kind, bool separate);
    void write_polygons(const Record&);
    void pair_segments(const Record&);
    void pair_centers(const Record&);
    void pair_side_points(const Record&, std::size_t side);
};

} // namespace diptrace::detail::pcb_asc
