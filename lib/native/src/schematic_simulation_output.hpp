#pragma once

#include <diptrace/model.hpp>

namespace diptrace::detail {

const RecordInit& simulation_defaults(std::string_view group);
const Value& simulation_default(const RecordInit& group, std::string_view field);

// Count and inspect the projected arguments without copying authored text or
// materializing an output tree. Additional arguments follow a complete prefix.
class SimulationArguments {
public:
    SimulationArguments(const std::optional<Record>& simulator, std::string_view group,
                        std::span<const std::string_view> fields, std::string_view format);
    [[nodiscard]] std::size_t size() const noexcept { return named_.size() + extra_.size(); }
    [[nodiscard]] std::u16string text(std::size_t index) const;

private:
    std::optional<Record> group_;
    const RecordInit* defaults_ = nullptr;
    std::span<const std::string_view> named_;
    std::vector<Record> extra_;
};

} // namespace diptrace::detail
