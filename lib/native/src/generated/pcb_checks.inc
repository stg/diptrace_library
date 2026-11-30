// Generated from PCB clearance declarations and check domain mappings.
inline constexpr std::string_view drc_clearance_columns[6][7] = {
    {"TraceToTrace", "TraceToVia", "TraceToPad", "TraceToSmd", "TraceToCopper", "TraceToDrill", "TraceToBoard"},
    {{}, "ViaToVia", "ViaToPad", "ViaToSmd", "ViaToCopper", "ViaToDrill", "ViaToBoard"},
    {{}, {}, "PadToPad", "PadToSmd", "PadToCopper", "PadToDrill", "PadToBoard"},
    {{}, {}, {}, "SmdToSmd", "SmdToCopper", "SmdToDrill", "SmdToBoard"},
    {{}, {}, {}, {}, "CopperToCopper", "CopperToDrill", "CopperToBoard"},
    {{}, {}, {}, {}, {}, "DrillToDrill", "DrillToBoard"}
};
inline constexpr std::pair<std::int64_t, std::int64_t> check_object_codes[] = {{200, 24}, {216, 25}, {203, 26}, {212, 27}};
