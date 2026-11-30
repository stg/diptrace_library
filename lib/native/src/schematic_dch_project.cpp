#include "schematic_dch_input.hpp"

#include <diptrace/detail/catalogue_codec.hpp>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

constexpr int marking_fonts_since = 41;
constexpr int suppliers_since = 43;
constexpr int supplier_preference_since = 44;
}

void DchInput::supplier(Node symbol, bool placed) {
    read_design_supplier(input_, rows_, symbol, placed, version_ >= suppliers_since);
}

void DchInput::project_extensions(const DchPreamble& head, Node settings_record,
        std::span<const DchCachedDefinition> definitions, std::int64_t legacy_marking_size) {
    const auto parts = rows_.children(head.components, "Part");
    const auto shapes = rows_.children(*rows_.child(head.schematic, "Shapes"), "Shape");
    if (version_ >= marking_fonts_since) {
        rows_.update("Settings", settings_record, {{"PartFontSize", integer()}, {"PartFontColor", std::int64_t{input_.color()}},
            {"UsePartFontColor", input_.boolean()}});
        const auto read_rotation = [&](Node symbol, std::string_view type) {
            for (const auto pin : rows_.children(*rows_.child(symbol, "Pins"), "Pin"))
                rows_.update(type, pin, {{"PinNameRotate", integer()}, {"PinNumRotate", integer()}});
        };
        for (const auto part : parts) read_rotation(part, "Pin");
        for (const auto& definition : definitions) read_rotation(definition.symbol, "CachedPin");
    } else {
        rows_.update("Settings", settings_record, {{"PartFontSize", legacy_marking_size}, {"PartFontColor", std::int64_t{0}},
            {"UsePartFontColor", false}});
    }

    const bool pictures_saved = version_ >= file_backed_pictures_since;
    for (const auto shape : shapes) {
        rows_.update("SheetDrawing", shape, {{"Picture_Width", pictures_saved ? input_.number() : 1.},
            {"Picture_Height", pictures_saved ? input_.number() : 1.}, {"Picture_Transparent", pictures_saved ? input_.number() : 0.},
            {"Picture_File", pictures_saved ? text() : std::u16string{}}, {"Picture_Proportions", pictures_saved && input_.boolean()}});
    }
    const auto placed_model = [&](Node part) {
        return *rows_.child(*rows_.child(part, "Pattern"), "Model3D");
    };
    for (const auto part : parts)
        rows_.update("Model3D", placed_model(part), {{"KeepPins", pictures_saved && input_.boolean()}});
    for (const auto& definition : definitions)
        rows_.update("Model3D", *rows_.child(definition.footprint.pattern, "Model3D"),
            {{"KeepPins", pictures_saved && input_.boolean()}, {"Model3DFile_Variable", u""}});

    for (const auto part : parts) supplier(part, true);
    for (const auto& definition : definitions) supplier(definition.symbol, false);
    if (version_ >= supplier_preference_since)
        for (const auto part : parts)
            rows_.update("Suppliers", *rows_.child(part, "Suppliers"), {{"MainSupplier", input_.boolean()}});

    const bool variable_paths = version_ >= variable_paths_since;
    const auto resource_path = [&](Node owner, std::string_view type, std::string_view path, std::string_view variable) {
        auto value = variable_paths ? Value{text()} : rows_.get(type, owner, path);
        rows_.update(type, owner, {{std::string(variable), std::move(value)}});
    };
    for (const auto part : parts) {
        resource_path(part, "Part", "LibPath", "LibPath_Variable");
        resource_path(placed_model(part), "Model3D", "Model3DFile", "Model3DFile_Variable");
    }
    for (const auto shape : shapes) resource_path(shape, "SheetDrawing", "Picture_File", "Picture_File_Variable");
    for (const auto& [collection, kind] : {std::pair{"ProjectLibs_Folders", "Folder"}, {"ProjectLibs_Libs", "Lib"}})
        if (const auto records = rows_.child(head.schematic, collection))
            for (const auto path : rows_.children(*records, kind)) resource_path(path, "LibraryPath", "Path", "VariablePath");
    if (const auto cache = rows_.child(head.schematic, "CacheLib")) {
        for (const auto slot : rows_.children(*rows_.child(*cache, "Slots"), "Slot")) {
            resource_path(slot, "LibrarySlot", "LibPath", "VariablePath");
            const auto variants = rows_.children(slot, "Definition");
            if (variable_paths) {
                const auto model = *rows_.child(*rows_.child(variants.front(), "Pattern"), "Model3D");
                rows_.update("Model3D", model, {{"Model3DFile_Variable", text()}});
            } else if (variants.empty())
                rows_.update("LibrarySlot", slot, {{"Model3DFile_Variable", u""}});
        }
    }
    if (variable_paths) rows_.update("Schematic", head.schematic, {{"ProjectDir", text()}});
}

} // namespace diptrace::detail
