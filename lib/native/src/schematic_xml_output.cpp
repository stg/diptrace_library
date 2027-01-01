#include "schematic_xml_encoder.hpp"
#include "xml_output.hpp"
#include "schematic_marking_layout.hpp"
#include "schematic_schema.hpp"
#include "schematic_simulation_layout.hpp"
#include "xml_footprint_output.hpp"
#include "generated/schematic_revisions.inc"

#include <diptrace/detail/numeric.hpp>

#include <algorithm>
#include <tuple>
#include <type_traits>

namespace diptrace::detail {
namespace {

LengthUnit display_units(const Record& settings) {
    const bool mm = optional_boolean(settings, "UnitsMM", false);
    const bool mil = optional_boolean(settings, "UnitsMIL", false);
    const bool inch = optional_boolean(settings, "UnitsINCH", false);
    if (mm + mil + inch != 1) return LengthUnit::mm;
    return mil ? LengthUnit::mil : inch ? LengthUnit::inch : LengthUnit::mm;
}

constexpr std::string_view show[]{"Common", "Show", "Hide"};
constexpr std::string_view align[]{"Common", "Center", "Top", "Bottom", "Left", "Right", "Corner", "Auto", "Position"};

void report_omitted_marking_attributes(const Record& design, const ExportNotices& notices,
        std::u16string_view family, std::int64_t color) {
    for (const auto& part : schematic_children(design, "Components", "Part")) {
        if (!part.boolean("Enabled")) continue;
        for (const auto& shape : schematic_children(part, "Shapes", "Shape")) {
            if (!shape.boolean("Enabled") || shape.integer("Type") != 10 || !shape.boolean("MarkingGenerated")) continue;
            const std::pair<bool, std::string_view> differences[]{
                {shape.has("FontName") && shape.text("FontName") != family, "FontName"},
                {optional_integer(shape, "FontColor", color) != color, "FontColor"},
                {optional_number(shape, "PenWidth", 1.) != 1., "PenWidth"},
                {optional_number(shape, "LineSpacing", 1.) != 1., "LineSpacing"},
                {optional_integer(shape, "TextAlign", -1) != -1, "TextAlign"},
                {optional_boolean(shape, "Locked", false), "Locked"},
                {!std::holds_alternative<Null>(shape.get("GroupRef")) || optional_integer(shape, "Group", -1) != -1, "Group"}
            };
            std::string fields;
            for (const auto& [differs, name] : differences) {
                if (!differs) continue;
                if (!fields.empty()) fields.append(", ");
                fields.append(name);
            }
            if (!fields.empty()) {
                notices.add("generated-marking-attributes", "DCHXML omits individual automatic marking settings.",
                    shape, "The marking definition remains available. The omitted settings are " + fields + ".");
            }
        }
    }
}

} // namespace

SchematicXmlEncoder::SchematicXmlEncoder(xml::Writer& output, const Record& schematic, const SchematicXmlOutputOptions& options,
        int version, std::string_view declaration)
    : design_(schematic), options_(options), version_(version), declaration_(declaration),
      units_(options.units.value_or(display_units(schematic.child("Settings")))),
      project_dir_(options.project_dir.value_or(schematic.text("ProjectDir"))),
      out_(output), notices_(options.diagnostics, "dchxml"), records_(schematic, SchematicOutputProfile::xml, &notices_),
      keys_(schematic, &records_, &notices_, true) {}

void SchematicXmlEncoder::attr(std::string_view name, const Value& value) {
    std::visit([&](const auto& item) {
        using Type = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<Type, std::u16string> || std::is_same_v<Type, double>
                      || std::is_same_v<Type, std::int64_t> || std::is_same_v<Type, bool>)
            out_.attribute(name, item);
        else throw std::invalid_argument("XML attribute requires a scalar: " + std::string(name));
    }, value);
}

