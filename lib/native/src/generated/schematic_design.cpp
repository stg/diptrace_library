// Generated from the active schematic record catalogue and authoring defaults.
// Relationships are expressed through native identities and projections.
#include "../schematic_schema.hpp"
#include <diptrace/detail/dimension_model.hpp>
#include <limits>

namespace diptrace::detail {
void append_schematic_design(std::vector<RecordDefinition>& records, [[maybe_unused]] const SchematicSchemaHooks& hooks) {
    {
        RecordDefinition row{"Borders", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"TopLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BottomLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LeftLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RightLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Bounds", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"X1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Bus", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Region",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.children.push_back({"Nets",{"BusNets"},0,1});
        row.children.push_back({"Numbers",{"BusNumbers"},0,1});
        row.children.push_back({"Lines",{"BusWires"},0,1});
        row.computed.push_back({"Number", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_active_route(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"BusNet", {}, {}, {}, {}};
        row.references.push_back({"Net", {"Net"}, "Schematic", true, SelectionScope{false, "Schematic", {}, {"Nets"}, "Net", true}});
        row.computed.push_back({"NetIndex", Calculation::reference_ordinal, "Net", "Index", 0, std::int64_t{-1}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"BusNets", {}, {}, {}, {}};
        row.children.push_back({"pt",{"BusNet"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"BusNumber", {}, {}, {}, {}};
        row.fields.reserve(1);
        row.fields.push_back(FieldDefinition{"Number",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"BusNumbers", {}, {}, {}, {}};
        row.children.push_back({"pt",{"BusNumber"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"BusWire", {}, {}, {}, {}};
        row.fields.reserve(2);
        row.fields.push_back(FieldDefinition{"Region",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.children.push_back({"Points",{"WirePoints"},0,1});
        row.computed.push_back({"Number", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"Sheet", {"Page"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Pages"}, "Page", true}});
        row.computed.push_back({"Page", Calculation::reference_ordinal, "Sheet", "Index", 0, std::int64_t{-1}});
        row.references.push_back({"GroupRef", {"SchematicGroup"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Groups"}, "Group", true}});
        row.computed.push_back({"Group", Calculation::reference_ordinal, "GroupRef", "Index", 0, std::int64_t{-1}});
        row.computed.push_back({"BusNumber", Calculation::ancestor_property, "Bus", "Number", 0, std::int64_t{-1}});
        declare_wire_endpoints(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"BusWires", {}, {}, {}, {}};
        row.children.push_back({"Line",{"BusWire"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Buses", {}, {}, {}, {}};
        row.children.push_back({"Bus",{"Bus"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Components", {}, {}, {}, {}};
        row.children.push_back({"Part",{"Part"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"DesignCacheLink", {}, {}, {}, {}};
        row.references.push_back({"Slot", {"LibrarySlot"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"CacheLib", "Slots"}, "Slot", true}, nullptr, IndexedChoice{"SlotIndex", 0, -1, false, {}, true, IndexedChoicePrefix{"DesignCache_Links", "DesignCache_Count"}}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"DesignCacheLinks", {}, {}, {}, {}};
        row.children.push_back({"Link",{"DesignCacheLink"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"DifferentialPair", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomColor",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"WireColor",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.references.push_back({"PositiveNet", {"Net"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Nets"}, "Net", true}});
        row.computed.push_back({"PosNet", Calculation::reference_ordinal, "PositiveNet", "Index", 0, std::int64_t{-1}});
        row.references.push_back({"NegativeNet", {"Net"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Nets"}, "Net", true}});
        row.computed.push_back({"NegNet", Calculation::reference_ordinal, "NegativeNet", "Index", 0, std::int64_t{-1}});
        row.references.push_back({"Class", {"NetClass"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"NetClasses"}, "NetClass", true}});
        row.computed.push_back({"NetClass", Calculation::reference_ordinal, "Class", "Index", 0, std::int64_t{-1}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"DifferentialPairs", {}, {}, {}, {}};
        row.children.push_back({"DifferentialPair",{"DifferentialPair"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"GlobalMarking", {}, {}, {}, {}};
        row.fields.reserve(2);
        row.fields.push_back(FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."});
        row.fields.push_back(FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"GlobalNamedMarking", {}, {}, {}, {}};
        row.fields.reserve(3);
        row.fields.push_back(FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."});
        row.fields.push_back(FieldDefinition{"ShowPart",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Part-name suffix choice: 0 Common, 1 Show, 2 Hide."});
        row.fields.push_back(FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"GlobalUserField", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Display name."});
        row.fields.push_back(FieldDefinition{"Value",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"User-field lookup key."});
        row.fields.push_back(FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."});
        row.fields.push_back(FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"GlobalUserFields", {}, {}, {}, {}};
        row.children.push_back({"pt",{"GlobalUserField"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPath", {}, {}, {}, {}};
        row.fields.reserve(2);
        row.fields.push_back(FieldDefinition{"Path",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VariablePath",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Marking", {}, {}, {}, {}};
        row.fields.reserve(7);
        row.fields.push_back(FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."});
        row.fields.push_back(FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."});
        row.fields.push_back(FieldDefinition{"Horz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Horizontal text alignment: 0 Center, 1 Right, -1 or 2 Left."});
        row.fields.push_back(FieldDefinition{"Vert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Vertical text alignment: 0 Center, 1 Bottom, -1 or 2 Top."});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local horizontal offset."});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local vertical offset."});
        row.fields.push_back(FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,"Local text angle."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"NamedMarking", {}, {}, {}, {}};
        row.fields.reserve(8);
        row.fields.push_back(FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."});
        row.fields.push_back(FieldDefinition{"ShowPart",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Part-name suffix choice: 0 Common, 1 Show, 2 Hide."});
        row.fields.push_back(FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."});
        row.fields.push_back(FieldDefinition{"Horz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Horizontal text alignment: 0 Center, 1 Right, -1 or 2 Left."});
        row.fields.push_back(FieldDefinition{"Vert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Vertical text alignment: 0 Center, 1 Bottom, -1 or 2 Top."});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local horizontal offset."});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local vertical offset."});
        row.fields.push_back(FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,"Local text angle."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Net", {}, {}, {}, {}};
        row.fields.reserve(11);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"UniteByName",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ConnectPinByName",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Clearance",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomColor",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"WireColor",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Global",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HiddenId",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.children.push_back({"Parts",{"NetMembers"},0,1});
        row.children.push_back({"Lines",{"Wires"},0,1});
        row.computed.push_back({"Number", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"Class", {"NetClass"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"NetClasses"}, "NetClass", true}});
        row.computed.push_back({"NetClass", Calculation::reference_ordinal, "Class", "Index", 0, std::int64_t{0}});
        declare_active_route(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"NetClass", {}, {}, {}, {}};
        row.fields.reserve(10);
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Normal, 1 Differential Pair."});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,"-1 inherits the common width."});
        row.fields.push_back(FieldDefinition{"Clearance",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,"-1 inherits common clearance."});
        row.fields.push_back(FieldDefinition{"UpdateId",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Persistent class update identity."});
        row.fields.push_back(FieldDefinition{"DifClearance",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MaxUncoupledLength",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Tolerance",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Phase",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Phase_ErrorLength",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"NetClasses", {}, {}, {}, {}};
        row.children.push_back({"NetClass",{"NetClass"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"NetMember", {}, {}, {}, {}};
        row.references.push_back({"Pin", {"Pin"}, "Schematic", true, {}, hooks.validate_pin_membership});
        row.computed.push_back({"PartIndex", Calculation::function, {}, {}, 0, Null{}, hooks.member_part_index});
        row.computed.push_back({"PinIndex", Calculation::reference_ordinal, "Pin", "PinIndex", 0, std::int64_t{-1}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"NetMembers", {}, {}, {}, {}};
        row.children.push_back({"pt",{"NetMember"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Nets", {}, {}, {}, {}};
        row.children.push_back({"Net",{"Net"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Page", {}, {}, {}, {}};
        row.fields.reserve(22);
        row.fields.push_back(FieldDefinition{"Zones",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PageWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PageHeight",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HorzZones",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VertZones",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ZoneStandard",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ZoneFontName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ZoneFontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ZoneBorder",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HorzZoneBorder",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VertZoneBorder",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PageXPos",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PageyPos",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PageScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PageType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PageHiddenId",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FLeft",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FTop",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FRight",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FBottom",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontLineWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.children.push_back({"TitleBlocks",{"TitleBlocks"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PageConnector", {}, {}, {}, {}};
        row.fields.reserve(8);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Connected",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Region",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.computed.push_back({"Number", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"Sheet", {"Page"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Pages"}, "Page", true}});
        row.computed.push_back({"Page", Calculation::reference_ordinal, "Sheet", "Index", 0, std::int64_t{-1}});
        row.references.push_back({"GroupRef", {"SchematicGroup"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Groups"}, "Group", true}});
        row.computed.push_back({"Group", Calculation::reference_ordinal, "GroupRef", "Index", 0, std::int64_t{-1}});
        declare_page_connector_bus(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PageConnectors", {}, {}, {}, {}};
        row.children.push_back({"PageConnector",{"PageConnector"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Pages", {}, {}, {}, {}};
        row.children.push_back({"Page",{"Page"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Part", {}, {}, {}, {}};
        row.fields.reserve(46);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BaseName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BaseRefDes",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Number2",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Height",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartNumber",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartDescriptor",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AllowParts",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowNumbers",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartString",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HiddenId",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"degrees",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LibPath",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LibPath_Variable",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ModelType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ModelString",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LockProperties",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Origin_X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Origin_Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HorzFlip",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VertFlip",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowOrigin",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PageHiddenId",FieldKind::integer,false,true,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Component_CategoryName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Component_CategoryIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomMarkingFont",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MarkingFontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MarkingFontAll",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowRefDes",FieldKind::tuple,true,false,{FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"ShowPart",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Part-name suffix choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."},FieldDefinition{"Horz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Horizontal text alignment: 0 Center, 1 Right, -1 or 2 Left."},FieldDefinition{"Vert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Vertical text alignment: 0 Center, 1 Bottom, -1 or 2 Top."},FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local horizontal offset."},FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local vertical offset."},FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,"Local text angle."}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowName",FieldKind::tuple,true,false,{FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"ShowPart",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Part-name suffix choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."},FieldDefinition{"Horz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Horizontal text alignment: 0 Center, 1 Right, -1 or 2 Left."},FieldDefinition{"Vert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Vertical text alignment: 0 Center, 1 Bottom, -1 or 2 Top."},FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local horizontal offset."},FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local vertical offset."},FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,"Local text angle."}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowValue",FieldKind::tuple,true,false,{FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."},FieldDefinition{"Horz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Horizontal text alignment: 0 Center, 1 Right, -1 or 2 Left."},FieldDefinition{"Vert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Vertical text alignment: 0 Center, 1 Bottom, -1 or 2 Top."},FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local horizontal offset."},FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local vertical offset."},FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,"Local text angle."}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowManufacturer",FieldKind::tuple,true,false,{FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."},FieldDefinition{"Horz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Horizontal text alignment: 0 Center, 1 Right, -1 or 2 Left."},FieldDefinition{"Vert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Vertical text alignment: 0 Center, 1 Bottom, -1 or 2 Top."},FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local horizontal offset."},FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local vertical offset."},FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,"Local text angle."}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowDatasheet",FieldKind::tuple,true,false,{FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."},FieldDefinition{"Horz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Horizontal text alignment: 0 Center, 1 Right, -1 or 2 Left."},FieldDefinition{"Vert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Vertical text alignment: 0 Center, 1 Bottom, -1 or 2 Top."},FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local horizontal offset."},FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local vertical offset."},FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,"Local text angle."}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.children.push_back({"Component_CategoryTypes",{"Classifications"},0,1});
        row.children.push_back({"Pins",{"Pins"},0,1});
        row.children.push_back({"Shapes",{"SymbolDrawings"},0,1});
        row.children.push_back({"UserFields",{"ComponentUserFields"},0,1});
        row.children.push_back({"Pattern",{"Pattern"},0,1});
        row.children.push_back({"ModelBody",{"ModelBody"},0,1});
        row.children.push_back({"Suppliers",{"Suppliers"},0,1});
        row.computed.push_back({"Number", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"Sheet", {"Page"}, "Schematic", true, SelectionScope{false, "Schematic", {}, {"Pages"}, "Page", true}});
        row.computed.push_back({"Page", Calculation::reference_ordinal, "Sheet", "Index", 0, std::int64_t{0}});
        row.references.push_back({"GroupRef", {"SchematicGroup"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Groups"}, "Group", true}});
        row.computed.push_back({"Group", Calculation::reference_ordinal, "GroupRef", "Index", 0, std::int64_t{-1}});
        row.validate = hooks.validate_part;
        declare_placed_symbol_text(row);
        row.reference_inputs = {"Enabled", "PartType"};
        declare_hierarchy_page(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Pin", {}, {}, {}, {}};
        row.fields.reserve(28);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Orientation",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Length",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"StringNumber",FieldKind::text,false,true,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FConnect",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowName",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNumXShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNumYShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNameXShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNameYShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ElectricType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Hidden",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ModelSig",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NoConnect",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NameFontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NameFontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"NameFontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NetName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SignalDelay",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"delay",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Group",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNameRotate",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"angle",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNumRotate",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"angle",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NameFontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"Pad", {"Pad"}, "Part", false, SelectionScope{false, "Part", {}, {"Pattern", "Pads"}, "Pad", true}, hooks.validate_pin_pad, IndexedChoice{"Number", 0, -1, false, {}, false}});
        row.reference_inputs = {"Enabled"};
        declare_hierarchy_pin(row);
        row.references.push_back({"UnconfirmedNet", {"Net"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Nets"}, "Net", true}});
        row.computed.push_back({"Net", Calculation::function, {}, {}, 0, Null{}, hooks.pin_net});
        row.computed.push_back({"NetNumber", Calculation::function, {}, {}, 0, Null{}, hooks.pin_net_number});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Pins", {}, {}, {}, {}};
        row.children.push_back({"Pin",{"Pin"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ProjectFolders", {}, {}, {}, {}};
        row.children.push_back({"Folder",{"LibraryPath"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ProjectLibraries", {}, {}, {}, {}};
        row.children.push_back({"Lib",{"LibraryPath"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Schematic", {}, {}, {}, {}};
        row.fields.reserve(17);
        row.fields.push_back(FieldDefinition{"HidePower",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginX",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginY",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartFontVector",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ProjectDir",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartFontWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"PartFontScale",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowRefDes_Global",FieldKind::tuple,true,false,{FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"ShowPart",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Part-name suffix choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowName_Global",FieldKind::tuple,true,false,{FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"ShowPart",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Part-name suffix choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowValue_Global",FieldKind::tuple,true,false,{FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowManufacturer_Global",FieldKind::tuple,true,false,{FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowDatasheet_Global",FieldKind::tuple,true,false,{FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."},FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ProjectLibs_Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ProjectLibs_Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ProjectLibs_Content",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ProjectLibs_Sorted",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DesignCache_Count",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.children.push_back({"ProjectLibs_Folders",{"ProjectFolders"},0,1});
        row.children.push_back({"ProjectLibs_Libs",{"ProjectLibraries"},0,1});
        row.children.push_back({"DesignCache_Links",{"DesignCacheLinks"},0,1});
        row.children.push_back({"Pages",{"Pages"},0,1});
        row.children.push_back({"Components",{"Components"},0,1});
        row.children.push_back({"Nets",{"Nets"},0,1});
        row.children.push_back({"Buses",{"Buses"},0,1});
        row.children.push_back({"PageConnectors",{"PageConnectors"},0,1});
        row.children.push_back({"Shapes",{"SheetDrawings"},0,1});
        row.children.push_back({"Tables",{"Tables"},0,1});
        row.children.push_back({"Groups",{"SchematicGroups"},0,1});
        row.children.push_back({"NetClasses",{"NetClasses"},0,1});
        row.children.push_back({"DifferentialPairs",{"DifferentialPairs"},0,1});
        row.children.push_back({"CacheLib",{"CacheLibrary"},0,1});
        row.children.push_back({"Settings",{"Settings"},0,1});
        row.children.push_back({"ssimulator",{"Simulator"},0,1});
        row.children.push_back({"ShowUserfield_Global",{"GlobalUserFields"},0,1});
        row.references.push_back({"ActivePage", {"Page"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Pages"}, "Page", true}});
        row.computed.push_back({"ActiveSheet", Calculation::reference_ordinal, "ActivePage", "Index", 0, std::int64_t{0}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SchematicDocument", {}, {}, {}, {}};
        row.fields.reserve(3);
        row.fields.push_back(FieldDefinition{"Scale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{100}},"percent",{},UnitCondition::always,"Current document display scale, with 100 as full scale."});
        row.fields.push_back(FieldDefinition{"Xpos",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Document horizontal viewport position."});
        row.fields.push_back(FieldDefinition{"Ypos",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Document vertical viewport position."});
        row.children.push_back({"Schematic",{"Schematic"},1,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SchematicGroup", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SchematicGroups", {}, {}, {}, {}};
        row.children.push_back({"Group",{"SchematicGroup"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Settings", {}, {}, {}, {}};
        row.fields.reserve(36);
        row.fields.push_back(FieldDefinition{"GridSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginEnabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"clAxis",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BusConnectionFont",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNumberFont",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartFontSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartFontColor",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"UsePartFontColor",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"GridEnabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"GridSnap",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisplayTitles",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisplaySheet",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BusConNetName",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BusConNetNumber",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowPinNumbers",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HidePinNumbers",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BusConAbove",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BusConBelow",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BusLineWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"WireLineWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TableLineWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TitlesLineWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NodeSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"UnitsMM",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"UnitsMIL",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"UnitsINCH",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ERC_PinType",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ERC_NotConnected",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ERC_SinglePin",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ERC_Short",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ERC_VCCTemplate",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ERC_GNDTemplate",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ERC_PinSuperimpose",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartFontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NetNameFontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MarkingFontName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Tables", {}, {}, {}, {}};
        row.children.push_back({"Table",{"Table"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Wire", {}, {}, {}, {}};
        row.fields.reserve(5);
        row.fields.push_back(FieldDefinition{"Region",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Hidden",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CanUnhide",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Arrows",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.children.push_back({"Points",{"WirePoints"},0,1});
        row.computed.push_back({"Number", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"Sheet", {"Page"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Pages"}, "Page", true}});
        row.computed.push_back({"Page", Calculation::reference_ordinal, "Sheet", "Index", 0, std::int64_t{-1}});
        row.references.push_back({"GroupRef", {"SchematicGroup"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Groups"}, "Group", true}});
        row.computed.push_back({"Group", Calculation::reference_ordinal, "GroupRef", "Index", 0, std::int64_t{-1}});
        row.computed.push_back({"NetNumber", Calculation::ancestor_property, "Net", "Number", 0, std::int64_t{-1}});
        declare_wire_endpoints(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"WirePoint", {}, {}, {}, {}};
        row.fields.reserve(3);
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Dir",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Stored wire/bus routing direction code."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"WirePoints", {}, {}, {}, {}};
        row.children.push_back({"pt",{"WirePoint"},0,std::nullopt});
        row.validate = validate_wire_points;
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Wires", {}, {}, {}, {}};
        row.children.push_back({"Line",{"Wire"},0,std::nullopt});
        records.push_back(std::move(row));
    }
}
} // namespace diptrace::detail
