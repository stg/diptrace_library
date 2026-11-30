#pragma once

#include <diptrace/xml.hpp>

namespace diptrace {
class Document;
struct FileIdentity;

namespace detail {

class XmlStreamError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Embedded resources may need another pass over the same document, even
// during a parser callback. Each file pass restores the original position.
class XmlSource {
public:
    XmlSource() = default;
    XmlSource(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
    XmlSource(std::istream& file, std::size_t size) : stream_(&file), size_(size) {}
    void parse(xml::Events&) const;
private:
    std::span<const std::uint8_t> bytes_;
    std::istream* stream_ = nullptr;
    std::size_t size_ = 0;
};

FileIdentity xml_identity(XmlSource);
} // namespace detail

namespace schematic { Document read_dchxml(detail::XmlSource, const xml::InputContext&); }
namespace pcb { Document read_dipxml(detail::XmlSource, const xml::InputContext&); }
namespace component { Document read_elixml(detail::XmlSource, const xml::InputContext&); }
namespace pattern { Document read_libxml(detail::XmlSource, const xml::InputContext&); }

} // namespace diptrace