void SchematicXmlEncoder::field(std::string_view name, const Value& value) {
    out_.begin(name);
    std::visit([&](const auto& item) {
        using Type = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<Type, std::u16string>) out_.text(item);
        else if constexpr (std::is_same_v<Type, double>) out_.number_text(item);
        else if constexpr (std::is_same_v<Type, std::int64_t>) out_.integer_text(item);
        else if constexpr (std::is_same_v<Type, bool>) out_.text(item ? "Y" : "N");
        else throw std::invalid_argument("XML field requires a scalar: " + std::string(name));
    }, value);
    out_.end();
}

void SchematicXmlEncoder::label(std::string_view name, std::string_view value) {
    out_.begin(name);
    out_.text(value);
    out_.end();
}

void SchematicXmlEncoder::flag(const Record& row, std::string_view name, std::string_view property) {
    if (row.boolean(property.empty() ? name : property)) out_.attribute(name, true);
}

void SchematicXmlEncoder::point(double x, double y, std::string_view x_name, std::string_view y_name) {
    const auto p = units_.xml_point({x, y});
    out_.attribute(x_name, p.x);
    out_.attribute(y_name, p.y);
}

void SchematicXmlEncoder::bounds(std::span<const double, 4> values) {
    point(values[0], values[1], "X1", "Y1");
    point(values[2], values[3], "X2", "Y2");
}

void SchematicXmlEncoder::location(const Record& row, bool sheet_required) {
    const auto sheet = row.get("Sheet");
    if (const auto* target = std::get_if<Record>(&sheet)) out_.attribute("Sheet", keys_.ordinal(*target));
    else if (sheet_required || !std::holds_alternative<Null>(sheet)) throw ReferenceError("XML sheet is unavailable at " + row.path());
    else out_.attribute("Sheet", -1);
    const auto group = row.get("GroupRef");
    if (const auto* target = std::get_if<Record>(&group)) out_.attribute("Group", keys_.groups.at(*target));
    else if (!std::holds_alternative<Null>(group)) throw ReferenceError("XML group is unavailable at " + row.path());
}

void SchematicXmlEncoder::path(std::string_view name, std::u16string actual, std::u16string variable, bool expand) {
    if (expand && options_.path_variables) variable = options_.path_variables->select(variable, actual, project_dir_);
    if (variable.find_first_not_of(u' ') == std::u16string::npos) variable = actual;
    out_.begin(name);
    field("Path", actual);
    field("Var", variable);
    out_.end();
}

void SchematicXmlEncoder::project_libraries() {
    out_.begin("ProjectLibs");
    out_.attribute("Sorted", design_.boolean("ProjectLibs_Sorted"));
    const bool expand = design_.integer("ProjectLibs_Type") == 2;
    for (const auto& [collection, name, kind] : {std::tuple{"ProjectLibs_Folders", "Folders", "Folder"},
            {"ProjectLibs_Libs", "Libs", "Lib"}}) {
        const auto entries = schematic_children(design_, collection, kind);
        if (entries.empty()) continue;
        out_.begin(name);
        for (const auto& entry : entries)
            path(kind, entry.text("Path"), std::get<std::u16string>(entry.get("VariablePath", u"")), expand);
        out_.end();
    }
    out_.end();
}

void SchematicXmlEncoder::font_size(const Record& row, double size, bool mono, std::string_view legacy, bool attribute) {
    const auto rounded = round_integral(size);
    const auto emit = [&](std::string_view name, const Value& value) {
        if (attribute) attr(name, value);
        else field(name, value);
    };
    emit(legacy, rounded);
    if (version_ >= 52) {
        emit(legacy == "MarkingFontSize" ? "MarkingFontSizeFloat" : "FontSizeFloat", size);
        if (mono) emit("FontMono", true);
    } else {
        if (size != rounded) notices_.add("fractional-font-size", "This DCHXML revision stores an integral font size.",
            row, "The current size remains available in the model.");
        if (mono) notices_.add("monospaced-font", "This DCHXML revision omits the monospaced choice.",
            row, "The current font choice remains available in the model.");
    }
}

