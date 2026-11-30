#pragma once

#include <diptrace/detail/library_import.hpp>
#include <diptrace/detail/xml_fields.hpp>
#include <unordered_map>

namespace diptrace::detail {

[[nodiscard]] std::span<const std::string_view> xml_title_block_names();

// Streams one grid into the current document transaction. Axis sizes,
// cells and fields are owned records as soon as their XML rows close.
class XmlGridInput {
public:
    using Node = LibraryImport::Node;
    enum class Kind { schematic_table, schematic_title, pcb_table, pcb_title };
    struct TableLocation { Node table; std::int64_t sheet, group; xml::Position at; };

    XmlGridInput(LibraryImport&, const XMLVocabulary&, const LengthScale&, Node, Kind, bool current_pcb_fonts = true);
    void start(std::string_view name, std::span<const xml::Attribute>, xml::Position);
    // PCB tables have document-specific children outside the geometry grid.
    // The board reader owns those children and delegates grid sections here.
    bool start_table_section(std::string_view name, std::span<const xml::Attribute>, xml::Position);
    void check_shape(xml::Position) const;
    void end();
    void text(std::string_view, xml::Position);
    [[nodiscard]] bool done() const noexcept { return stack_.empty(); }
    [[nodiscard]] bool title() const noexcept { return title_; }
    [[nodiscard]] const std::optional<TableLocation>& table_location() const noexcept { return location_; }

private:
    enum class Tag { grid, columns, rows, extent, cells, column, cell, fields, field, lines, line, scalar };
    struct Frame {
        Tag tag;
        std::string name;
        XMLFields fields;
        xml::Position at;
        std::string text;
    };
    struct PendingField { Node cell; std::int64_t key; xml::Position at; };

    LibraryImport& rows_;
    const XMLVocabulary& vocabulary_;
    const LengthScale& units_;
    Kind kind_;
    bool title_, current_pcb_fonts_;
    Node grid_, columns_, heights_, cells_;
    std::optional<Node> contents_;
    std::optional<TableLocation> location_;
    std::vector<Frame> stack_;
    std::size_t width_count_ = 0, height_count_ = 0, column_cells_ = 0;
    std::vector<std::size_t> cell_columns_;
    std::unordered_map<std::int64_t, Node> field_keys_;
    std::vector<PendingField> pending_;
    std::u16string styled_text_;
    bool first_line_ = true;

    [[nodiscard]] Tag child_tag(Tag parent, std::string_view name, xml::Position) const;
    void extent(const Frame&);
    void cell(Frame&);
    void field(Frame&);
    void finish(Frame&);
};

} // namespace diptrace::detail
