// Generated from lib/common/library_catalogue.py; do not edit by hand.
// Explicit native identity/projection bindings for the shared classifications.
std::vector<RecordDefinition> classification_definitions(std::string owner_type) {
    if (owner_type.empty()) throw std::invalid_argument("classification needs an owner type");
    RecordDefinition row{"LibraryClassification", {}, {}, {}, {}};
    row.references = {
        {"TypeDefinition", {"CatalogType"}, {}, false,
            SelectionScope{false, std::move(owner_type), "Category", {}, "Type"}},
        {"SubTypeDefinition", {"CatalogSubtype"}, {}, false,
            SelectionScope{false, {}, "TypeDefinition", {}, "Subtype"}}
    };
    row.computed = {
        {"Type",Calculation::selection_property,"TypeDefinition","Name",0,Value{std::u16string{}}},
        {"TypeIndex",Calculation::selection_property,"TypeDefinition","Index",0,Value{std::int64_t{-1}}},
        {"SubType",Calculation::selection_property,"SubTypeDefinition","Name",0,Value{std::u16string{}}},
        {"SubTypeIndex",Calculation::selection_property,"SubTypeDefinition","Index",0,Value{std::int64_t{-1}}},
    };
    RecordDefinition rows{"LibraryClassifications", {}, {
        {"CategoryType",{"LibraryClassification"},0,std::nullopt}
    }, {}, {}};
    return {std::move(row), std::move(rows)};
}
