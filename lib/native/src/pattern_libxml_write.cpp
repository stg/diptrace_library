#include "xml_footprint_output.hpp"
#include "xml_output.hpp"

#include <diptrace/pattern.hpp>

namespace diptrace::pattern {
namespace {
class Encoder final : private detail::XmlFootprintOutput {
public:
    Encoder(xml::Writer& output, const XmlOutputContext& options)
        : XmlFootprintOutput(detail::pattern_application(options.version
              ? std::optional<std::string_view>{*options.version} : std::nullopt, "libxml"), options, "libxml", output) {}

    void encode(const Document& document) {
        if (document.schema() != pattern::schema()) throw std::invalid_argument("XML output requires the pattern authoring schema");
        document.validate();
        const auto library = document.root().child("Library");
        for (const auto& pattern : library.child("Patterns").children("Pattern")) include(pattern);
        header("DipTrace-PatternLibrary", library);
        catalog(library.child("Categories"));
        pad_styles();
        standalone_patterns();
        out.end();
    }
};

std::string write_document(std::ostream* stream, const Document& document, const XmlOutputContext& context) {
    return detail::write_xml(stream, context.diagnostics, "libxml", "output was not produced", [&](xml::Writer& output) {
        Encoder(output, context).encode(document);
    });
}
} // namespace

std::span<const std::string_view> xml_write_versions() { return asc_application_versions(); }
std::string write_libxml(const Document& document, const XmlOutputContext& context) {
    return write_document(nullptr, document, context);
}
void write_libxml_to(std::ostream& stream, const Document& document, const XmlOutputContext& context) {
    (void)write_document(&stream, document, context);
}
} // namespace diptrace::pattern
