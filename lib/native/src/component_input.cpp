#include "component_input.hpp"

#include <diptrace/component.hpp>

namespace diptrace::detail {

RecordInit component_import_prototype(std::string_view type) {
    if (type == "LibraryComponent") return component::new_component();
    if (type == "LibraryPart") return component::new_part();
    if (type == "LibraryPin") return component::new_pin();
    if (type == "Pattern") return component::new_pattern();
    return pattern_import_prototype(type);
}

bool bind_component_slot(LibraryImport& build, LibraryImport::Node source, std::string_view type, std::string_view role,
                         std::int64_t key, const ComponentSlots& slots, std::int64_t lowest, bool preserve_inactive) {
    if (key < lowest) return false;
    if (static_cast<std::uint64_t>(key) < slots.size()) {
        if (const auto target = slots[static_cast<std::size_t>(key)]) {
            build.resolve(source, role, *target);
            return false;
        }
        if (!preserve_inactive) return false;
    }
    build.update(type, source, {{std::string(role), UnresolvedReference{{{"Index", key}}}}});
    return true;
}

void center_library_symbol(LibraryImport& build, LibraryImport::Node part, std::optional<geometry::Bounds> bounds) {
    if (!bounds) return;
    const auto center = bounds->center();
    if (center.x == 0. && center.y == 0.) return;
    const auto shift = [&](std::string_view type, LibraryImport::Node node, std::string_view x, std::string_view y) {
        build.update(type, node, {{std::string(x), build.number(type, node, x) - center.x},
                                  {std::string(y), build.number(type, node, y) - center.y}});
    };
    shift("LibraryPart", part, "Origin_X", "Origin_Y");
    for (const auto pin : build.children(*build.child(part, "Pins"), "Pin")) shift("LibraryPin", pin, "X", "Y");
    for (const auto drawing : build.children(*build.child(part, "Shapes"), "Shape"))
        for (const auto point : build.children(*build.child(drawing, "Points_New"), "pt")) shift("Point", point, "X", "Y");
}

} // namespace diptrace::detail
