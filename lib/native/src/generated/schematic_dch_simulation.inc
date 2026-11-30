// Ordered DCH simulator fields from the schematic model declarations.
constexpr std::array<std::string_view, 4> sim_ac_fields{
    "Variation",
    "NumberOfPoints",
    "StartFrequency",
    "StopFrequency",
};
constexpr std::array<std::string_view, 11> sim_dc_fields{
    "SourceType",
    "SourceRefDes",
    "StartValue",
    "Step",
    "StopValue",
    "SecondSource",
    "SecondSourceType",
    "SecondSourceRefDes",
    "SecondStartValue",
    "SecondStep",
    "SecondStopValue",
};
constexpr std::array<std::string_view, 3> sim_tran_fields{
    "StartTime",
    "Step",
    "StopTime",
};
constexpr std::array<std::string_view, 8> sim_noise_fields{
    "OutputNet",
    "ReferenceNet",
    "Source",
    "Variation",
    "NumberOfPoints",
    "StartFrequency",
    "StopFrequency",
    "PointsPerSummary",
};
constexpr std::array<std::string_view, 4> sim_digital_fields{
    "StartTime",
    "Step",
    "StopTime",
    "GroupBuses",
};
constexpr std::array arguments{
    ArgumentGroup{"sim_ac", "SmallSignalAC", sim_ac_fields},
    ArgumentGroup{"sim_dc", "DCTransferFunc", sim_dc_fields},
    ArgumentGroup{"sim_tran", "Transient", sim_tran_fields},
    ArgumentGroup{"sim_noise", "Noise", sim_noise_fields},
    ArgumentGroup{"sim_digital", "Digital", sim_digital_fields},
};
constexpr std::array OptionsGeneral_fields{
    OptionField{"NoPrintStat", FieldKind::boolean},
    OptionField{"NoPrintModelParams", FieldKind::boolean},
    OptionField{"Temp", FieldKind::text},
    OptionField{"TempNomMeasure", FieldKind::text},
};
constexpr std::array OptionsDC_fields{
    OptionField{"AbsCurrentTolerance", FieldKind::text},
    OptionField{"MinConductance", FieldKind::text},
    OptionField{"ConductanceSteps", FieldKind::integer},
    OptionField{"SkipConductanceStepping", FieldKind::boolean},
    OptionField{"Iteration", FieldKind::integer},
    OptionField{"TransferCurveIteration", FieldKind::integer},
    OptionField{"StartFromConductanceStepping", FieldKind::boolean},
    OptionField{"PivotRation", FieldKind::text},
    OptionField{"PivotTolerance", FieldKind::text},
    OptionField{"RelativeError", FieldKind::text},
    OptionField{"GroundResistor", FieldKind::text},
    OptionField{"VoltageError", FieldKind::text},
};
constexpr std::array OptionsAC_fields{
    OptionField{"NoOPAnalysis", FieldKind::boolean},
};
constexpr std::array OptionsTransient_fields{
    OptionField{"ChargeTolerance", FieldKind::text},
    OptionField{"LowIteration", FieldKind::integer},
    OptionField{"PointIteration", FieldKind::integer},
    OptionField{"TotalIteration", FieldKind::integer},
    OptionField{"SourceStepping", FieldKind::integer},
    OptionField{"MethodMaxOrder", FieldKind::integer},
    OptionField{"Method", FieldKind::integer},
    OptionField{"SourceSteppingChange", FieldKind::text},
    OptionField{"ErrorTolerance", FieldKind::text},
    OptionField{"TrapezoidalDampingFactor", FieldKind::text},
};
constexpr std::array options{
    OptionGroup{"OptionsGeneral", OptionsGeneral_fields},
    OptionGroup{"OptionsDC", OptionsDC_fields},
    OptionGroup{"OptionsAC", OptionsAC_fields},
    OptionGroup{"OptionsTransient", OptionsTransient_fields},
};
