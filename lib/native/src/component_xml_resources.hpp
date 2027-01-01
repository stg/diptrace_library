#pragma once

#include <diptrace/detail/library_xml_input.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include <array>

namespace diptrace::detail {

struct ComponentXmlAttachment {
    LibraryImport::Node owner;
    std::u16string style;
    // Only keys requested by the symbol or a connection need to survive this
    // pass. Values refer to the specific owner's physical rows.
    std::map<std::int64_t, std::optional<LibraryImport::Node>> pads;
    bool connected = false;
};

std::span<const std::array<int, 2>> component_xml_input_families_query();
LibraryXMLProfile component_xml_profile(std::string_view declaration);

// Resolve shared physical definitions into separate editable attachments. The
// input source, the typed style table and the declaration keys are borrowed or
// transient. Connections and pin selections are completed by the caller.
// Returns whether the input profile derives absent group axes from its members.
bool read_component_xml_attachments(XmlSource input, LibraryImport& build,
    const LibraryXMLHeader& outer, std::span<ComponentXmlAttachment> attachments,
    std::span<const std::u16string> inactive_selections, const Diagnostics& diagnostics);

} // namespace diptrace::detail
