#include "schematic_simulation_output.hpp"
#include "schematic_schema.hpp"

#include <algorithm>

namespace diptrace::detail {

const RecordInit& simulation_defaults(std::string_view group) {
    static const auto simulator = default_schematic_simulator();
    const auto settings = std::ranges::find(simulator.children, group, &ChildInit::name);
    if (settings == simulator.children.end()) throw std::logic_error("missing simulator defaults");
    return settings->record;
}

const Value& simulation_default(const RecordInit& group, std::string_view field) {
    const auto setting = std::ranges::find(group.values, field, &NamedValue::name);
    if (setting == group.values.end()) throw std::logic_error("missing simulator setting default");
    return setting->value;
}

SimulationArguments::SimulationArguments(const std::optional<Record>& simulator, std::string_view group,
                                         std::span<const std::string_view> fields, std::string_view format)
    : named_(fields) {
    if (!simulator || !simulator->child_count(group)) {
        defaults_ = &simulation_defaults(group);
        return;
    }
    group_ = simulator->child(group);
    std::size_t present = 0;
    for (const auto field : fields) if (group_->has(field)) {
        if (fields[present] != field)
            throw std::invalid_argument(std::string(format) + " simulation argument follows a missing field at " + group_->path());
        ++present;
    }
    named_ = fields.first(present);
    extra_ = group_->children("Item");
    if (present != fields.size() && !extra_.empty())
        throw std::invalid_argument(std::string(format) + " extra simulation arguments require the full named prefix at " + group_->path());
}

std::u16string SimulationArguments::text(std::size_t index) const {
    if (index >= named_.size()) return extra_.at(index - named_.size()).text("Value");
    return group_ ? group_->text(named_[index]) : std::get<std::u16string>(simulation_default(*defaults_, named_[index]));
}

} // namespace diptrace::detail
