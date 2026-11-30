// Generated from lib/common/library_metadata.py; do not edit by hand.
// These declarations are shared data, not document-family support.
std::vector<RecordDefinition> catalogue_definitions() {
    std::vector<RecordDefinition> records;
    records.reserve(4);
    records.push_back(RecordDefinition{"Categories",{},{ChildDefinition{"Category",{"CatalogCategory"},0,std::nullopt}},{}, {}});
    records.push_back(RecordDefinition{"CatalogCategory",{FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},FieldDefinition{"Index",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared catalog key; independent of collection position."}},{ChildDefinition{"Type",{"CatalogType"},0,std::nullopt}},{}, {}});
    records.push_back(RecordDefinition{"CatalogType",{FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},FieldDefinition{"Index",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared catalog key; independent of collection position."}},{ChildDefinition{"Subtype",{"CatalogSubtype"},0,std::nullopt}},{}, {}});
    records.push_back(RecordDefinition{"CatalogSubtype",{FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},FieldDefinition{"Index",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared catalog key; independent of collection position."}},{},{}, {}});
    return records;
}
