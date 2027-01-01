#pragma once
#include <diptrace/detail/library_import.hpp>
#include <diptrace/detail/xml_fields.hpp>
#include <diptrace/detail/xml_source.hpp>
#include <diptrace/units.hpp>
#include <diptrace/conversion.hpp>

namespace diptrace::detail {
struct LibraryXMLHeader {
    std::u16string name, hint;
    std::optional<std::string> version;
    LengthUnit units = LengthUnit::mm;
};
struct LibraryXMLResources {
    LibraryXMLHeader header;
    LibraryImport::Node categories;
    std::map<std::u16string, RecordInit, std::less<>> pad_styles;
    std::vector<std::u16string> pad_style_order{};
    bool catalogue_by_name = true;
};
struct LibraryXMLGrammar {
    std::string_view source_type;
    std::string_view format;
    std::span<const std::string_view> deferred_collections;
    XMLVocabulary vocabulary;
    Diagnostics diagnostics;
    bool implicit_type = false;
};
// First pass of a complete library importer. Writes catalogue definitions into
// final pools and retains only typed, unique pad-style resources. Deferred
// family collections are syntax-checked here and must be fully interpreted by
// the caller's second pass. This function alone is not a document reader.
[[nodiscard]] LibraryXMLResources read_library_xml_resources(XmlSource input,
    LibraryImport& output, LibraryImport::Node library, RecordInit style_defaults, const LibraryXMLGrammar&);
// Stream a single nested Library through another event decoder using the
// enclosing document's encoding. With no nested Library, no callbacks run.
bool parse_embedded_xml_library(XmlSource input, xml::Events& events);
// Read up to the selected Library's close. The caller decodes and validates
// the full enclosing document in its main pass.
[[nodiscard]] std::optional<LibraryXMLResources> read_xml_library_resources_at(XmlSource input,
    LibraryImport& output, LibraryImport::Node library, RecordInit style_defaults, const LibraryXMLGrammar&,
    const LibraryXMLHeader& inherited, std::span<const std::string_view> path, std::string_view categories);
[[nodiscard]] std::optional<LibraryXMLResources> read_embedded_library_xml_resources(XmlSource input,
    LibraryImport& output, LibraryImport::Node library, RecordInit style_defaults, const LibraryXMLGrammar&,
    const LibraryXMLHeader& inherited, xml::Events* observer = nullptr);
// Apply a normalized resource to a newly constructed default/individual pad.
// Scalar names follow their owning record; contours/terminals become independent
// editable rows. Existing geometry is never silently replaced by this importer.
// For standalone XML, reflection applies when the pad and style use opposite sides.
void apply_library_pad_style(LibraryImport& output, LibraryImport::Node owner,
                             bool individual, const RecordInit& style, std::string_view pad_type = "LibraryPad",
                             bool keep_empty_contour = true, bool reflect = false);

struct XMLClassification {
    std::u16string name, subtype;
    std::int64_t key = -1, subkey = -1;
};
// Current standalone logical selections can introduce named catalogue entries.
// Earlier profiles and ambiguous labels use the authored key/name pair.
enum class XMLCatalogueAdaptation { unchanged, normalized, omitted_unnamed_classifications };
XMLCatalogueAdaptation bind_xml_catalogue(LibraryImport& build, std::optional<LibraryImport::Node> owner, std::string_view owner_type,
    LibraryImport::Node categories, std::u16string name, std::int64_t key,
    std::optional<LibraryImport::Node> rows, std::span<const XMLClassification> classifications, bool by_name);
void normalize_library_xml_catalogue(LibraryImport& build, LibraryImport::Node categories,
                                    const Diagnostics&, std::string_view format);
// Embedded definitions keep both the authored labels and scoped catalogue keys.
void read_xml_classifications(LibraryImport& build, LibraryImport::Node owner, std::string_view owner_type,
    LibraryImport& catalogue, LibraryImport::Node categories, std::u16string name, std::int64_t key,
    LibraryImport::Node classifications, std::span<XMLClassification> selections, bool resolve_missing_labels = true);
double xml_font_stroke(double width, LengthScale units, bool physical);
} // namespace diptrace::detail