void SchematicXmlEncoder::markings(const Record& settings) {
    const auto style = options_.marking_style ? *options_.marking_style : schematic::MarkingStyle{
        .font_size = optional_number(settings, "PartFontSize", 2.), .font_width = design_.number("PartFontWidth"),
        .font_scale = design_.number("PartFontScale"), .vector = design_.boolean("PartFontVector"),
        .font_color = optional_integer(settings, "PartFontColor", 0),
        .monospaced = optional_boolean(settings, "PartFontMono", false)};
    const auto family = options_.marking_style ? std::optional{style.font_name} : schematic_marking_family(design_);
    const auto use_color = options_.use_part_font_color.value_or(optional_boolean(settings, "UsePartFontColor", false));
    if (notices_.enabled())
        report_omitted_marking_attributes(design_, notices_, family.value_or(std::u16string{}), use_color ? style.font_color : 0);
    out_.begin("Markings");
    field("FontVector", style.vector);
    if (family) field("FontName", *family);
    font_size(settings, style.font_size, style.monospaced, "FontSize", false);
    field("FontWidth", style.font_width < 0. ? style.font_width : units_.from_shared(style.font_width));
    field("FontScale", style.font_scale);
    field("UsePartFontColor", use_color);
    field("FontColor", style.font_color);
    for (const std::string_view name : {"RefDes", "Name", "Value", "Manufacturer", "Datasheet"}) {
        const auto tag = std::string(name) + "Global";
        const auto values = std::get<Tuple>(design_.get("Show" + std::string(name) + "_Global"));
        out_.begin(tag);
        out_.attribute("Show", xml_label(std::get<std::int64_t>(values.front()), show));
        if (name == "RefDes" || name == "Name")
            out_.attribute("ShowPart", xml_label(std::get<std::int64_t>(values[1]), show));
        out_.attribute("Align", xml_label(std::get<std::int64_t>(values.back()), align));
        out_.end();
    }
    const auto fields = project_user_field_choices(design_, options_.refresh_user_fields, options_.additional_user_fields, &notices_);
    if (!fields.empty()) {
        out_.begin("AddFieldsGlobal");
        for (const auto& row : fields) {
            out_.begin("AddField");
            out_.attribute("Show", xml_label(row.choice.show, show));
            out_.attribute("Align", xml_label(row.choice.align, align));
            field("Name", row.choice.name);
            field("Value", row.choice.key);
            out_.end();
        }
        out_.end();
    }
    out_.end();
}

void SchematicXmlEncoder::settings() {
    const auto settings = design_.child("Settings");
    const auto first = [&](std::string_view left, std::string_view right) {
        const auto chosen = settings.boolean(left);
        if (chosen == settings.boolean(right)) throw std::invalid_argument("DCHXML requires a unique setting for " + std::string(left));
        return chosen;
    };
    out_.begin("Settings");
    markings(settings);
    out_.begin("Grid");
    field("Visible", settings.boolean("GridEnabled"));
    field("Snap", options_.grid_snap.value_or(optional_boolean(settings, "GridSnap", true)));
    field("Size", units_.from_shared(settings.number("GridSize")));
    out_.end();
    out_.begin("Origin");
    field("Visible", settings.boolean("OriginEnabled"));
    field("AxisColor", settings.integer("clAxis"));
    const auto origin = units_.xml_point({design_.number("OriginX"), design_.number("OriginY")});
    field("X", origin.x);
    field("Y", origin.y);
    out_.end();
    out_.begin("LineWidth");
    for (const auto& [name, own] : {std::pair{"Wire", "WireLineWidth"}, {"NodeSize", "NodeSize"}, {"Bus", "BusLineWidth"},
            {"Table", "TableLineWidth"}, {"Titles", "TitlesLineWidth"}})
        field(name, units_.from_shared(settings.number(own)));
    out_.end();
    out_.begin("BusConnections");
    label("Show", first("BusConNetName", "BusConNetNumber") ? "NetName" : "Number");
    label("Position", first("BusConAbove", "BusConBelow") ? "Above" : "Below");
    font_size(settings, settings.number("BusConnectionFont"), false, "FontSize", false);
    out_.end();
    out_.begin("PinNumbers");
    out_.attribute("Visible", first("ShowPinNumbers", "HidePinNumbers"));
    font_size(settings, settings.number("PinNumberFont"), false, "Font", true);
    out_.end();
    if (version_ >= 49) {
        out_.begin("NetName");
        font_size(settings, optional_number(settings, "NetNameFontSize", 4.), false, "FontSize", true);
        out_.end();
    } else if (optional_number(settings, "NetNameFontSize", 4.) != 4.) {
        notices_.add("net-name-font", "This DCHXML revision omits net name font size.", settings,
            "The current font size remains available in the model.");
    }
    field("HidePower", design_.boolean("HidePower"));
    field("ProjectDir", project_dir_);
    out_.end();
}

