#include <diptrace/units.hpp>
#include <cmath>
#include <stdexcept>

namespace diptrace {
LengthUnit length_unit(std::string_view name) {
    if (name == "mm") return LengthUnit::mm;
    if (name == "mil") return LengthUnit::mil;
    if (name == "inch" || name == "in") return LengthUnit::inch;
    throw std::invalid_argument("length units must be mm, mil or inch");
}
std::string_view unit_name(LengthUnit unit) {
    switch (unit) { case LengthUnit::mm: return "mm"; case LengthUnit::mil: return "mil"; case LengthUnit::inch: return "inch"; }
    throw std::invalid_argument("unknown length unit");
}
LengthScale::LengthScale(LengthUnit unit) : unit_(unit), scale_(0) {
    switch (unit) { case LengthUnit::mm: scale_ = 3; break; case LengthUnit::mil: scale_ = .0762; break; case LengthUnit::inch: scale_ = 76.2; break;
    default: throw std::invalid_argument("unknown length unit"); }
}
namespace {
double finite(double value) { if (!std::isfinite(value)) throw std::out_of_range("unit conversion is outside the finite domain"); return value; }
}
double LengthScale::to_shared(double value) const { return finite(value*scale_); }
double LengthScale::from_shared(double value) const { return finite(value/scale_); }
double LengthScale::area_to_shared(double value) const { return finite(value*(scale_*scale_)); }
double LengthScale::area_from_shared(double value) const { return finite(value/(scale_*scale_)); }
geometry::Point LengthScale::xml_point(geometry::Point value) const { return {from_shared(value.x), -from_shared(value.y)}; }
geometry::Point LengthScale::from_xml(geometry::Point value) const { return {to_shared(value.x), -to_shared(value.y)}; }
}
