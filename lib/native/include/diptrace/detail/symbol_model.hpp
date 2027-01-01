#pragma once

#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/library_import.hpp>
#include <diptrace/text.hpp>

namespace diptrace::detail {

void expand_legacy_symbol_drawing(std::int64_t& type, std::vector<geometry::Point>& points,
                                  std::int64_t orientation);
std::optional<geometry::Bounds> symbol_drawing_bounds(std::int64_t type, std::span<const geometry::Point> points);
geometry::Point library_pin_in_symbol_frame(geometry::Point position, bool enabled, geometry::Point center);
std::optional<geometry::Bounds> symbol_body_bounds(const Record& part, const PhysicalProjection& geometry = {});
std::optional<geometry::Bounds> symbol_body_bounds(LibraryImport&, LibraryImport::Node part, std::string_view pin_type);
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
void validate_component_group_position(const ValidationView& view, const Record& group);
void validate_symbol_group(const ValidationView& view, const Record& source, const Record& target);

} // namespace diptrace::detail
