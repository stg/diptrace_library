#pragma once
#include <diptrace/geometry.hpp>
#include <string_view>

namespace diptrace {
enum class LengthUnit { mm, mil, inch };
[[nodiscard]] LengthUnit length_unit(std::string_view name);
[[nodiscard]] std::string_view unit_name(LengthUnit unit);
// Current common geometry uses three shared length units per millimetre.
// Views/converters change the representation, never stored authored values.
class LengthScale {
public:
    explicit LengthScale(LengthUnit unit = LengthUnit::mm);
    [[nodiscard]] double to_shared(double value) const;
    [[nodiscard]] double from_shared(double value) const;
    [[nodiscard]] double area_to_shared(double value) const;
    [[nodiscard]] double area_from_shared(double value) const;
    [[nodiscard]] geometry::Point xml_point(geometry::Point value) const;
    [[nodiscard]] geometry::Point from_xml(geometry::Point value) const;
    [[nodiscard]] LengthUnit unit() const noexcept { return unit_; }
private:
    LengthUnit unit_;
    double scale_;
};
}
