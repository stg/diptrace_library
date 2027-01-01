#pragma once

#include "pcb_import_routes.hpp"

#include <functional>
#include <unordered_map>

namespace diptrace::detail {

inline constexpr std::array pair_side_points{"PosPoints", "NegPoints"};
inline constexpr std::array pair_point_kinds{"PosPoint", "NegPoint"};
inline constexpr std::array pair_net_fields{"PosNet", "NegNet"};
inline constexpr std::array pair_pad_fields{"PosPad", "NegPad"};
inline constexpr std::array pair_segment_trace_fields{"PosTrace", "NegTrace"};
inline constexpr std::array pair_segment_end_fields{"Start", "End"};
inline constexpr std::array pair_range_fields{
    std::array{"PosStartPoint", "PosEndPoint"}, std::array{"NegStartPoint", "NegEndPoint"}};
inline constexpr auto pair_connection_center = 2;

struct PcbImportPairSide {
    std::optional<LibraryImport::Node> points;
    std::uint32_t count = 0;
    std::array<std::int64_t, 2> trace_range{-1, -1};
};
struct PcbImportPairCenter {
    std::optional<LibraryImport::Node> center;
    std::array<PcbImportPairSide, 2> sides;
};
struct PcbImportPairSegment {
    std::optional<LibraryImport::Node> segment;
    std::array<std::int64_t, 2> traces{-1, -1};
    // A negative owner selects the paired-pad collection.
    std::array<PcbImportKey, 2> ends{{{-1, -1}, {-1, -1}}};
    std::vector<PcbImportPairCenter> centers;
};
using PcbImportPairedPad = std::array<PcbImportKey, 2>;
struct PcbImportSeparateTrace {
    PcbImportTrace route;
    std::int64_t peer = -1;
};
struct PcbImportPair {
    std::optional<LibraryImport::Node> pair;
    std::array<std::int64_t, 2> nets{-1, -1};
    std::int64_t key = -1;
    std::vector<PcbImportPairedPad> pads;
    std::vector<PcbImportPairSegment> segments;
    std::array<std::vector<PcbImportSeparateTrace>, 2> separate;
};

using PcbImportTraceLookup = std::function<const PcbImportTrace*(std::int64_t, std::int64_t)>;

// Connect pair geometry to the already built pads and ordinary routes.
class PcbImportPairLinks {
    struct SegmentSide { const PcbImportPairSegment* segment; std::size_t side; };
    std::unordered_map<const PcbImportTrace*, SegmentSide> memberships_;
    std::size_t unavailable_ranges_ = 0;

public:
    void bind(LibraryImport&, const PcbImportPair&, bool current, std::span<const LibraryImport::Node> paired_pads,
        std::span<const std::int64_t> remapped_pads, const PcbImportTraceLookup&);
    void finish(LibraryImport&, std::string_view format, const Diagnostics&) const;
};

// The differential endpoint scope is a single active pair side. A separate
// trace carries its own scope; ordinary traces inherit it from their net.
class PcbImportPairScopes {
public:
    enum class SeparateTraceAddress { position, saved_id };
    struct Side { const PcbImportPair* pair; std::size_t index; };
    explicit PcbImportPairScopes(SeparateTraceAddress address = SeparateTraceAddress::position) : address_(address) {}
    void add(const PcbImportPair&);
    std::optional<LibraryImport::Node> target(LibraryImport&, const PcbImportRouteEnd&, std::int64_t net,
        std::optional<Side>);
    std::optional<LibraryImport::Node> recover_separate_endpoint(LibraryImport&, const PcbImportTrace&,
        std::size_t endpoint, Side, const PcbImportTrace* peer);

private:
    using SeparateKeys = std::unordered_map<std::int64_t, const PcbImportTrace*>;
    const SeparateTraceAddress address_;
    std::unordered_map<std::int64_t, Side> net_sides_;
    std::unordered_map<const PcbImportPair*, std::array<SeparateKeys, 2>> separate_;
    std::unordered_map<const PcbImportTrace*, std::vector<LibraryImport::Node>> points_;
};

void report_recovered_separate_endpoints(std::size_t count, std::string_view format, const Diagnostics&);
void clear_removed_pcb_pair_traces(PcbImportPair&, std::span<const PcbImportKey> removed);

template<class Choices>
const typename Choices::value_type* pcb_saved_at(const Choices& rows, std::int64_t index) {
    return index >= 0 && static_cast<std::uint64_t>(index) < rows.size()
        ? &rows[static_cast<std::size_t>(index)] : nullptr;
}

} // namespace diptrace::detail
