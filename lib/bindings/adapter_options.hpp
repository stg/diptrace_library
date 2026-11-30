#pragma once

#include <diptrace/io.hpp>

#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/string_view.h>

#include <charconv>
#include <cmath>
#include <map>
#include <type_traits>

namespace diptrace::bindings {
namespace nb = nanobind;

using DecodeText = std::u16string (*)(nb::handle);

class Options {
public:
    Options(const nb::dict& values, DecodeText text) : text(text) {
        for (const auto [key, value] : values)
            remaining_.emplace(nb::cast<std::string>(key), nb::borrow<nb::object>(value));
    }

    bool contains(std::string_view key) const { return remaining_.contains(key); }

    template<class T, class Convert>
    void get(std::string_view key, T& output, Convert convert) {
        const auto found = remaining_.find(key);
        if (found == remaining_.end()) return;
        if (!found->second.is_none()) output = convert(found->second);
        remaining_.erase(found);
    }
    template<class T>
    void get(std::string_view key, T& output) {
        get(key, output, [](nb::handle value) { return nb::cast<T>(value); });
    }
    void finish() const {
        if (!remaining_.empty())
            throw std::invalid_argument("unsupported settings for this adapter: " + remaining_.begin()->first);
    }

    DecodeText text;
private:
    std::map<std::string, nb::object, std::less<>> remaining_;
};

inline nb::tuple sequence(nb::handle value) {
    if (!PyList_Check(value.ptr()) && !PyTuple_Check(value.ptr()))
        throw nb::type_error("expected a list or tuple of adapter settings");
    return nb::tuple(value);
}

inline nb::tuple row(nb::handle value, std::size_t count) {
    auto items = sequence(value);
    if (items.size() != count) throw std::invalid_argument("incorrect number of adapter setting values");
    return items;
}

inline LengthUnit units(nb::handle value) { return length_unit(nb::cast<std::string_view>(value)); }

inline PathVariables paths(nb::handle value, DecodeText decode) {
    Options settings(nb::cast<nb::dict>(value), decode);
    PathVariables result;
    settings.get("main_dir", result.main_dir, decode);
    settings.get("program_docs", result.program_docs, decode);
    settings.get("my_docs", result.my_docs, decode);
    settings.get("standardlibs", result.standardlibs);
    settings.get("maindir", result.maindir);
    settings.get("programdocs", result.programdocs);
    settings.get("mydocs", result.mydocs);
    settings.get("custom", result.custom, [decode](nb::handle entries) {
        std::vector<PathVariable> custom;
        for (const auto entry : sequence(entries)) {
            const auto item = row(entry, 3);
            custom.push_back({decode(item[0]), decode(item[1]), nb::cast<bool>(item[2])});
        }
        return custom;
    });
    settings.finish();
    return result;
}

inline schematic::MarkingStyle markings(nb::handle value, DecodeText decode) {
    Options settings(nb::cast<nb::dict>(value), decode);
    schematic::MarkingStyle result;
    settings.get("font_size", result.font_size);
    settings.get("font_width", result.font_width);
    settings.get("font_scale", result.font_scale);
    settings.get("vector", result.vector);
    settings.get("font_color", result.font_color);
    settings.get("font_name", result.font_name, decode);
    settings.get("mono", result.monospaced);
    settings.get("pen_width", result.pen_width);
    settings.finish();
    return result;
}

inline double width(nb::handle value) {
    const auto number = nb::cast<double>(value);
    if (!std::isfinite(number)) throw std::invalid_argument("line widths must be finite");
    return number;
}

inline std::int64_t layer_key(nb::handle value) {
    if (!PyUnicode_Check(value.ptr())) return nb::cast<std::int64_t>(value);
    const auto text = nb::cast<std::string_view>(value);
    std::int64_t layer;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), layer);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
        throw std::invalid_argument("line width keys must be layer numbers");
    return layer;
}

inline void line_widths(Options& settings, std::function<double(std::int64_t)>& output) {
    std::map<std::int64_t, double> by_layer;
    std::optional<double> fallback;
    settings.get("line_widths", by_layer, [](nb::handle value) {
        std::map<std::int64_t, double> widths;
        for (const auto [key, size] : nb::cast<nb::dict>(value)) {
            if (!widths.emplace(layer_key(key), width(size)).second)
                throw std::invalid_argument("duplicate layer in line width settings");
        }
        return widths;
    });
    if (settings.contains("line_width") && settings.contains("default_line_width"))
        throw std::invalid_argument("select one default line width");
    settings.get("line_width", fallback, width);
    settings.get("default_line_width", fallback, width);
    if (!by_layer.empty() || fallback)
        output = [by_layer = std::move(by_layer), fallback](std::int64_t layer) {
            const auto found = by_layer.find(layer);
            if (found != by_layer.end()) return found->second;
            if (fallback) return *fallback;
            throw std::invalid_argument("no line width configured for layer " + std::to_string(layer));
        };
}

