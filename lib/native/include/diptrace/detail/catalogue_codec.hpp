#pragma once

#include <diptrace/asc.hpp>
#include <diptrace/wire.hpp>
#include <diptrace/detail/assembly.hpp>
#include <diptrace/detail/library_import.hpp>

namespace diptrace::detail {

// Shared ordered categories with authored keys; these keys are not positions.
// Family schemas include these declarations and supply their selection rules.
// Binary routines consume the Unicode-string form; legacy text decoding stays
// with the enclosing revision adapter.
std::vector<RecordDefinition> catalogue_definitions();
Assembler::Node read_categories(wire::Reader& input, Assembler& output,
    Assembler::Node parent, std::string_view kind = "Categories");
Assembler::Node read_categories(asc::Reader& input, Assembler& output,
    Assembler::Node parent, std::string_view kind = "Categories");
Assembler::Node read_category_rows(asc::Reader& input, Assembler& output,
    Assembler::Node parent, std::string_view kind = "Categories");
void write_categories(wire::Writer& output, const Record& categories);
void write_categories(asc::Writer& output, const Record& categories);

// Disabled source slots still contain these lists. A missing owner consumes
// their wire fields without allocating model records.
void read_classifications(wire::Reader&, LibraryImport&, std::optional<LibraryImport::Node> owner,
    std::string_view kind, bool unicode);
void read_possible_names(wire::Reader&, LibraryImport&, std::optional<LibraryImport::Node> owner, bool unicode);

// These cache sections use Unicode in every revision that supplies them.
void read_project_library_settings(wire::Reader&, LibraryImport&, LibraryImport::Node, std::string_view owner_type);
void initialize_project_library_settings(LibraryImport&, LibraryImport::Node owner, std::string_view owner_type, bool sorted = false);
[[nodiscard]] std::u16string library_refdes_prefix(std::u16string reference);
void read_cache_subfolders(wire::Reader&, LibraryImport&, LibraryImport::Node cache);
void read_asc_project_paths(asc::Reader, LibraryImport&, LibraryImport::Node owner, bool folders);
void read_asc_cache_subfolders(asc::Reader, LibraryImport&, LibraryImport::Node cache);

// DCH/DIP share supplier text (including the source locator). The parent
// adapter owns the gate and chooses whether a price list is present.
void read_design_supplier(wire::Reader&, LibraryImport&, std::optional<LibraryImport::Node> owner,
    bool priced, bool supplied = true);

} // namespace diptrace::detail
