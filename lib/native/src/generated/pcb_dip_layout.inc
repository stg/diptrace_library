// Generated from PCB clearance and DIP capability declarations.
inline constexpr int dip_input_versions[] = {31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62};
inline constexpr int dip_output_versions[] = {54, 55, 56, 57, 58, 59, 60, 61, 62};
inline constexpr int dip_default_output_version = 62;
inline constexpr std::string_view class_clearance_columns[4][5] = {
    {"TraceToTrace", "TraceToVia", "TraceToPad", "TraceToSmd", "TraceToCopper"},
    {{}, "ViaToVia", "ViaToPad", "ViaToSmd", "ViaToCopper"},
    {{}, {}, "PadToPad", "PadToSmd", "PadToCopper"},
    {{}, {}, {}, "SmdToSmd", "SmdToCopper"}
};
