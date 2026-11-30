#pragma once

#include <diptrace/conversion.hpp>
#include <diptrace/record.hpp>

namespace diptrace::detail {

enum class RouteVisibility { saved, from_settings };
void modernize_imported_net_routes(const Record& schematic, std::string_view format, const Diagnostics& diagnostics,
                                  RouteVisibility visibility = RouteVisibility::from_settings);
std::size_t repair_short_junctions(std::span<const Record> nets,
                                  std::string_view format, const Diagnostics& diagnostics);

} // namespace diptrace::detail
