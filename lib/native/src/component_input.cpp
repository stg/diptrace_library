#include "component_input.hpp"

#include <diptrace/component.hpp>
#include <diptrace/detail/symbol_model.hpp>

#include <array>

namespace diptrace::detail {

RecordInit component_import_prototype(std::string_view type) {
    if (type == "LibraryComponent") return component::new_component();
    if (type == "LibraryPart") return component::new_part();
    if (type == "LibraryPin") return component::new_pin();
    if (type == "Pattern") return component::new_pattern();
    return pattern_import_prototype(type);
}

const Record& blank_component_footprint() {
    static const auto blank = component::new_library().create(component::new_pattern());
    return blank;
}

namespace {
bool matches_placeholder(LibraryImport& build, LibraryImport::Node node, const Record& placeholder) {
    for (const auto& field : component::schema()->field_definitions(placeholder.type())) {
        const auto address = build.field(placeholder.type(), field.name);
        const auto present = build.assembler().has(node, address);
        if (present != placeholder.has(field.name) ||
            (present && build.assembler().get(node, address) != placeholder.get(field.name))) return false;
    }

    const auto expected = placeholder.children();
    if (build.children(node).size() != expected.size()) return false;
    for (const auto& child : expected) {
        const auto entries = build.children(node, child.kind());
        if (entries.size() != 1 || !matches_placeholder(build, entries.front(), child)) return false;
    }
    return true;
}
}

bool is_unallocated_component_footprint(LibraryImport& build, LibraryImport::Node node, geometry::Point saved_extent) {
    // Saving a component with no XML footprint link can emit either
    // uninitialized bounds or the minimum saved size. Compare the complete
    // preset because padless attachments can share those extents.
    constexpr double uninitialized_extent = -19995.;
    constexpr double minimum_extent = .0001;
    if (saved_extent.x != saved_extent.y ||
        (saved_extent.x != uninitialized_extent && saved_extent.x != minimum_extent)) return false;

    const auto make_placeholder = [](bool initialized) {
        auto footprint = component::new_library().create(component::new_pattern());
        footprint.update({{"OriginCross", false}, {"OriginCircle", false}, {"OriginCommon", std::int64_t{0}},
            {"Mounting", std::int64_t{0}}, {"Pattern_CategoryIndex", std::int64_t{0}}});
        if (initialized) footprint.update({{"PadWidth", -1.}, {"PadHeight", -1.}, {"PadHole", -1.}, {"PadHoleH", -1.}});
        else footprint.update({{"CustomSwell_New", 0.}, {"CustomShrink_New", 0.}, {"PadMask_Percent", 0.},
            {"PadMask_EdgeGap", 0.}, {"PadMask_SegmentGap", 0.}, {"PadMask_SegmentSide", 0.}});
        auto model = footprint.child("Model3D");
        model.set("AutoColor", std::int64_t{0});
        model.child("Zoom").update({{"X", 0.}, {"Y", 0.}, {"Z", 0.}});
        return footprint;
    };
    static const std::array placeholders{make_placeholder(false), make_placeholder(true)};
    const bool initialized = build.number("Pattern", node, "PadWidth") == -1.;
    return matches_placeholder(build, node, placeholders[initialized]);
}

void read_component_symbol_header(LibraryImport& build, LibraryImport::Node entry, LibraryImport::Node part,
                                  bool primary, std::optional<std::u16string> name,
                                  std::optional<std::u16string> refdes) {
    if (primary) {
        build.update("LibraryComponent", entry,
            {{"Name", std::move(name).value_or(u"")}, {"RefDes", std::move(refdes).value_or(u"")}});
        return;
    }
    if (name && *name != std::get<std::u16string>(build.get("LibraryComponent", entry, "Name")))
        build.update("LibraryPart", part, {{"SymbolName", std::move(*name)}});
    if (refdes && *refdes != std::get<std::u16string>(build.get("LibraryComponent", entry, "RefDes")))
        build.update("LibraryPart", part, {{"SymbolRefDes", std::move(*refdes)}});
}

void read_component_symbol_description(LibraryImport& build, LibraryImport::Node entry, LibraryImport::Node part,
        bool primary, std::string_view field, std::u16string value) {
    if (primary) {
        build.update("LibraryComponent", entry, {{std::string(field), std::move(value)}});
        return;
    }
    const auto& assembler = build.assembler();
    const bool shared_header = !assembler.has(part, build.field("LibraryPart", "SymbolName"))
        && !assembler.has(part, build.field("LibraryPart", "SymbolRefDes"));
    const auto inherited = shared_header
        ? std::get<std::u16string>(build.get("LibraryComponent", entry, field)) : std::u16string{};
    const auto local = field == "Datasheet" ? "SymbolDatasheet" : "SymbolManufacturer";
    if (value != inherited) build.update("LibraryPart", part, {{local, std::move(value)}});
}

void report_component_references(const Document& document, const Diagnostics& diagnostics, std::string_view format) {
    auto* report = diagnostics.report;
    if (!report) return;
    const auto library = document.root().child("Library");
    std::vector<std::string> unavailable_folders;
    for (const auto& entry : library.child("Components").children("Component")) {
        if (std::holds_alternative<UnresolvedReference>(entry.get("Folder")))
            unavailable_folders.push_back(entry.path());
        const bool attached = entry.child_count("Pattern") != 0;
        std::size_t unavailable = 0;
        std::vector<std::string> paths;
        for (const auto& part : entry.child("Parts").children("Part")) {
            if (std::holds_alternative<UnresolvedReference>(part.get("SymbolFolder")))
                unavailable_folders.push_back(part.path());
            if (!part.child_count("Pins")) continue;
            for (const auto& pin : part.child("Pins").children("Pin")) {
                if (!std::holds_alternative<UnresolvedReference>(pin.get("Pad"))) continue;
                ++unavailable;
                if (attached) paths.push_back(pin.path());
            }
        }
        if (!unavailable) continue;
        if (!attached) paths.push_back(entry.path());
        const auto count = std::to_string(unavailable);
        const auto rule = attached ? "unresolved-local-reference" : "component-pad-selectors-without-footprint";
        const auto message = attached ? "Pin pad selectors are unavailable in the attached footprint (" + count + ")."
            : "Retained pin pad selectors on a component without a footprint (" + count + ").";
        report->notices.push_back({rule, std::string(format), message, std::move(paths),
            "The saved selectors remain available in the model.", attached ? Severity::warning : Severity::info,
            Operation::import_, diagnostics.file, diagnostics.label});
    }
    if (unavailable_folders.empty()) return;
    const bool has_folders = library.child_count("Subfolders") && library.child("Subfolders").child_count("Folder");
    const auto count = std::to_string(unavailable_folders.size());
    const auto rule = has_folders ? "unresolved-local-reference" : "component-subfolder-selectors-without-table";
    const auto message = has_folders ? "Some component subfolder selections are unavailable (" + count + ")."
        : "Retained component subfolder indices without a folder table (" + count + ").";
    report->notices.push_back({rule, std::string(format), message, std::move(unavailable_folders),
        "The saved indices remain available in the model.", has_folders ? Severity::warning : Severity::info,
        Operation::import_, diagnostics.file, diagnostics.label});
}

bool bind_component_slot(LibraryImport& build, LibraryImport::Node source, std::string_view type, std::string_view role,
                         std::int64_t key, const ComponentSlots& slots, std::int64_t lowest) {
    if (key < lowest) return false;
    if (static_cast<std::uint64_t>(key) < slots.size()) {
        if (const auto target = slots[static_cast<std::size_t>(key)]) {
            build.resolve(source, role, *target);
            return false;
        }
    }
    build.update(type, source, {{std::string(role), UnresolvedReference{{{"Index", key}}}}});
    return true;
}

void bind_component_symbol_groups(LibraryImport& build, std::span<const ComponentGroupSelection> selections,
        const LibraryGroupKeys& groups, const Diagnostics& diagnostics, std::string_view format) {
    std::size_t unavailable = 0;
    for (const auto& member : selections)
        if (bind_library_group(build, member.source, member.type, member.key, groups)) ++unavailable;
    if (diagnostics.report && unavailable)
        diagnostics.report->notices.push_back({"unresolved-local-reference", std::string(format),
            "Unavailable or ambiguous symbol group selections (" + std::to_string(unavailable) + ").", {},
            "The original selectors remain available in the model.", Severity::warning, Operation::import_,
            diagnostics.file, diagnostics.label});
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
    for (const auto pin : build.children(*build.child(part, "Pins"), "Pin")) {
        const auto coordinates = library_pin_in_symbol_frame(
            {build.number("LibraryPin", pin, "X"), build.number("LibraryPin", pin, "Y")},
            build.boolean("LibraryPin", pin, "Enabled"), center);
        build.update("LibraryPin", pin, {{"X", coordinates.x}, {"Y", coordinates.y}});
    }
    for (const auto drawing : build.children(*build.child(part, "Shapes"), "Shape"))
        for (const auto point : build.children(*build.child(drawing, "Points_New"), "pt")) shift("Point", point, "X", "Y");
}

} // namespace diptrace::detail
