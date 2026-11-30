// Generated from the active schematic record catalogue and authoring defaults.
// Relationships are expressed through native identities and projections.
#include "../schematic_schema.hpp"
#include <diptrace/detail/dimension_model.hpp>
#include <limits>

namespace diptrace::detail {
void append_schematic_simulation(std::vector<RecordDefinition>& records, [[maybe_unused]] const SchematicSchemaHooks& hooks) {
    {
        RecordDefinition row{"DCTransferFunc", {}, {}, {}, {}};
        row.fields.reserve(11);
        row.fields.push_back(FieldDefinition{"SourceType",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"SourceRefDes",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"StartValue",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"Step",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"StopValue",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"SecondSource",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"SecondSourceType",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"SecondSourceRefDes",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"SecondStartValue",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"SecondStep",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"SecondStopValue",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.children.push_back({"Item",{"SimulationItem"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Digital", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"StartTime",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"Step",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"StopTime",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"GroupBuses",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.children.push_back({"Item",{"SimulationItem"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Noise", {}, {}, {}, {}};
        row.fields.reserve(8);
        row.fields.push_back(FieldDefinition{"OutputNet",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"ReferenceNet",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"Source",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"Variation",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"NumberOfPoints",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"StartFrequency",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"StopFrequency",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"PointsPerSummary",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.children.push_back({"Item",{"SimulationItem"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"OptionsAC", {}, {}, {}, {}};
        row.fields.reserve(1);
        row.fields.push_back(FieldDefinition{"NoOPAnalysis",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"OptionsDC", {}, {}, {}, {}};
        row.fields.reserve(12);
        row.fields.push_back(FieldDefinition{"AbsCurrentTolerance",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(49),char16_t(112)}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MinConductance",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(49),char16_t(112)}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ConductanceSteps",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{25}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SkipConductanceStepping",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Iteration",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{100}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TransferCurveIteration",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{50}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"StartFromConductanceStepping",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PivotRation",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(49),char16_t(101),char16_t(45),char16_t(51)}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PivotTolerance",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(49),char16_t(101),char16_t(45),char16_t(49),char16_t(51)}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RelativeError",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(49),char16_t(101),char16_t(45),char16_t(51)}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"GroundResistor",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(49),char16_t(84)}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VoltageError",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(49),char16_t(117)}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"OptionsGeneral", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"NoPrintStat",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NoPrintModelParams",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Temp",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(50),char16_t(55),char16_t(46),char16_t(48)}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TempNomMeasure",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(50),char16_t(55),char16_t(46),char16_t(48)}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"OptionsTransient", {}, {}, {}, {}};
        row.fields.reserve(10);
        row.fields.push_back(FieldDefinition{"ChargeTolerance",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(49),char16_t(101),char16_t(45),char16_t(49),char16_t(52)}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LowIteration",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{4}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PointIteration",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{10}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TotalIteration",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{5000}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SourceStepping",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{25}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MethodMaxOrder",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{2}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Method",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SourceSteppingChange",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(48)}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ErrorTolerance",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(49)}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TrapezoidalDampingFactor",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(48),char16_t(46),char16_t(53)}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Signals", {}, {}, {}, {}};
        row.children.push_back({"signal",{"SimulationSignal"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SimulationItem", {}, {}, {}, {}};
        row.fields.reserve(1);
        row.fields.push_back(FieldDefinition{"Value",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SimulationSignal", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"signal_display_name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"signal_plotted",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"signal_visible",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"signal_color",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        declare_simulation_signal(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Simulator", {}, {}, {}, {}};
        row.fields.reserve(2);
        row.fields.push_back(FieldDefinition{"tp",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Simulation type code."});
        row.fields.push_back(FieldDefinition{"gndname",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Ground net display name."});
        row.children.push_back({"signals",{"Signals"},0,1});
        row.children.push_back({"sim_ac",{"SmallSignalAC"},0,1});
        row.children.push_back({"sim_dc",{"DCTransferFunc"},0,1});
        row.children.push_back({"sim_tran",{"Transient"},0,1});
        row.children.push_back({"sim_noise",{"Noise"},0,1});
        row.children.push_back({"sim_digital",{"Digital"},0,1});
        row.children.push_back({"OptionsGeneral",{"OptionsGeneral"},0,1});
        row.children.push_back({"OptionsDC",{"OptionsDC"},0,1});
        row.children.push_back({"OptionsAC",{"OptionsAC"},0,1});
        row.children.push_back({"OptionsTransient",{"OptionsTransient"},0,1});
        row.references.push_back({"GroundNet", {"Net"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Nets"}, "Net", true}});
        row.computed.push_back({"gndnum", Calculation::reference_ordinal, "GroundNet", "Index", 0, std::int64_t{-1}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SmallSignalAC", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"Variation",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"NumberOfPoints",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"StartFrequency",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"StopFrequency",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.children.push_back({"Item",{"SimulationItem"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Transient", {}, {}, {}, {}};
        row.fields.reserve(3);
        row.fields.push_back(FieldDefinition{"StartTime",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"Step",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.fields.push_back(FieldDefinition{"StopTime",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Simulator expression or selection."});
        row.children.push_back({"Item",{"SimulationItem"},0,std::nullopt});
        records.push_back(std::move(row));
    }
}
} // namespace diptrace::detail