void SchematicXmlEncoder::erc(const Record& settings) {
    out_.begin("ERC");
    for (const auto& [name, own] : {std::pair{"CheckPinType", "ERC_PinType"}, {"CheckNotConnected", "ERC_NotConnected"},
            {"CheckSinglePin", "ERC_SinglePin"}, {"CheckShort", "ERC_Short"}, {"CheckPinSuperimpose", "ERC_PinSuperimpose"}})
        out_.attribute(name, settings.boolean(own));
    field("VCCTemplate", settings.text("ERC_VCCTemplate"));
    field("GNDTemplate", settings.text("ERC_GNDTemplate"));
    out_.end();
}

void SchematicXmlEncoder::simulator() {
    const auto source = design_.child("ssimulator");
    auto mode = source.integer("tp");
    static const auto defaults = default_schematic_simulator();
    constexpr std::string_view types[]{"None", "Small-Signal AC", "DC Transfer Function", "None", "Noise",
        "None", "None", "None", "None", "Transient", "Digital"};
    const auto signals = schematic_children(source, "signals", "signal");
    const auto arguments = [&](const auto& group) {
        return source.child_count(group.name) ? std::optional{source.child(group.name)} : std::nullopt;
    };
    const auto differs = [&](const ChildInit& group, bool preserve_presence = false) {
        if (!source.child_count(group.name)) return false;
        const auto row = source.child(group.name);
        return row.child_count() != 0 || std::ranges::any_of(group.record.values,
            [&](const auto& value) {
                return row.has(value.name) ? row.get(value.name) != value.value : preserve_presence;
            });
    };
    if (version_ < 50) {
        if (std::ranges::any_of(defaults.children, [&](const ChildInit& group) {
                return (group.name.starts_with("Options") || group.name == "sim_digital") && differs(group);
            }))
            notices_.add("simulator-options", "This DCHXML revision omits advanced simulator options.", source,
                "The current options and digital arguments remain available in the model.");
        if (mode == 10) {
            notices_.add("digital-simulation", "This DCHXML revision cannot activate digital simulation.", source,
                "The current simulator remains available in the model.");
            mode = 0;
        }
    }
    if (version_ < 50 && mode <= 0) {
        if (!signals.empty() || !source.text("gndname").empty() || !std::holds_alternative<Null>(source.get("GroundNet"))
                || std::ranges::any_of(defaults.children, [&](const ChildInit& group) {
                    return group.name.starts_with("sim_") && group.name != "sim_digital" && differs(group, true);
                }))
            notices_.add("inactive-simulator", "This DCHXML revision omits an inactive simulator.", source,
                "Simulator settings remain available in the model.");
        return;
    }
    out_.begin("Simulator");
    out_.attribute("Type", mode == 10 && version_ < 52 ? "10" : xml_label(mode, types));
    out_.attribute("GndNetId", output_key(keys_.nets, source.get("GroundNet")));
    if (!signals.empty()) {
        out_.begin("Signals");
        for (const auto& signal : signals) {
            const auto [kind, index] = output_signal(signal, keys_);
            if (kind != 0 && kind != 1) throw std::invalid_argument("DCHXML simulator signal requires current or voltage");
            out_.begin("Signal");
            out_.attribute("Type", kind == 0 ? "Current" : "Voltage");
            out_.attribute("Id", index);
            out_.attribute("Plotted", signal.boolean("signal_plotted"));
            out_.attribute("Visible", signal.boolean("signal_visible"));
            out_.attribute("Color", signal.integer("signal_color"));
            field("DisplayName", signal.text("signal_display_name"));
            out_.end();
        }
        out_.end();
    }
    for (const auto& group : simulation_layout::arguments) {
        const auto row = arguments(group);
        const bool digital = group.name == "sim_digital";
        if ((!row && !digital) || (digital && version_ < 50)) continue;
        const auto fallback = digital ? std::ranges::find(defaults.children, group.name, &ChildInit::name) : defaults.children.end();
        if (digital && version_ < 52 && differs(*fallback))
            notices_.add("dchxml-reader-digital-arguments", "Older XML readers can reset the saved digital arguments.", *row,
                "The output retains the digital arguments.");
        out_.begin(group.type);
        bool gap = false;
        for (std::size_t i = 0; i < group.fields.size(); ++i) {
            const auto name = group.fields[i];
            if (row && !row->has(name)) { gap = true; continue; }
            if (gap) throw std::invalid_argument("DCHXML simulator arguments require an ordered prefix at " + row->path());
            field(digital && version_ < 52 && i == 3 ? "Item" : name, row ? row->get(name) : fallback->record.values[i].value);
        }
        if (row) {
            if (gap && row->child_count("Item"))
                throw std::invalid_argument("DCHXML extra simulator arguments require the named prefix at " + row->path());
            for (const auto& item : row->children("Item")) field("Item", item.text("Value"));
        }
        out_.end();
    }
    if (version_ >= 50)
        for (const auto& group : simulation_layout::options) {
            out_.begin(group.name);
            if (source.child_count(group.name)) {
                const auto row = source.child(group.name);
                for (const auto& item : group.fields)
                    if (item.kind != FieldKind::text && row.has(item.name)) attr(item.name, row.get(item.name));
                for (const auto& item : group.fields)
                    if (item.kind == FieldKind::text && row.has(item.name)) field(item.name, row.get(item.name));
            }
            out_.end();
        }
    field("GndNetName", source.text("gndname"));
    out_.end();
}

} // namespace diptrace::detail

