#pragma once

#include <diptrace/detail/library_xml_input.hpp>

#include <set>

namespace diptrace::detail {

const XMLVocabulary& xml_physical_vocabulary();
std::int64_t xml_pattern_drawing_type(const XMLValue& value);
std::int64_t xml_pcb_pattern_type(const XMLValue& value);
enum class XmlFootprintTarget { library, schematic_cache, pcb_cache };
struct XmlFootprintMemberOrdinals { std::map<std::int64_t, std::int64_t> drawings, holes; };
void append_schematic_footprint_boundary(LibraryImport& rows, LibraryImport::Node pattern);

// Receives one Pattern element and fills an existing unpublished footprint.
// For an embedded library the catalogue uses its own assembler. Its keys and
// labels become authored attachment properties, with no cross-model links.
class XmlFootprintInput final : public xml::Events {
public:
    using Node = LibraryImport::Node;

    XmlFootprintInput(LibraryImport& build, Node pattern, const LibraryXMLResources& resources,
        bool physical_width, Diagnostics diagnostics, std::string_view format, std::set<std::u16string>& used,
        LibraryImport* physical_catalogue = nullptr, XmlFootprintTarget target = XmlFootprintTarget::library,
        bool legacy_group_positions = false);
    ~XmlFootprintInput() override;

    void start(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) override;
    void end(std::string_view name, xml::Position at) override;
    void text(std::string_view value, xml::Position at) override;
    void comment(std::string_view value, xml::Position at) override;
    void instruction(std::string_view target, std::string_view value, xml::Position at) override;

    std::optional<Node> pad_by_key(std::int64_t key) const;
    [[nodiscard]] XmlFootprintMemberOrdinals take_member_ordinals();
    const std::u16string& key() const;
    [[nodiscard]] bool complete() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace diptrace::detail
