#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/pattern.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>

namespace diptrace::detail {
#include "generated/pattern_revisions.inc"
const LibraryRevision& pattern_lib_revision(int version, bool writing) {
    const auto versions = writing ? std::span<const int>{library_output_versions} : std::span<const int>{library_input_versions};
    if (std::find(versions.begin(), versions.end(), version) == versions.end()) {
        const bool known = std::any_of(std::begin(library_revisions), std::end(library_revisions),
                                      [&](const auto& item) { return item.version == version; });
        throw UnsupportedFileError("LIB revision is not supported by this native adapter", "pattern", "lib", FormatVersion{version},
                                   known && !writing ? "module" : "version");
    }
    for (const auto& value : library_revisions) if (value.version == version) return value;
    throw std::logic_error("LIB capability table has no feature mapping");
}
int pattern_asc_version(std::optional<int> version, bool writing) {
    const auto versions = writing ? std::span<const int>{library_asc_output_versions} : std::span<const int>{library_asc_input_versions};
    const auto selected = version.value_or(versions.back());
    if (std::find(versions.begin(), versions.end(), selected) == versions.end())
        throw UnsupportedFileError("ASC revision is not supported by this native adapter", "pattern", "asc", FormatVersion{selected}, "version");
    return selected;
}
const LibraryApplication& pattern_application(std::optional<std::string_view> version, std::string_view format) {
    const auto selected = version.value_or(library_application_versions[std::size(library_application_versions) - 1]);
    for (const auto& application : library_applications) if (application.version == selected) return application;
    throw UnsupportedFileError("application profile is not supported by this native adapter", "pattern", std::string(format), FormatVersion{std::string(selected)}, "version");
}
XMLApplication xml_application(std::string_view declaration, std::span<const std::array<int, 2>> families,
        const std::array<int, 4>& defaults, std::string_view family, std::string_view format) {
    auto text = unicode::from_utf8(declaration);
    const auto space = [](char16_t c) {
        return (c >= 9 && c <= 13) || (c >= 28 && c <= 32) || c == 0x85 || c == 0xa0 || c == 0x1680
            || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
    };
    auto view = std::u16string_view(text);
    while (!view.empty() && space(view.front())) view.remove_prefix(1);
    while (!view.empty() && space(view.back())) view.remove_suffix(1);
    std::array<std::string, 4> parts{"0", "0", "0", "0"};
    if (view.empty()) for (std::size_t i = 0; i < 4; ++i) parts[i] = std::to_string(defaults[i]);
    else {
        std::size_t part = 0;
        while (!view.empty()) {
            if (part == 4) throw std::invalid_argument("XML application version has more than four components");
            const auto dot = view.find(u'.'); const auto token = view.substr(0, dot);
            if (token.empty() || !std::all_of(token.begin(), token.end(), [](auto c) { return c >= u'0' && c <= u'9'; }))
                throw std::invalid_argument("invalid XML application version");
            auto significant = token; while (significant.size() > 1 && significant.front() == u'0') significant.remove_prefix(1);
            auto& value = parts[part++]; value.clear();
            for (const auto digit : significant) value.push_back(static_cast<char>(digit));
            if (dot == std::u16string_view::npos) break;
            view.remove_prefix(dot+1); if (view.empty()) throw std::invalid_argument("empty XML version component");
        }
    }
    const auto allowed = std::any_of(families.begin(), families.end(), [&](const auto& choice) {
        return parts[0] == std::to_string(choice[0]) && parts[1] == std::to_string(choice[1]);
    });
    if (!allowed) throw UnsupportedFileError("XML application family is not supported", std::string(family), std::string(format), FormatVersion{std::string(declaration)}, "version");
    return {std::move(parts)};
}
int XMLApplication::compare(const std::array<int, 4>& since) const {
    for (std::size_t i = 0; i < 4; ++i) {
        const auto threshold = std::to_string(since[i]);
        if (parts[i].size() != threshold.size()) return parts[i].size() > threshold.size() ? 1 : -1;
        if (parts[i] != threshold) return parts[i] > threshold ? 1 : -1;
    }
    return 0;
}
bool library_xml_physical_width(std::string_view declaration, std::span<const std::array<int, 2>> families,
        const std::array<int, 4>& defaults, const std::array<int, 4>& since, std::string_view family, std::string_view format) {
    return xml_application(declaration, families, defaults, family, format).compare(since) >= 0;
}
LibraryXMLProfile library_xml_profile(std::string_view declaration, std::span<const std::array<int, 2>> families,
        const std::array<int, 4>& defaults, const std::array<int, 4>& physical_width_since,
        std::string_view family, std::string_view format) {
    const auto application = xml_application(declaration, families, defaults, family, format);
    return {application.compare(physical_width_since) >= 0, application.compare({5, 3, 0, 0}) >= 0};
}
LibraryXMLProfile pattern_xml_profile(std::string_view declaration) {
    return library_xml_profile(declaration, library_xml_input_families,
        library_xml_default_input, library_xml_physical_width_since, "pattern", "libxml");
}
} // namespace diptrace::detail
namespace diptrace::pattern {
std::span<const int> lib_read_versions() { return detail::library_input_versions; }
std::span<const int> lib_write_versions() { return detail::library_output_versions; }
int lib_default_write_version() noexcept { return detail::library_default_version; }
std::span<const int> asc_write_versions() { return detail::library_asc_output_versions; }
std::span<const int> asc_read_versions() { return detail::library_asc_input_versions; }
std::span<const std::string_view> asc_application_versions() { return detail::library_application_versions; }
std::span<const std::array<int, 2>> xml_read_families() { return detail::library_xml_input_families; }
} // namespace diptrace::pattern
