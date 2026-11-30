#pragma once

#include <diptrace/record.hpp>

#include <array>
#include <optional>

namespace diptrace::detail {

struct PcbViaShape {
    double size = 0., hole = 0.;
    bool through = false;
    std::int64_t first = -1, last = -1, style = -1;
};

[[nodiscard]] PcbViaShape pcb_via_shape(const std::optional<Record>& style);
[[nodiscard]] std::int64_t pcb_route_mode(const Record& trace, std::string_view field);
[[nodiscard]] int pcb_incoming_direction(const Record& point, const Record& previous, bool fixed_tolerance = false);

// Connection centers number consecutive points in the emitted trace.
// Ordinary center and side references use the current point positions.
class PcbPointMembership {
public:
    [[nodiscard]] std::array<std::int64_t, 2> next(const Record& point);
private:
    std::int64_t consecutive_ = 0;
};

[[nodiscard]] std::int64_t pcb_separate_trace_backlink(const Record& trace);

} // namespace diptrace::detail
