#pragma once

#include <diptrace/conversion.hpp>
#include <diptrace/detail/library_import.hpp>

#include <array>
#include <functional>

namespace diptrace::detail {

enum class PcbCheckDomain { none, trace, outline, drawing, pad, hole, pour, center, length, teardrop, panel_hole, paused, invalid };
PcbCheckDomain pcb_check_domain(std::int64_t mode);
std::int64_t pcb_check_from_file(std::int64_t saved);

struct PcbCheckTarget {
    std::int64_t object, member, point, extended;
};
struct PcbCheckSelection {
    std::optional<LibraryImport::Node> target, scope;
    std::size_t prefix = 0;
    bool known_teardrop_scope = false;
    void use_scope(LibraryImport::Node parent, std::string_view type);
};
using PcbCheckLookup = std::function<PcbCheckSelection(PcbCheckDomain, const PcbCheckTarget&)>;

class PcbCheckImport {
public:
    void bind(LibraryImport&, LibraryImport::Node, const std::array<PcbCheckTarget, 2>&, const PcbCheckLookup&);
    void report(const Diagnostics&, std::string_view format) const;

private:
    std::size_t cleared_ = 0, missing_ = 0, whole_ = 0, qualified_ = 0, paused_ = 0, panel_ = 0;
};

} // namespace diptrace::detail
