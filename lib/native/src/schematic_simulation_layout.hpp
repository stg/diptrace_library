#pragma once

#include <diptrace/detail/library_import.hpp>
#include <array>

namespace diptrace::detail::simulation_layout {

struct ArgumentGroup {
    std::string_view name, type;
    std::span<const std::string_view> fields;
};
struct OptionField {
    std::string_view name;
    FieldKind kind;
};
struct OptionGroup {
    std::string_view name;
    std::span<const OptionField> fields;
};
#include "generated/schematic_dch_simulation.inc"

} // namespace diptrace::detail::simulation_layout

namespace diptrace::detail {

void bind_simulation_signal(LibraryImport&, LibraryImport::Node, std::int64_t kind, std::int64_t key,
                            std::optional<LibraryImport::Node> target);
void bind_simulation_ground(LibraryImport&, LibraryImport::Node, std::int64_t key,
                            std::optional<LibraryImport::Node> target);

} // namespace diptrace::detail
