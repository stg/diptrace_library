#include <diptrace/detail/catalogue_codec.hpp>

#include <limits>

namespace diptrace::detail {
#include "generated/catalogue_schema.inc"

namespace {
struct Entry {
    Assembler::Type type;
    Field name, index;
    Entry(Assembler& output, std::string_view type_name)
        : type(output.type(type_name)), name(output.field(type, "Name")), index(output.field(type, "Index")) {}
};
struct Declarations {
    Assembler::Type categories;
    Entry category, type, subtype;
    explicit Declarations(Assembler& output) : categories(output.type("Categories")),
        category(output, "CatalogCategory"), type(output, "CatalogType"), subtype(output, "CatalogSubtype") {}
};
std::int32_t discrete(std::int64_t value) {
    if (value < std::numeric_limits<std::int32_t>::min() || value > std::numeric_limits<std::int32_t>::max())
        throw std::invalid_argument("catalogue key exceeds binary integer domain");
    return static_cast<std::int32_t>(value);
}
std::int32_t count(std::size_t size) {
    if (size > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
        throw std::length_error("too many catalogue entries");
    return static_cast<std::int32_t>(size);
}
void check_type(const Record& record, std::string_view type) {
    if (record.type() != type) throw std::invalid_argument("unexpected catalogue record type");
}
std::u16string classification_text(wire::Reader& input, bool unicode) {
    return unicode ? input.text() : wire::decode_windows_1252(input.ansi_bytes(3));
}
}

void read_classifications(wire::Reader& input, LibraryImport& rows, std::optional<LibraryImport::Node> owner,
                          std::string_view kind, bool unicode) {
    const auto types = owner ? std::optional{rows.append("Classifications", *owner, kind)} : std::nullopt;
    for (auto count = input.count("classifications"); count; --count) {
        auto type = classification_text(input, unicode);
        auto subtype = classification_text(input, unicode);
        const std::int64_t type_index = input.integer();
        const std::int64_t subtype_index = input.integer();
        if (types) (void)rows.append("CategoryType", *types, "CategoryType",
            {{"Type", std::move(type)}, {"SubType", std::move(subtype)}, {"TypeIndex", type_index}, {"SubTypeIndex", subtype_index}});
    }
}

void read_possible_names(wire::Reader& input, LibraryImport& rows, std::optional<LibraryImport::Node> owner, bool unicode) {
    const auto names = owner ? std::optional{rows.append("PossibleNames", *owner, "PossibleNames")} : std::nullopt;
    for (auto count = input.count("possible footprint names"); count; --count) {
        auto name = classification_text(input, unicode);
        if (names) (void)rows.append("PossibleName", *names, "PossibleName", {{"Name", std::move(name)}});
    }
}

void read_project_library_settings(wire::Reader& input, LibraryImport& rows, LibraryImport::Node owner,
                                   std::string_view owner_type) {
    rows.update(owner_type, owner, {{"ProjectLibs_Name", input.text()},
        {"ProjectLibs_Type", std::int64_t{input.integer()}}, {"ProjectLibs_Content", std::int64_t{input.integer()}}});
    const auto folders = rows.append("ProjectFolders", owner, "ProjectLibs_Folders");
    for (auto count = input.count("project library folders"); count; --count)
        (void)rows.append("LibraryPath", folders, "Folder", {{"Path", input.text()}});
    const auto libraries = rows.append("ProjectLibraries", owner, "ProjectLibs_Libs");
    for (auto count = input.count("project libraries"); count; --count)
        (void)rows.append("LibraryPath", libraries, "Lib", {{"Path", input.text()}});
    rows.update(owner_type, owner, {{"ProjectLibs_Sorted", input.boolean()}});
}

void initialize_project_library_settings(LibraryImport& rows, LibraryImport::Node owner,
                                         std::string_view owner_type, bool sorted) {
    rows.update(owner_type, owner, {{"ProjectLibs_Name", u"Project Libraries"}, {"ProjectLibs_Type", std::int64_t{2}},
        {"ProjectLibs_Content", std::int64_t{0}}, {"ProjectLibs_Sorted", sorted}});
    if (!rows.child(owner, "ProjectLibs_Folders")) (void)rows.append("ProjectFolders", owner, "ProjectLibs_Folders");
    if (!rows.child(owner, "ProjectLibs_Libs")) (void)rows.append("ProjectLibraries", owner, "ProjectLibs_Libs");
}

std::u16string library_refdes_prefix(std::u16string reference) {
    const auto last = reference.find_last_not_of(u"0123456789 ");
    reference.resize(last == reference.npos ? 0 : last + 1);
    return reference;
}

void read_cache_subfolders(wire::Reader& input, LibraryImport& rows, LibraryImport::Node cache) {
    const auto subfolders = rows.append("Subfolders", cache, "Subfolders");
    for (auto count = input.count("cache subfolders"); count; --count)
        (void)rows.append("LibrarySubfolder", subfolders, "Folder", {{"Name", input.text()}});
}

void read_asc_project_paths(asc::Reader input, LibraryImport& rows, LibraryImport::Node owner, bool folders) {
    const auto list = rows.append(folders ? "ProjectFolders" : "ProjectLibraries", owner,
        folders ? "ProjectLibs_Folders" : "ProjectLibs_Libs");
    const auto expected = input.next_kind() == asc::Kind::atom ? std::optional{input.count()} : std::nullopt;
    std::size_t count = 0;
    while (input.next_kind() == asc::Kind::open) {
        input.begin(folders ? u"Folder" : u"Lib");
        const auto path = input.text();
        input.end();
        input.begin(folders ? u"Folder_Variable" : u"Lib_Variable");
        const auto variable = input.text();
        input.end();
        (void)rows.append("LibraryPath", list, folders ? "Folder" : "Lib", {{"Path", path}, {"VariablePath", variable}});
        ++count;
    }
    if (expected && count != *expected) throw asc::Error(input.position(), "project library path count mismatch");
    input.end();
}

void read_asc_cache_subfolders(asc::Reader input, LibraryImport& rows, LibraryImport::Node cache) {
    const auto folders = rows.append("Subfolders", cache, "Subfolders");
    for (auto count = input.count(); count; --count) {
        input.begin(u"Subfolder");
        const auto name = input.text();
        input.end();
        (void)rows.append("LibrarySubfolder", folders, "Folder", {{"Name", name}});
    }
    input.end();
}

Assembler::Node read_categories(wire::Reader& input, Assembler& output, Assembler::Node parent, std::string_view kind) try {
    const Declarations declared(output);
    std::vector<FieldValue> values;
    values.reserve(2);
    const auto categories = output.append(declared.categories, values, parent, kind);
    const auto read = [&](const Entry& entry, Assembler::Node owner, std::string_view child) {
        values.clear(); values.emplace_back(entry.name, input.text());
        values.emplace_back(entry.index, static_cast<std::int64_t>(input.integer()));
        return output.append(entry.type, values, owner, child);
    };
    for (auto categories_left = input.count("library categories"); categories_left; --categories_left) {
        const auto category = read(declared.category, categories, "Category");
        for (auto types_left = input.count("category types"); types_left; --types_left) {
            const auto type = read(declared.type, category, "Type");
            for (auto subtypes_left = input.count("category subtypes"); subtypes_left; --subtypes_left)
                (void)read(declared.subtype, type, "Subtype");
        }
    }
    return categories;
} catch (...) { output.abort(); throw; }

Assembler::Node read_categories(asc::Reader& input, Assembler& output, Assembler::Node parent, std::string_view kind) try {
    input.begin(u"Categories");
    return read_category_rows(input, output, parent, kind);
} catch (...) { output.abort(); throw; }

Assembler::Node read_category_rows(asc::Reader& input, Assembler& output, Assembler::Node parent, std::string_view kind) try {
    const Declarations declared(output);
    std::vector<FieldValue> values;
    values.reserve(2);
    const auto categories = output.append(declared.categories, values, parent, kind);
    const auto read = [&](const Entry& entry, Assembler::Node owner, std::string_view child) {
        values.clear(); values.emplace_back(entry.name, std::u16string(input.text()));
        values.emplace_back(entry.index, input.integer());
        return output.append(entry.type, values, owner, child);
    };
    for (auto categories_left = input.count(); categories_left; --categories_left) {
        input.begin(u"Category");
        const auto category = read(declared.category, categories, "Category");
        for (auto types_left = input.count(); types_left; --types_left) {
            input.begin(u"Type");
            const auto type = read(declared.type, category, "Type");
            for (auto subtypes_left = input.count(); subtypes_left; --subtypes_left) {
                input.begin(u"SubType"); (void)read(declared.subtype, type, "Subtype"); input.end();
            }
            input.end();
        }
        input.end();
    }
    input.end();
    return categories;
} catch (...) { output.abort(); throw; }

void read_design_supplier(wire::Reader& input, LibraryImport& rows, std::optional<LibraryImport::Node> owner,
                          bool priced, bool supplied) {
    const auto field = [&] { return supplied ? input.text() : std::u16string{}; };
    auto part = field(), manufacturer = field(), pattern = field(), name = field(), locator = field(), currency = field();
    std::optional<LibraryImport::Node> prices;
    if (owner) {
        const auto details = rows.append("Suppliers", *owner, "Suppliers", {{"PartNumber", std::move(part)},
            {"Manufacturer", std::move(manufacturer)}, {"Pattern", std::move(pattern)}, {"Supplier", std::move(name)},
            {"SourceLocator", std::move(locator)}, {"Currency", std::move(currency)}});
        if (priced) prices = rows.append("Prices", details, "Prices");
    }
    if (!priced || !supplied) return;
    for (auto count = input.count("supplier price breaks"); count; --count) {
        const auto quantity = std::int64_t{input.integer()};
        const auto price = input.number();
        if (prices) (void)rows.append("Quote", *prices, "Quote", {{"Quantity", quantity}, {"Price", price}});
    }
}

void write_categories(wire::Writer& output, const Record& categories) {
    check_type(categories, "Categories");
    output.integer(count(categories.child_count("Category")));
    const auto write = [&](const Record& entry, std::string_view type) {
        check_type(entry, type); output.text(entry.text("Name")); output.integer(discrete(entry.integer("Index")));
    };
    for (const auto& category : categories.children("Category")) {
        write(category, "CatalogCategory"); output.integer(count(category.child_count("Type")));
        for (const auto& type : category.children("Type")) {
            write(type, "CatalogType"); output.integer(count(type.child_count("Subtype")));
            for (const auto& subtype : type.children("Subtype")) write(subtype, "CatalogSubtype");
        }
    }
}

void write_categories(asc::Writer& output, const Record& categories) {
    check_type(categories, "Categories");
    output.begin(u"Categories"); output.integer(count(categories.child_count("Category")));
    const auto write = [&](const Record& entry, std::string_view type) {
        check_type(entry, type); output.text(entry.text("Name")); output.integer(entry.integer("Index"));
    };
    for (const auto& category : categories.children("Category")) {
        output.begin(u"Category"); write(category, "CatalogCategory"); output.integer(count(category.child_count("Type")));
        for (const auto& type : category.children("Type")) {
            output.begin(u"Type"); write(type, "CatalogType"); output.integer(count(type.child_count("Subtype")));
            for (const auto& subtype : type.children("Subtype")) {
                output.begin(u"SubType"); write(subtype, "CatalogSubtype"); output.end();
            }
            output.end_section();
        }
        output.end_section();
    }
    output.end_section();
}
} // namespace diptrace::detail
