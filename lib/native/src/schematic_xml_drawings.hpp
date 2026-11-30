#pragma once

#include "schematic_xml_topology.hpp"

namespace diptrace::detail {

class SchematicXmlDrawings {
public:
    using Node = LibraryImport::Node;
    SchematicXmlDrawings(LibraryImport&, const LengthScale&, Node drawing_collection, SchematicXmlTopology&);
    void open();
    void close(XMLFields&, xml::Position);
    void point(XMLFields&);
    void text_line(std::string_view);
    void picture_path(XMLFields&);
    void report(const Diagnostics&) const;

private:
    struct Drawing { Node row, points, lines; };
    LibraryImport& rows_;
    const LengthScale& units_;
    Node collection_;
    SchematicXmlTopology& topology_;
    std::optional<Drawing> current_;
    std::size_t normalized_ = 0;
};

} // namespace diptrace::detail
