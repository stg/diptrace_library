#pragma once

#include <string_view>

namespace diptrace::detail::pcb_asc_settings {

struct FieldName {
    std::string_view model;
    std::u16string_view saved;
};

inline constexpr FieldName table_update[]{
    {"RowType", u"DocSettings_RowType"}, {"PickOffX", u"DocSettings_PickOff_X"},
    {"PickOffY", u"DocSettings_PickOff_Y"}, {"Header", u"DocSettings_Header"},
    {"BomRowNumber", u"DocSettings_RowNumber"}, {"BomTotal", u"DocSettings_Total"},
    {"PickMirror", u"DocSettings_PickMirror"}, {"PickOrigin", u"DocSettings_PickOrigin"},
    {"AssemblyName", u"DocSettings_AssemblyName"}, {"Separator", u"DocSettings_Separator"},
};

inline constexpr FieldName board[]{
    {"Enabled", u"Enabled"}, {"Selected", u"Selected"}, {"Locked", u"Locked"}, {"PanelExclude", u"PanelExclude"},
    {"ClassToClass", u"ClassToClass"}, {"Toplock", u"Toplock"}, {"Bottomlock", u"Bottomlock"},
    {"PanelX", u"PanelX"}, {"PanelY", u"PanelY"}, {"PanelDX", u"PanelDX"}, {"PanelDY", u"PanelDY"},
    {"RailShow", u"RailShow"}, {"RailLeft", u"RailLeft"}, {"RailRight", u"RailRight"},
    {"RailTop", u"RailTop"}, {"RailBottom", u"RailBottom"},
    {"ProjectDir", u"ProjectDir"}, {"RelSchem", u"RelSchem"}, {"RelSchem_Variable", u"RelSchem_Variable"},
    {"OriginX", u"OriginX"}, {"OriginY", u"OriginY"}, {"LockNetStructure", u"LockNetStructure"},
    {"CompFontSize", u"CompFontSize"}, {"CompFontName", u"CompFontName"}, {"CompRotate", u"RotateMarkings"},
    {"PatternFontVector", u"PatternFontVector"}, {"PatternFontWidth", u"PatternFontWidth"},
    {"PatternFontScale", u"PatternFontScale"}, {"UserField1", u"UserField1"}, {"UserField2", u"UserField2"},
    {"AssyObjSilk", u"AssyObjSilk"}, {"AssyObjBorders", u"AssyObjBorders"}, {"AssyObjMarking", u"AssyObjMarking"},
    {"AssyObjBoard", u"AssyObjBoard"}, {"AssyObjPads", u"AssyObjPads"},
};

inline constexpr FieldName project_library_header[]{
    {"ProjectLibs_Name", u"ProjectLibs_Name"}, {"ProjectLibs_Type", u"ProjectLibs_Type"},
    {"ProjectLibs_Content", u"ProjectLibs_Content"},
};
inline constexpr FieldName project_library_sort[]{{"ProjectLibs_Sorted", u"ProjectLibs_Sorted"}};

inline constexpr FieldName panel[]{
    {"PanelizeSingle", u"Panelize_Single"}, {"Type", u"Panelize_Type"}, {"TabWidth", u"Panelize_TabWidth"},
    {"TabRadius", u"Panelize_TabRadius"}, {"TabStep", u"Panelize_TabStep"}, {"HoleDiam", u"Panelize_HoleDiam"},
    {"HoleStep", u"Panelize_HoleStep"}, {"HoleInset", u"Panelize_HoleInset"}, {"HoleKeepout", u"Panelize_HoleKeepout"},
    {"TabsDone", u"Panelize_TabsDone"}, {"CombinedRadius", u"Panelize_CombinedRadius"},
    {"KeepMaterial", u"Panelize_KeepMaterial"}, {"BorderTabs", u"Panelize_BorderTabs"},
};

inline constexpr FieldName panel_tabs[]{{"HorzTabsX", u"Panelize_HorzTabX"}, {"VertTabsY", u"Panelize_VertTabY"}};

inline constexpr FieldName sheet_size[]{
    {"SheetWidth", u"PageWidth"}, {"SheetHeight", u"PageHeight"}, {"LeftMargin", u"Left"},
    {"TopMargin", u"Top"}, {"RightMargin", u"Right"}, {"BottomMargin", u"Bottom"},
};
inline constexpr FieldName sheet_display[]{{"DisplayTitles", u"DisplayTitles"}, {"DisplaySheet", u"DisplaySheet"}};

inline constexpr FieldName layer_panel[]{
    {"TopAssy", u"LayerPanel_TopAssy"}, {"TopMask", u"LayerPanel_TopMask"}, {"TopPaste", u"LayerPanel_TopPaste"},
    {"BotAssy", u"LayerPanel_BotAssy"}, {"BotMask", u"LayerPanel_BotMask"}, {"BotPaste", u"LayerPanel_BotPaste"},
    {"Board", u"LayerPanel_Board"}, {"TopTerminals", u"LayerPanel_TopTerminals"},
    {"BotTerminals", u"LayerPanel_BotTerminals"}, {"TopCourtyard", u"LayerPanel_TopCourtyard"},
    {"BotCourtyard", u"LayerPanel_BotCourtyard"}, {"TopOutline", u"LayerPanel_TopOutline"},
    {"BotOutline", u"LayerPanel_BotOutline"}, {"TopDimensions", u"LayerPanel_TopDimensions"},
    {"BotDimensions", u"LayerPanel_BotDimensions"},
};

inline constexpr FieldName display[]{
    {"GridEnabled", u"GridEnabled"}, {"GridSnap", u"GridSnap"}, {"YGridIdentical", u"YGridIdentical"},
    {"OriginEnabled", u"OriginEnabled"}, {"FlipTextAuto", u"FlipTextAuto"}, {"AssyPads", u"AssyPads"},
    {"AssySilk", u"AssySilk"}, {"AssyPatBorders", u"AssyPatBorders"}, {"AssyBoardOutline", u"AssyBoardOutline"},
    {"EditInactiveLayer", u"ContrastEdit"}, {"StackLength", u"StackLength"}, {"SignalDelayLength", u"SignalDelayLength"},
    {"ShowCompFiducials", u"ShowFiducials"}, {"AxisColor", u"AxisColor"}, {"JumperLayer", u"JumperLayer"},
    {"LayerDisplayMode", u"LayerDisplayMode"}, {"GridSize", u"GridSize"}, {"YGridSize", u"YGridSize"},
    {"SilkLineWidth", u"SilkLineWidth"}, {"TableLineWidth", u"TableLineWidth"}, {"TitlesLineWidth", u"TitlesLineWidth"},
    {"BoardOutlineWidth", u"BoardOutlineWidth"}, {"AssemblyWidth", u"AssemblyWidth"}, {"CompOutlineWidth", u"CompOutlineWidth"},
    {"CourtyardWidth", u"CourtyardWidth"}, {"SolderMaskSwell", u"SolderMaskSwell"}, {"PasteMaskShrink", u"PasteMaskShrink"},
};

inline constexpr FieldName routing[]{
    {"Router", u"Router"}, {"ViaApply", u"ViaApply"}, {"PadClearance", u"PadClearance"}, {"BoardClearance", u"BoardClearance"},
    {"ViaSize", u"ViaSize"}, {"FanoutLength", u"FanoutLength"}, {"ViaHole", u"ViaHole"},
};

inline constexpr FieldName connectivity[]{
    {"Traces", u"Connectivity_Traces"}, {"Shapes", u"Connectivity_Shapes"}, {"CopperPours", u"Connectivity_Pours"},
};

inline constexpr FieldName drc[]{
    {"Name", u"DRC_Name"}, {"CheckClearance", u"DRC_CheckClearance"}, {"CheckSize", u"DRC_CheckSize"},
    {"CheckJumpers", u"DRC_CheckJumpers"}, {"CheckCopperPours", u"DRC_CheckPours"}, {"CheckClassToClass", u"DRC_ClassToClass"},
    {"CheckSilk", u"DRC_CheckSilk"}, {"CheckLength", u"DRC_CheckLength"}, {"AllLayers", u"DRC_AllLayers"},
    {"ShowList", u"DRC_ShowList"}, {"CheckKeepouts", u"DRC_CheckKeepouts"}, {"CheckSameNet", u"DRC_CheckSameNet"},
    {"CheckSameComponentPads", u"DRC_CheckSameComponent"}, {"CheckCourtyard", u"DRC_CheckCourtyard"}, {"DRCDone", u"DRC_Done"},
    {"RealTimeMode", u"DRC_OnlineMode"}, {"SilkClearance", u"DRC_SilkClearance"},
};

inline constexpr FieldName drc_clearance[]{
    {"SameTraceToTrace", u"DRC_SameTraceToTrace"}, {"SameSmdToVia", u"DRC_SameSmdToVia"},
    {"SameSmdToPad", u"DRC_SameSmdToPad"}, {"SameSmdToSmd", u"DRC_SameSmdToSmd"},
};
inline constexpr std::string_view drc_sizes[]{"MinTrace", "MinDrill", "MinRing", "MaxRing", "MaxPlatedHole", "MaxNonPlatedHole"};

} // namespace diptrace::detail::pcb_asc_settings
