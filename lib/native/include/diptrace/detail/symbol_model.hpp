#pragma once

#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/text.hpp>

namespace diptrace::detail {

void expand_legacy_symbol_drawing(std::int64_t& type, std::vector<geometry::Point>& points,
                                  std::int64_t orientation);
std::optional<geometry::Bounds> symbol_drawing_bounds(std::int64_t type, std::span<const geometry::Point> points);
std::optional<geometry::Bounds> symbol_body_bounds(const Record& part, const PhysicalProjection& geometry = {});
Value symbol_body_size(const Record& part, const ComputedField& property);
struct SymbolLayoutProjection {
    PhysicalProjection geometry{};
    bool fractional_fonts = true;
    bool monospaced = true;
    ContextTextEnvelope drawing_text = nullptr;
    std::u16string (*pin_name)(const Record&, const void*) = nullptr;
    const void* context = nullptr;
};
std::optional<geometry::Bounds> symbol_group_bounds(const Record& group, const text::Layout& layout,
                                                   const SymbolLayoutProjection& projection = {});
Value component_group_coordinate(const Record& group, const ComputedField& field);
void validate_symbol_group(const ValidationView& view, const Record& source, const Record& target);

} // namespace diptrace::detail
