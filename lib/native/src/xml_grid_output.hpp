#pragma once

#include <diptrace/detail/library_output.hpp>
#include <diptrace/units.hpp>
#include <diptrace/xml.hpp>

namespace diptrace::detail {

class XmlGridOutput {
public:
    explicit XmlGridOutput(const Record& grid);
    void axes(xml::Writer&, const LengthScale&, bool title) const;

    template<class Emit>
    void cells(xml::Writer& out, std::string_view label, Emit emit) const {
        if (columns_.empty()) return;
        out.begin("Cells");
        std::size_t index = 0;
        for (std::size_t column = 0; column < columns_.size(); ++column) {
            out.begin(label);
            for (std::size_t row = 0; row < heights_.size(); ++row) {
                out.begin(label);
                emit(cells_[index++]);
                out.end();
            }
            out.end();
        }
        out.end();
    }

private:
    std::vector<Record> columns_, heights_, cells_;
};

void write_xml_cell_text(xml::Writer&, const Record& row);
void write_xml_title_blocks(xml::Writer&, const LengthScale&, const Record& sheet, bool pcb, bool current_fonts,
                            const ExportNotices&);

} // namespace diptrace::detail
