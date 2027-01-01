#pragma once

#include "xml_symbol_input.hpp"

namespace diptrace::detail {

enum class XmlSymbolTarget { schematic_cache, pcb_cache };

struct XmlCachedVariant {
    LibraryImport::Node definition, part;
    std::optional<std::u16string> pattern_style;
    std::vector<std::array<std::int64_t, 2>> pad_connections;
    xml::Position position{};
    std::optional<std::pair<std::u16string, std::u16string>> library_path{};
};

// One embedded symbol variant. Children are written directly to the cache.
// Footprint selectors are resolved later, when the physical library is known.
class XmlCachedSymbol final : public xml::Events {
public:
    using Node = LibraryImport::Node;
    XmlCachedSymbol(LibraryImport& rows, Node definition, Node categories, LengthScale units, bool physical_width,
        const Diagnostics& diagnostics, xml::Position at, XmlSymbolTarget target = XmlSymbolTarget::schematic_cache);
    void start(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) override;
    void end(std::string_view name, xml::Position at) override;
    void text(std::string_view value, xml::Position at) override;
    [[nodiscard]] bool complete() const { return frames_.empty(); }
    [[nodiscard]] XmlCachedVariant take() { return std::move(variant_); }

private:
    struct GroupUse { Node source; std::string_view type; std::int64_t key; };
    void finish_part(XMLFields& fields);
    void group(xml_symbol::Frame& frame);
    void pin(XMLFields& fields);
    void drawing(xml_symbol::Frame& frame);
    void notice(std::string rule, std::string message, Severity severity) const;

    LibraryImport& rows_;
    Node catalogue_;
    LengthScale units_;
    bool physical_width_, pcb_;
    const Diagnostics& diagnostics_;
    std::string_view pin_type_, drawing_type_, group_field_;
    XmlCachedVariant variant_;
    Node pins_, drawings_, groups_, model_, users_;
    std::optional<Node> supplier_;
    Node categories_;
    std::vector<xml_symbol::Frame> frames_;
    std::map<std::int64_t, std::optional<Node>> group_keys_;
    std::vector<GroupUse> group_uses_;
    std::int64_t group_count_ = 0, active_group_count_ = 0, pin_count_ = 0, drawing_count_ = 0;
    xml_symbol::PinFont pin_font_;
    std::vector<geometry::Point> points_;
    std::vector<std::u16string> lines_;
    std::int64_t category_key_ = -1;
    std::u16string category_name_;
    XMLClassification classification_;
    std::vector<XMLClassification> classifications_;
};

} // namespace diptrace::detail
