#include "schematic_dch_encoder.hpp"
#include "schematic_dch_revisions.hpp"
#include "schematic_simulation_layout.hpp"
#include "schematic_simulation_output.hpp"
#include "schematic_schema.hpp"

#include <algorithm>
#include <cmath>

namespace diptrace::detail {
namespace {

std::optional<Record> child(const Record& owner, std::string_view kind) {
    return owner.child_count(kind) ? std::optional{owner.child(kind)} : std::nullopt;
}

std::optional<Record> simulation_group(const std::optional<Record>& simulator, std::string_view kind) {
    return simulator ? child(*simulator, kind) : std::nullopt;
}

} // namespace

std::u16string DchEncoder::variable_path(const Record& row, std::string_view field, std::u16string_view actual,
                                        bool eligible) const {
    auto previous = text_or_empty(row, field);
    if (eligible && options_.path_variables) return options_.path_variables->select(previous, actual, project_dir_);
    return previous;
}

std::u16string DchEncoder::picture_path(const Record& shape) const {
    auto actual = text_or_empty(shape, "Picture_File");
    if (shape.integer("Type") != 11 || !actual.empty() || !text_or_empty(shape, "Picture_File_Variable").empty()) return actual;
    const auto index = shape.integer("BitmapIndex");
    if (index < 0) return actual;
    if (static_cast<std::uint64_t>(index) < options_.legacy_picture_files.size()) {
        const auto& name = options_.legacy_picture_files[static_cast<std::size_t>(index)];
        if (!name.empty()) return name;
    }
    notices_.add("unresolved-picture-reference", "DCH omits the unavailable legacy picture index.", shape,
        "Supply a picture file or an explicit table of legacy picture filenames.");
    return actual;
}

void DchEncoder::supplier(const Record& part, bool placed) {
    write_binary_design_supplier(out_, part, placed);
}

void DchEncoder::simulation_arguments(const std::optional<Record>& simulator, std::string_view group,
                                      std::span<const std::string_view> fields) {
    const SimulationArguments arguments(simulator, group, fields, "DCH");
    count(arguments.size());
    for (std::size_t index = 0; index != arguments.size(); ++index) out_.text(arguments.text(index));
}

void DchEncoder::simulation(const std::optional<Record>& simulator, const SchematicKeyPlan& keys) {
    auto mode = simulator ? simulator->integer("tp") : 0;
    if (mode == 10 && version_ < advanced_simulation_since) {
        notices_.add("digital-simulation", "Digital simulation is disabled in this DCH revision.", *simulator,
                     "The current model retains its simulation choice.");
        mode = 0;
    }
    integer(mode);
    const auto signals = simulator ? records_.children(*simulator, "signals", "signal") : std::vector<Record>{};
    count(signals.size());
    for (const auto& signal : signals) {
        const auto selection = output_signal(signal, keys);
        integer(selection.type);
        integer(selection.index);
        out_.text(signal.text("signal_display_name"));
        flags(signal, {"signal_plotted", "signal_visible"});
        colors(signal, {"signal_color"});
    }
    for (const auto& group : std::span{simulation_layout::arguments}.first(simulation_layout::arguments.size() - 1))
        simulation_arguments(simulator, group.name, group.fields);
    integer(simulator ? output_key(keys.nets, simulator->get("GroundNet")) : -1);
    out_.text(simulator ? simulator->text("gndname") : std::u16string{});
}

void DchEncoder::advanced_simulation(const std::optional<Record>& simulator, const Record& schematic) {
    const auto& digital = simulation_layout::arguments.back();
    const auto settings = simulation_group(simulator, digital.name);
    const auto& digital_defaults = simulation_defaults(digital.name);
    if (version_ >= advanced_simulation_since) simulation_arguments(simulator, digital.name, digital.fields);
    else if (settings) {
        const auto differs = [&](std::string_view field) {
            return settings->get(field, Null{}) != simulation_default(digital_defaults, field);
        };
        if (settings->child_count("Item") || std::ranges::any_of(digital.fields, differs))
            notices_.add("simulator-options", "This DCH revision omits digital arguments and advanced simulator options.",
                         *settings, "The current simulation settings remain editable.");
    }
    for (const auto& group : simulation_layout::options) {
        const auto record = simulation_group(simulator, group.name);
        const auto& defaults = simulation_defaults(group.name);
        for (const auto& field : group.fields) {
            const auto& fallback = simulation_default(defaults, field.name);
            const auto value = record ? record->get(field.name, fallback) : fallback;
            if (version_ < advanced_simulation_since) {
                if (value != fallback) notices_.add("simulator-options",
                    "This DCH revision omits digital arguments and advanced simulator options.",
                    record ? *record : schematic, "The current simulation settings remain editable.");
                continue;
            }
            switch (field.kind) {
            case FieldKind::text: out_.text(std::get<std::u16string>(value)); break;
            case FieldKind::integer: integer(std::get<std::int64_t>(value)); break;
            case FieldKind::boolean: out_.boolean(std::get<bool>(value)); break;
            default: throw std::logic_error("unsupported simulation option field");
            }
        }
    }
}

void DchEncoder::project_extensions(const Record& schematic, const SchematicKeyPlan& keys) {
    const auto settings = schematic.child("Settings");
    rounded_integer(marking_style_.font_size);
    color(marking_style_.font_color);
    out_.boolean(options_.use_part_font_color.value_or(settings.boolean("UsePartFontColor")));
    const auto placed = records_.children(schematic, "Components", "Part");
    const auto cached = cache_definitions(schematic);
    const auto shapes = records_.children(schematic, "Shapes", "Shape");
    const auto rotations = [&](const Record& part) {
        for (const auto& pin : records_.children(part, "Pins", "Pin")) integers(pin, {"PinNameRotate", "PinNumRotate"});
    };
    for (const auto& part : placed) rotations(part);
    for (const auto& definition : cached) rotations(definition.child("Part"));
    for (const auto& shape : shapes) {
        numbers(shape, {"Picture_Width", "Picture_Height", "Picture_Transparent"});
        out_.text(picture_path(shape));
        out_.boolean(shape.boolean("Picture_Proportions"));
    }
    for (const auto& part : placed) out_.boolean(records_.footprint(part).child("Model3D").boolean("KeepPins"));
    for (const auto& definition : cached) out_.boolean(definition.child("Pattern").child("Model3D").boolean("KeepPins"));
    for (const auto& part : placed) supplier(part, true);
    for (const auto& definition : cached) supplier(definition.child("Part"), false);
    for (const auto& part : placed) {
        const auto record = child(part, "Suppliers");
        const bool absent = !record || !record->has("MainSupplier");
        if (absent) notices_.add("supplier-preference-default", "An absent main-supplier preference uses the export default.",
            part, "The default is represented in the output.", Severity::info);
        out_.boolean(record ? optional_boolean(*record, "MainSupplier", options_.default_main_supplier)
                            : options_.default_main_supplier);
    }
    for (const auto& part : placed) {
        const bool eligible = part.boolean("Enabled");
        out_.text(variable_path(part, "LibPath_Variable", part.text("LibPath"), eligible));
        const auto model = records_.footprint(part).child("Model3D");
        out_.text(variable_path(model, "Model3DFile_Variable", model.text("Model3DFile"), eligible));
    }
    for (const auto& shape : shapes)
        out_.text(variable_path(shape, "Picture_File_Variable", picture_path(shape), shape.boolean("Enabled")));
    const bool custom = schematic.integer("ProjectLibs_Type") == 2;
    for (const auto& [collection, kind] : {std::pair{"ProjectLibs_Folders", "Folder"}, {"ProjectLibs_Libs", "Lib"}})
        for (const auto& path : records_.children(schematic, collection, kind))
            out_.text(variable_path(path, "VariablePath", path.text("Path"), custom));
    if (const auto cache = child(schematic, "CacheLib"))
        for (const auto& slot : records_.children(*cache, "Slots", "Slot")) {
            out_.text(variable_path(slot, "VariablePath", slot.text("LibPath"), slot.child_count("Definition") != 0));
            const auto model = slot.child("Definition").child("Pattern").child("Model3D");
            out_.text(text_or_empty(model, "Model3DFile_Variable"));
            if (options_.diagnostics.report)
                for (std::size_t index = 1, count = slot.child_count("Definition"); index < count; ++index) {
                    const auto variant = slot.child("Definition", index).child("Pattern").child("Model3D");
                    const auto expression = text_or_empty(variant, "Model3DFile_Variable");
                    if (!expression.empty() && expression != variant.text("Model3DFile"))
                        notices_.add("cached-secondary-model-path", "DCH saves one variable model path per cache slot.",
                                     variant, "Literal model names and the primary variable path are retained.");
                }
        }
    out_.text(project_dir_);
    simulation(child(schematic, "ssimulator"), keys);
}

void DchEncoder::recent_extensions(const Record& schematic) {
    const auto nets = records_.children(schematic, "Nets", "Net");
    for (std::size_t i = 0; i < nets.size(); ++i) {
        const auto id = nets[i].integer("HiddenId");
        if (version_ >= net_identity_since) integer(id);
        else if (id != static_cast<std::int64_t>(i))
            notices_.add("net-hidden-id", "This DCH revision omits the persistent net ID.", nets[i],
                         "The current net ID remains unchanged.");
    }
    const auto placed = records_.children(schematic, "Components", "Part");
    const auto cached = cache_definitions(schematic);
    const auto pad_links = [&](const Record& pattern) {
        const auto pad_count = records_.children(pattern, "Pads", "Pad").size();
        for (const auto& shape : records_.children(pattern, "Shapes", "Shape")) {
            if (version_ >= pattern_pad_links_since) integer(ordinal_key(shape, "Pad", "PadId", pad_count));
            else if (shape.integer("PadId") != -1)
                notices_.add("shape-pad-id", "This DCH revision omits the drawing's pad association.", shape,
                             "The current association remains editable.");
        }
    };
    for (const auto& part : placed) pad_links(records_.footprint(part));
    for (const auto& definition : cached) pad_links(definition.child("Pattern"));

    const auto settings = schematic.child("Settings");
    const auto net_size = settings.number("NetNameFontSize");
    if (version_ >= net_font_size_since) rounded_integer(net_size);
    else if (net_size != 4.)
        notices_.add("net-name-font", "This DCH revision uses the default net-name font size.", settings,
                     "The current net-name font size remains editable.");
    advanced_simulation(child(schematic, "ssimulator"), schematic);
    const auto shapes = records_.children(schematic, "Shapes", "Shape");
    for (const auto& shape : shapes) {
        const auto flip = optional_boolean(shape, "PictureFlipped", false);
        if (version_ >= picture_flip_since) out_.boolean(flip);
        else if (flip) notices_.add("picture-flipped", "This DCH revision omits picture flipping.", shape,
                                   "The current picture flip remains editable.");
    }
    const auto font_value = [&](const Record& owner, std::string_view size, double value, bool monospaced, bool has_mono) {
        if (version_ >= detailed_fonts_since) {
            if (has_mono) out_.boolean(monospaced);
            out_.number(value);
        } else {
            if (monospaced) notices_.add("monospaced-font", "This DCH revision omits the monospaced font choice.", owner,
                                         "The current font style remains editable.");
            if (std::trunc(value) != value && (size != "NetNameFontSize" || version_ >= net_font_size_since))
                notices_.add("fractional-font-size", "This DCH revision rounds font sizes to integral values.", owner,
                             "The current font size remains editable.");
        }
    };
    const auto font = [&](const Record& owner, std::string_view size, std::string_view mono = {}) {
        font_value(owner, size, owner.number(size), !mono.empty() && optional_boolean(owner, mono, false), !mono.empty());
    };
    const auto symbol_fonts = [&](const Record& owner, bool placed_symbol) {
        for (const auto& pin : records_.children(owner, "Pins", "Pin")) font(pin, "NameFontSize", "NameFontMono");
        for (const auto& shape : symbol_drawing_rows(owner, placed_symbol)) {
            if (const auto* caption = shape.caption)
                font_value(shape.source.valid() ? shape.source : owner, "FontSize", caption->style.font_size, caption->style.monospaced, true);
            else font(shape.source, "FontSize", "FontMono");
        }
    };
    const auto footprint_fonts = [&](const Record& owner) {
        for (const auto& shape : records_.children(owner, "Shapes", "Shape")) font(shape, "FontSize", "FontMono");
        for (const auto& dimension : records_.children(owner, "Dimensions", "Dimension")) font(dimension, "FontSize", "FontMono");
    };
    for (const auto& part : placed) {
        font(part, "MarkingFontSize");
        symbol_fonts(part, true);
        footprint_fonts(records_.footprint(part));
    }
    for (const auto& shape : shapes) font(shape, "FontSize", "FontMono");
    for (const auto& table : records_.children(schematic, "Tables", "Table")) {
        font(table, "DefFontSize", "DefFontMono");
        for (const auto& cell : records_.children(table, "Cells", "Cell")) font(cell, "FontSize", "FontMono");
    }
    font_value(settings, "PartFontSize", marking_style_.font_size, marking_style_.monospaced, true);
    for (const auto field : {"PinNumberFont", "BusConnectionFont", "NetNameFontSize"}) font(settings, field);
    for (const auto& page : records_.children(schematic, "Pages", "Page")) {
        font(page, "ZoneFontSize");
        for (const auto& title : records_.children(page, "TitleBlocks", "TitleBlock"))
            for (const auto& content : records_.children(title, "Contents", "Content")) font(content, "FontSize", "FontMono");
    }
    for (const auto& definition : cached) {
        symbol_fonts(definition.child("Part"), false);
        footprint_fonts(definition.child("Pattern"));
    }
}

} // namespace diptrace::detail