namespace diptrace::schematic {
namespace {
constexpr auto output_versions = [] {
    std::array<int, std::size(detail::schematic_xml_output_versions)> result{};
    for (std::size_t i = 0; i < result.size(); ++i) result[i] = detail::schematic_xml_output_versions[i].schema;
    return result;
}();
} // namespace

std::span<const int> xml_write_versions() noexcept { return output_versions; }
int xml_default_write_version() noexcept { return detail::schematic_xml_default_output_version; }

std::string_view xml_write_declaration(int version) {
    const auto selected = std::ranges::find(detail::schematic_xml_output_versions, version, &detail::SchematicXmlRevision::schema);
    if (selected == std::end(detail::schematic_xml_output_versions))
        throw UnsupportedFileError("unsupported DCHXML output schema", "schematic", "dchxml", version, "version");
    return selected->declaration;
}

namespace {
std::string write_document(std::ostream* stream, const Document& document, const XmlOutputContext& options) {
    return detail::write_xml(stream, options.diagnostics, "dchxml", {}, [&](xml::Writer& output) {
        const auto version = options.version.value_or(xml_default_write_version());
        const auto declaration = xml_write_declaration(version);
        if (document.schema() != schematic::schema()) throw std::invalid_argument("DCHXML output requires a schematic document");
        document.validate();
        detail::SchematicXmlEncoder(output, document.root().child("Schematic"), options, version, declaration).encode();
    });
}
}

std::string write_dchxml(const Document& document, const XmlOutputContext& options) {
    return write_document(nullptr, document, options);
}
void write_dchxml_to(std::ostream& stream, const Document& document, const XmlOutputContext& options) {
    (void)write_document(&stream, document, options);
}

} // namespace diptrace::schematic