template<class Context>
Context export_settings(Options& settings) {
    Context result{};
    const auto text = settings.text;
    if constexpr (requires { result.units; }) settings.get("units", result.units, units);
    if constexpr (requires { result.project_dir; }) settings.get("project_dir", result.project_dir, text);
    if constexpr (requires { result.grid_snap; }) settings.get("grid_snap", result.grid_snap);
    if constexpr (requires { result.use_part_font_color; }) settings.get("use_part_font_color", result.use_part_font_color);
    if constexpr (requires { result.compact_inactive; }) settings.get("compact_inactive", result.compact_inactive);
    if constexpr (requires { result.active_sheet; }) settings.get("active_sheet", result.active_sheet);
    if constexpr (requires { result.default_main_supplier; }) settings.get("default_main_supplier", result.default_main_supplier);
    if constexpr (requires { result.refresh_user_fields; }) settings.get("refresh_user_fields", result.refresh_user_fields);
    if constexpr (requires { result.target_application; }) settings.get("target_application", result.target_application);
    if constexpr (requires { result.path_variables; })
        settings.get("path_variables", result.path_variables, [text](nb::handle value) { return paths(value, text); });
    if constexpr (requires { result.marking_style; })
        settings.get("marking_style", result.marking_style, [text](nb::handle value) { return markings(value, text); });
    if constexpr (requires { result.legacy_picture_files; })
        settings.get("legacy_picture_files", result.legacy_picture_files, [text](nb::handle values) {
            std::vector<std::u16string> files;
            for (const auto file : sequence(values)) files.push_back(text(file));
            return files;
        });
    if constexpr (requires { result.additional_user_fields; })
        settings.get("additional_user_fields", result.additional_user_fields, [text](nb::handle values) {
            std::vector<schematic::UserFieldChoice> fields;
            for (const auto item : sequence(values)) {
                const auto field = row(item, 4);
                fields.push_back({text(field[0]), text(field[1]), nb::cast<std::int64_t>(field[2]), nb::cast<std::int64_t>(field[3])});
            }
            return fields;
        });
    if constexpr (requires { result.legacy_labels; })
        settings.get("legacy_text_slots", result.legacy_labels, [text](nb::handle value) {
            const auto items = row(value, 6);
            schematic::LegacyLabelSlots slots{};
            for (std::size_t i = 0; i < slots.size(); ++i)
                slots[i] = {nb::cast<std::int64_t>(items[i]), nb::cast<std::int64_t>(items[i+2]), text(items[i+4])};
            return slots;
        });
    if constexpr (requires { line_widths(settings, result.line_width); })
        line_widths(settings, result.line_width);
    if constexpr (std::is_same_v<Context, pcb::DipOutputContext>) {
        settings.get("font_size", result.font_size, width);
        settings.get("grid_size", result.grid_size, width);
        settings.get("line_width", result.line_width, width);
        settings.get("vector_font", result.vector_font);
        settings.get("sheet_size", result.sheet_size, [](nb::handle value) {
            const auto items = row(value, 2);
            return geometry::Point{width(items[0]), width(items[1])};
        });
        if (result.font_size <= 0 || result.grid_size <= 0 || result.line_width < 0
                || result.sheet_size.x <= 0 || result.sheet_size.y <= 0)
            throw std::invalid_argument("invalid PCB font, grid, line width or sheet size");
    }
    settings.finish();
    return result;
}

inline WriteOptions export_options(Format format, Family family, const std::optional<nb::dict>& values, DecodeText text) {
    if (!values || !values->size()) return {};
    Options settings(*values, text);
    switch (format) {
    case Format::dch: return export_settings<schematic::DchOutputContext>(settings);
    case Format::dip: return export_settings<pcb::DipOutputContext>(settings);
    case Format::eli: return export_settings<component::EliOutputContext>(settings);
    case Format::lib: return export_settings<pattern::LibOutputContext>(settings);
    case Format::dchxml: return export_settings<schematic::XmlOutputContext>(settings);
    case Format::dipxml: return export_settings<pcb::XmlOutputContext>(settings);
    case Format::elixml:
    case Format::libxml: return export_settings<xml::OutputContext>(settings);
    case Format::asc:
        switch (family) {
        case Family::schematic: return export_settings<schematic::AscOutputContext>(settings);
        case Family::pcb: return export_settings<pcb::AscOutputContext>(settings);
        case Family::component:
        case Family::pattern: return export_settings<asc::OutputContext>(settings);
        }
    }
    throw std::invalid_argument("unknown destination adapter");
}

inline ReadOptions import_options(const std::optional<nb::dict>& values, DecodeText text) {
    if (!values || !values->size()) return {};
    Options settings(*values, text);
    if (settings.contains("fallback_units")) {
        pcb::DipInputContext result{};
        settings.get("fallback_units", result.fallback_units, units);
        settings.finish();
        return result;
    }
    schematic::DchInputContext result{};
    settings.get("font_size", result.default_marking_size);
    settings.get("font_name", result.marking_font_name, text);
    if (result.default_marking_size <= 0) throw std::invalid_argument("import font size must be a positive integer");
    settings.finish();
    return result;
}

} // namespace diptrace::bindings
