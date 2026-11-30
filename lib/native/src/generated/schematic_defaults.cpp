// Generated from the active schematic record catalogue and authoring defaults.
// Relationships are expressed through native identities and projections.
#include "../schematic_schema.hpp"
#include <diptrace/detail/dimension_model.hpp>
#include <limits>

namespace diptrace::detail {
RecordInit default_schematic_document() {
    RecordInit root{"SchematicDocument", {}, {}};
    root.values.push_back({"Scale", Value{std::int64_t{100}}});
    root.values.push_back({"Xpos", Value{std::int64_t{0}}});
    root.values.push_back({"Ypos", Value{std::int64_t{0}}});
    {
        RecordInit child_1{"Schematic", {}, {}};
        child_1.values.push_back({"HidePower", Value{false}});
        child_1.values.push_back({"OriginX", Value{std::int64_t{0}}});
        child_1.values.push_back({"OriginY", Value{std::int64_t{0}}});
        child_1.values.push_back({"PartFontVector", Value{true}});
        child_1.values.push_back({"ProjectDir", Value{std::u16string{}}});
        child_1.values.push_back({"PartFontWidth", Value{std::int64_t{-1}}});
        child_1.values.push_back({"PartFontScale", Value{std::int64_t{1}}});
        child_1.values.push_back({"ShowRefDes_Global", Value{Tuple{Value{std::int64_t{1}},Value{std::int64_t{1}},Value{std::int64_t{7}}}}});
        child_1.values.push_back({"ShowName_Global", Value{Tuple{Value{std::int64_t{2}},Value{std::int64_t{2}},Value{std::int64_t{7}}}}});
        child_1.values.push_back({"ShowValue_Global", Value{Tuple{Value{std::int64_t{1}},Value{std::int64_t{7}}}}});
        child_1.values.push_back({"ShowManufacturer_Global", Value{Tuple{Value{std::int64_t{2}},Value{std::int64_t{7}}}}});
        child_1.values.push_back({"ShowDatasheet_Global", Value{Tuple{Value{std::int64_t{2}},Value{std::int64_t{7}}}}});
        child_1.values.push_back({"ProjectLibs_Name", Value{std::u16string{}}});
        child_1.values.push_back({"ProjectLibs_Type", Value{std::int64_t{0}}});
        child_1.values.push_back({"ProjectLibs_Content", Value{std::int64_t{0}}});
        child_1.values.push_back({"ProjectLibs_Sorted", Value{false}});
        child_1.values.push_back({"DesignCache_Count", Value{std::int64_t{-1}}});
        {
            RecordInit child_2{"ProjectFolders", {}, {}};
            child_1.children.push_back({"ProjectLibs_Folders", std::move(child_2)});
        }
        {
            RecordInit child_2{"ProjectLibraries", {}, {}};
            child_1.children.push_back({"ProjectLibs_Libs", std::move(child_2)});
        }
        {
            RecordInit child_2{"DesignCacheLinks", {}, {}};
            child_1.children.push_back({"DesignCache_Links", std::move(child_2)});
        }
        {
            RecordInit child_2{"Pages", {}, {}};
            {
                RecordInit child_3{"Page", {}, {}};
                child_3.values.push_back({"Zones", Value{false}});
                child_3.values.push_back({"PageWidth", Value{std::int64_t{630}}});
                child_3.values.push_back({"PageHeight", Value{std::int64_t{891}}});
                child_3.values.push_back({"HorzZones", Value{std::int64_t{8}}});
                child_3.values.push_back({"VertZones", Value{std::int64_t{8}}});
                child_3.values.push_back({"ZoneStandard", Value{std::int64_t{0}}});
                child_3.values.push_back({"ZoneFontName", Value{std::u16string{char16_t(65),char16_t(114),char16_t(105),char16_t(97),char16_t(108)}}});
                child_3.values.push_back({"ZoneFontSize", Value{std::int64_t{6}}});
                child_3.values.push_back({"ZoneBorder", Value{false}});
                child_3.values.push_back({"HorzZoneBorder", Value{std::int64_t{0}}});
                child_3.values.push_back({"VertZoneBorder", Value{std::int64_t{0}}});
                child_3.values.push_back({"PageXPos", Value{std::int64_t{0}}});
                child_3.values.push_back({"PageyPos", Value{std::int64_t{0}}});
                child_3.values.push_back({"PageScale", Value{std::int64_t{1}}});
                child_3.values.push_back({"PageType", Value{std::int64_t{0}}});
                child_3.values.push_back({"PageHiddenId", Value{std::int64_t{0}}});
                child_3.values.push_back({"FLeft", Value{std::int64_t{0}}});
                child_3.values.push_back({"FTop", Value{std::int64_t{0}}});
                child_3.values.push_back({"FRight", Value{std::int64_t{0}}});
                child_3.values.push_back({"FBottom", Value{std::int64_t{0}}});
                child_3.values.push_back({"FontLineWidth", Value{std::int64_t{-1}}});
                child_3.values.push_back({"Name", Value{std::u16string{char16_t(83),char16_t(104),char16_t(101),char16_t(101),char16_t(116),char16_t(32),char16_t(49)}}});
                {
                    RecordInit child_4{"TitleBlocks", {}, {}};
                    {
                        RecordInit child_5{"TitleBlock", {}, {}};
                        child_5.values.push_back({"Name", Value{std::u16string{}}});
                        child_5.values.push_back({"Width", Value{std::int64_t{0}}});
                        child_5.values.push_back({"Height", Value{std::int64_t{0}}});
                        {
                            RecordInit child_6{"TitleCells", {}, {}};
                            child_5.children.push_back({"Cells", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"TitleFields", {}, {}};
                            child_5.children.push_back({"Contents", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"ColumnWidths", {}, {}};
                            child_5.children.push_back({"ColWidths", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"RowHeights", {}, {}};
                            child_5.children.push_back({"RowHeights", std::move(child_6)});
                        }
                        child_4.children.push_back({"TitleBlock", std::move(child_5)});
                    }
                    {
                        RecordInit child_5{"TitleBlock", {}, {}};
                        child_5.values.push_back({"Name", Value{std::u16string{}}});
                        child_5.values.push_back({"Width", Value{std::int64_t{0}}});
                        child_5.values.push_back({"Height", Value{std::int64_t{0}}});
                        {
                            RecordInit child_6{"TitleCells", {}, {}};
                            child_5.children.push_back({"Cells", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"TitleFields", {}, {}};
                            child_5.children.push_back({"Contents", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"ColumnWidths", {}, {}};
                            child_5.children.push_back({"ColWidths", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"RowHeights", {}, {}};
                            child_5.children.push_back({"RowHeights", std::move(child_6)});
                        }
                        child_4.children.push_back({"TitleBlock", std::move(child_5)});
                    }
                    {
                        RecordInit child_5{"TitleBlock", {}, {}};
                        child_5.values.push_back({"Name", Value{std::u16string{}}});
                        child_5.values.push_back({"Width", Value{std::int64_t{0}}});
                        child_5.values.push_back({"Height", Value{std::int64_t{0}}});
                        {
                            RecordInit child_6{"TitleCells", {}, {}};
                            child_5.children.push_back({"Cells", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"TitleFields", {}, {}};
                            child_5.children.push_back({"Contents", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"ColumnWidths", {}, {}};
                            child_5.children.push_back({"ColWidths", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"RowHeights", {}, {}};
                            child_5.children.push_back({"RowHeights", std::move(child_6)});
                        }
                        child_4.children.push_back({"TitleBlock", std::move(child_5)});
                    }
                    {
                        RecordInit child_5{"TitleBlock", {}, {}};
                        child_5.values.push_back({"Name", Value{std::u16string{}}});
                        child_5.values.push_back({"Width", Value{std::int64_t{0}}});
                        child_5.values.push_back({"Height", Value{std::int64_t{0}}});
                        {
                            RecordInit child_6{"TitleCells", {}, {}};
                            child_5.children.push_back({"Cells", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"TitleFields", {}, {}};
                            child_5.children.push_back({"Contents", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"ColumnWidths", {}, {}};
                            child_5.children.push_back({"ColWidths", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"RowHeights", {}, {}};
                            child_5.children.push_back({"RowHeights", std::move(child_6)});
                        }
                        child_4.children.push_back({"TitleBlock", std::move(child_5)});
                    }
                    {
                        RecordInit child_5{"TitleBlock", {}, {}};
                        child_5.values.push_back({"Name", Value{std::u16string{}}});
                        child_5.values.push_back({"Width", Value{std::int64_t{0}}});
                        child_5.values.push_back({"Height", Value{std::int64_t{0}}});
                        {
                            RecordInit child_6{"TitleCells", {}, {}};
                            child_5.children.push_back({"Cells", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"TitleFields", {}, {}};
                            child_5.children.push_back({"Contents", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"ColumnWidths", {}, {}};
                            child_5.children.push_back({"ColWidths", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"RowHeights", {}, {}};
                            child_5.children.push_back({"RowHeights", std::move(child_6)});
                        }
                        child_4.children.push_back({"TitleBlock", std::move(child_5)});
                    }
                    {
                        RecordInit child_5{"TitleBlock", {}, {}};
                        child_5.values.push_back({"Name", Value{std::u16string{}}});
                        child_5.values.push_back({"Width", Value{std::int64_t{0}}});
                        child_5.values.push_back({"Height", Value{std::int64_t{0}}});
                        {
                            RecordInit child_6{"TitleCells", {}, {}};
                            child_5.children.push_back({"Cells", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"TitleFields", {}, {}};
                            child_5.children.push_back({"Contents", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"ColumnWidths", {}, {}};
                            child_5.children.push_back({"ColWidths", std::move(child_6)});
                        }
                        {
                            RecordInit child_6{"RowHeights", {}, {}};
                            child_5.children.push_back({"RowHeights", std::move(child_6)});
                        }
                        child_4.children.push_back({"TitleBlock", std::move(child_5)});
                    }
                    child_3.children.push_back({"TitleBlocks", std::move(child_4)});
                }
                child_2.children.push_back({"Page", std::move(child_3)});
            }
            child_1.children.push_back({"Pages", std::move(child_2)});
        }
        {
            RecordInit child_2{"Components", {}, {}};
            child_1.children.push_back({"Components", std::move(child_2)});
        }
        {
            RecordInit child_2{"Nets", {}, {}};
            child_1.children.push_back({"Nets", std::move(child_2)});
        }
        {
            RecordInit child_2{"Buses", {}, {}};
            child_1.children.push_back({"Buses", std::move(child_2)});
        }
        {
            RecordInit child_2{"PageConnectors", {}, {}};
            child_1.children.push_back({"PageConnectors", std::move(child_2)});
        }
        {
            RecordInit child_2{"SheetDrawings", {}, {}};
            child_1.children.push_back({"Shapes", std::move(child_2)});
        }
        {
            RecordInit child_2{"Tables", {}, {}};
            child_1.children.push_back({"Tables", std::move(child_2)});
        }
        {
            RecordInit child_2{"SchematicGroups", {}, {}};
            child_1.children.push_back({"Groups", std::move(child_2)});
        }
        {
            RecordInit child_2{"NetClasses", {}, {}};
            {
                RecordInit child_3{"NetClass", {}, {}};
                child_3.values.push_back({"Name", Value{std::u16string{char16_t(68),char16_t(101),char16_t(102),char16_t(97),char16_t(117),char16_t(108),char16_t(116)}}});
                child_3.values.push_back({"Type", Value{std::int64_t{0}}});
                child_3.values.push_back({"Width", Value{std::int64_t{-1}}});
                child_3.values.push_back({"Clearance", Value{std::int64_t{-1}}});
                child_3.values.push_back({"UpdateId", Value{std::int64_t{0}}});
                child_3.values.push_back({"DifClearance", Value{std::int64_t{-1}}});
                child_3.values.push_back({"MaxUncoupledLength", Value{std::int64_t{0}}});
                child_3.values.push_back({"Tolerance", Value{std::int64_t{0}}});
                child_3.values.push_back({"Phase", Value{std::int64_t{0}}});
                child_3.values.push_back({"Phase_ErrorLength", Value{std::int64_t{0}}});
                child_2.children.push_back({"NetClass", std::move(child_3)});
            }
            child_1.children.push_back({"NetClasses", std::move(child_2)});
        }
        {
            RecordInit child_2{"DifferentialPairs", {}, {}};
            child_1.children.push_back({"DifferentialPairs", std::move(child_2)});
        }
        {
            RecordInit child_2{"CacheLibrary", {}, {}};
            {
                RecordInit child_3{"Categories", {}, {}};
                child_2.children.push_back({"Categories", std::move(child_3)});
            }
            {
                RecordInit child_3{"Subfolders", {}, {}};
                child_2.children.push_back({"Subfolders", std::move(child_3)});
            }
            {
                RecordInit child_3{"Slots", {}, {}};
                child_2.children.push_back({"Slots", std::move(child_3)});
            }
            child_1.children.push_back({"CacheLib", std::move(child_2)});
        }
        {
            RecordInit child_2{"Settings", {}, {}};
            child_2.values.push_back({"GridSize", Value{std::int64_t{3}}});
            child_2.values.push_back({"OriginEnabled", Value{false}});
            child_2.values.push_back({"clAxis", Value{std::int64_t{0}}});
            child_2.values.push_back({"BusConnectionFont", Value{std::int64_t{6}}});
            child_2.values.push_back({"PinNumberFont", Value{std::int64_t{6}}});
            child_2.values.push_back({"PartFontSize", Value{std::int64_t{6}}});
            child_2.values.push_back({"PartFontColor", Value{std::int64_t{0}}});
            child_2.values.push_back({"UsePartFontColor", Value{true}});
            child_2.values.push_back({"GridEnabled", Value{true}});
            child_2.values.push_back({"GridSnap", Value{true}});
            child_2.values.push_back({"DisplayTitles", Value{false}});
            child_2.values.push_back({"DisplaySheet", Value{true}});
            child_2.values.push_back({"BusConNetName", Value{true}});
            child_2.values.push_back({"BusConNetNumber", Value{false}});
            child_2.values.push_back({"ShowPinNumbers", Value{true}});
            child_2.values.push_back({"HidePinNumbers", Value{false}});
            child_2.values.push_back({"BusConAbove", Value{true}});
            child_2.values.push_back({"BusConBelow", Value{false}});
            child_2.values.push_back({"BusLineWidth", Value{0x1.ccccccccccccdp-1}});
            child_2.values.push_back({"WireLineWidth", Value{0x1.3333333333333p-2}});
            child_2.values.push_back({"TableLineWidth", Value{0x1.3333333333333p-2}});
            child_2.values.push_back({"TitlesLineWidth", Value{0x1.3333333333333p-2}});
            child_2.values.push_back({"NodeSize", Value{0x1.ccccccccccccdp-1}});
            child_2.values.push_back({"UnitsMM", Value{true}});
            child_2.values.push_back({"UnitsMIL", Value{false}});
            child_2.values.push_back({"UnitsINCH", Value{false}});
            child_2.values.push_back({"ERC_PinType", Value{true}});
            child_2.values.push_back({"ERC_NotConnected", Value{true}});
            child_2.values.push_back({"ERC_SinglePin", Value{true}});
            child_2.values.push_back({"ERC_Short", Value{true}});
            child_2.values.push_back({"ERC_VCCTemplate", Value{std::u16string{char16_t(86),char16_t(67),char16_t(67)}}});
            child_2.values.push_back({"ERC_GNDTemplate", Value{std::u16string{char16_t(71),char16_t(78),char16_t(68)}}});
            child_2.values.push_back({"ERC_PinSuperimpose", Value{true}});
            child_2.values.push_back({"PartFontMono", Value{false}});
            child_2.values.push_back({"NetNameFontSize", Value{std::int64_t{4}}});
            child_1.children.push_back({"Settings", std::move(child_2)});
        }
        {
            auto child_2 = default_schematic_simulator();
            child_1.children.push_back({"ssimulator", std::move(child_2)});
        }
        {
            RecordInit child_2{"GlobalUserFields", {}, {}};
            child_1.children.push_back({"ShowUserfield_Global", std::move(child_2)});
        }
        root.children.push_back({"Schematic", std::move(child_1)});
    }
    return root;
}
RecordInit default_schematic_simulator() {
    RecordInit root{"Simulator", {}, {}};
    root.values.push_back({"tp", Value{std::int64_t{0}}});
    root.values.push_back({"gndname", Value{std::u16string{}}});
    {
        RecordInit child_1{"Signals", {}, {}};
        root.children.push_back({"signals", std::move(child_1)});
    }
    {
        RecordInit child_1{"SmallSignalAC", {}, {}};
        child_1.values.push_back({"Variation", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"NumberOfPoints", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"StartFrequency", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"StopFrequency", Value{std::u16string{char16_t(35)}}});
        root.children.push_back({"sim_ac", std::move(child_1)});
    }
    {
        RecordInit child_1{"DCTransferFunc", {}, {}};
        child_1.values.push_back({"SourceType", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"SourceRefDes", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"StartValue", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"Step", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"StopValue", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"SecondSource", Value{std::u16string{char16_t(45)}}});
        child_1.values.push_back({"SecondSourceType", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"SecondSourceRefDes", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"SecondStartValue", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"SecondStep", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"SecondStopValue", Value{std::u16string{char16_t(35)}}});
        root.children.push_back({"sim_dc", std::move(child_1)});
    }
    {
        RecordInit child_1{"Transient", {}, {}};
        child_1.values.push_back({"StartTime", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"Step", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"StopTime", Value{std::u16string{char16_t(35)}}});
        root.children.push_back({"sim_tran", std::move(child_1)});
    }
    {
        RecordInit child_1{"Noise", {}, {}};
        child_1.values.push_back({"OutputNet", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"ReferenceNet", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"Source", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"Variation", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"NumberOfPoints", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"StartFrequency", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"StopFrequency", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"PointsPerSummary", Value{std::u16string{char16_t(35)}}});
        root.children.push_back({"sim_noise", std::move(child_1)});
    }
    {
        RecordInit child_1{"Digital", {}, {}};
        child_1.values.push_back({"StartTime", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"Step", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"StopTime", Value{std::u16string{char16_t(35)}}});
        child_1.values.push_back({"GroupBuses", Value{std::u16string{char16_t(45)}}});
        root.children.push_back({"sim_digital", std::move(child_1)});
    }
    {
        RecordInit child_1{"OptionsGeneral", {}, {}};
        child_1.values.push_back({"NoPrintStat", Value{true}});
        child_1.values.push_back({"NoPrintModelParams", Value{true}});
        child_1.values.push_back({"Temp", Value{std::u16string{char16_t(50),char16_t(55),char16_t(46),char16_t(48)}}});
        child_1.values.push_back({"TempNomMeasure", Value{std::u16string{char16_t(50),char16_t(55),char16_t(46),char16_t(48)}}});
        root.children.push_back({"OptionsGeneral", std::move(child_1)});
    }
    {
        RecordInit child_1{"OptionsDC", {}, {}};
        child_1.values.push_back({"AbsCurrentTolerance", Value{std::u16string{char16_t(49),char16_t(112)}}});
        child_1.values.push_back({"MinConductance", Value{std::u16string{char16_t(49),char16_t(112)}}});
        child_1.values.push_back({"ConductanceSteps", Value{std::int64_t{25}}});
        child_1.values.push_back({"SkipConductanceStepping", Value{false}});
        child_1.values.push_back({"Iteration", Value{std::int64_t{100}}});
        child_1.values.push_back({"TransferCurveIteration", Value{std::int64_t{50}}});
        child_1.values.push_back({"StartFromConductanceStepping", Value{false}});
        child_1.values.push_back({"PivotRation", Value{std::u16string{char16_t(49),char16_t(101),char16_t(45),char16_t(51)}}});
        child_1.values.push_back({"PivotTolerance", Value{std::u16string{char16_t(49),char16_t(101),char16_t(45),char16_t(49),char16_t(51)}}});
        child_1.values.push_back({"RelativeError", Value{std::u16string{char16_t(49),char16_t(101),char16_t(45),char16_t(51)}}});
        child_1.values.push_back({"GroundResistor", Value{std::u16string{char16_t(49),char16_t(84)}}});
        child_1.values.push_back({"VoltageError", Value{std::u16string{char16_t(49),char16_t(117)}}});
        root.children.push_back({"OptionsDC", std::move(child_1)});
    }
    {
        RecordInit child_1{"OptionsAC", {}, {}};
        child_1.values.push_back({"NoOPAnalysis", Value{true}});
        root.children.push_back({"OptionsAC", std::move(child_1)});
    }
    {
        RecordInit child_1{"OptionsTransient", {}, {}};
        child_1.values.push_back({"ChargeTolerance", Value{std::u16string{char16_t(49),char16_t(101),char16_t(45),char16_t(49),char16_t(52)}}});
        child_1.values.push_back({"LowIteration", Value{std::int64_t{4}}});
        child_1.values.push_back({"PointIteration", Value{std::int64_t{10}}});
        child_1.values.push_back({"TotalIteration", Value{std::int64_t{5000}}});
        child_1.values.push_back({"SourceStepping", Value{std::int64_t{25}}});
        child_1.values.push_back({"MethodMaxOrder", Value{std::int64_t{2}}});
        child_1.values.push_back({"Method", Value{std::int64_t{1}}});
        child_1.values.push_back({"SourceSteppingChange", Value{std::u16string{char16_t(48)}}});
        child_1.values.push_back({"ErrorTolerance", Value{std::u16string{char16_t(49)}}});
        child_1.values.push_back({"TrapezoidalDampingFactor", Value{std::u16string{char16_t(48),char16_t(46),char16_t(53)}}});
        root.children.push_back({"OptionsTransient", std::move(child_1)});
    }
    return root;
}
RecordInit default_schematic_page() {
    RecordInit root{"Page", {}, {}};
    root.values.push_back({"Zones", Value{false}});
    root.values.push_back({"PageWidth", Value{std::int64_t{630}}});
    root.values.push_back({"PageHeight", Value{std::int64_t{891}}});
    root.values.push_back({"HorzZones", Value{std::int64_t{8}}});
    root.values.push_back({"VertZones", Value{std::int64_t{8}}});
    root.values.push_back({"ZoneStandard", Value{std::int64_t{0}}});
    root.values.push_back({"ZoneFontName", Value{std::u16string{char16_t(65),char16_t(114),char16_t(105),char16_t(97),char16_t(108)}}});
    root.values.push_back({"ZoneFontSize", Value{std::int64_t{6}}});
    root.values.push_back({"ZoneBorder", Value{false}});
    root.values.push_back({"HorzZoneBorder", Value{std::int64_t{0}}});
    root.values.push_back({"VertZoneBorder", Value{std::int64_t{0}}});
    root.values.push_back({"PageXPos", Value{std::int64_t{0}}});
    root.values.push_back({"PageyPos", Value{std::int64_t{0}}});
    root.values.push_back({"PageScale", Value{std::int64_t{1}}});
    root.values.push_back({"PageType", Value{std::int64_t{0}}});
    root.values.push_back({"PageHiddenId", Value{std::int64_t{0}}});
    root.values.push_back({"FLeft", Value{std::int64_t{0}}});
    root.values.push_back({"FTop", Value{std::int64_t{0}}});
    root.values.push_back({"FRight", Value{std::int64_t{0}}});
    root.values.push_back({"FBottom", Value{std::int64_t{0}}});
    root.values.push_back({"FontLineWidth", Value{std::int64_t{-1}}});
    root.values.push_back({"Name", Value{std::u16string{char16_t(83),char16_t(104),char16_t(101),char16_t(101),char16_t(116),char16_t(32),char16_t(49)}}});
    {
        RecordInit child_1{"TitleBlocks", {}, {}};
        {
            RecordInit child_2{"TitleBlock", {}, {}};
            child_2.values.push_back({"Name", Value{std::u16string{}}});
            child_2.values.push_back({"Width", Value{std::int64_t{0}}});
            child_2.values.push_back({"Height", Value{std::int64_t{0}}});
            {
                RecordInit child_3{"TitleCells", {}, {}};
                child_2.children.push_back({"Cells", std::move(child_3)});
            }
            {
                RecordInit child_3{"TitleFields", {}, {}};
                child_2.children.push_back({"Contents", std::move(child_3)});
            }
            {
                RecordInit child_3{"ColumnWidths", {}, {}};
                child_2.children.push_back({"ColWidths", std::move(child_3)});
            }
            {
                RecordInit child_3{"RowHeights", {}, {}};
                child_2.children.push_back({"RowHeights", std::move(child_3)});
            }
            child_1.children.push_back({"TitleBlock", std::move(child_2)});
        }
        {
            RecordInit child_2{"TitleBlock", {}, {}};
            child_2.values.push_back({"Name", Value{std::u16string{}}});
            child_2.values.push_back({"Width", Value{std::int64_t{0}}});
            child_2.values.push_back({"Height", Value{std::int64_t{0}}});
            {
                RecordInit child_3{"TitleCells", {}, {}};
                child_2.children.push_back({"Cells", std::move(child_3)});
            }
            {
                RecordInit child_3{"TitleFields", {}, {}};
                child_2.children.push_back({"Contents", std::move(child_3)});
            }
            {
                RecordInit child_3{"ColumnWidths", {}, {}};
                child_2.children.push_back({"ColWidths", std::move(child_3)});
            }
            {
                RecordInit child_3{"RowHeights", {}, {}};
                child_2.children.push_back({"RowHeights", std::move(child_3)});
            }
            child_1.children.push_back({"TitleBlock", std::move(child_2)});
        }
        {
            RecordInit child_2{"TitleBlock", {}, {}};
            child_2.values.push_back({"Name", Value{std::u16string{}}});
            child_2.values.push_back({"Width", Value{std::int64_t{0}}});
            child_2.values.push_back({"Height", Value{std::int64_t{0}}});
            {
                RecordInit child_3{"TitleCells", {}, {}};
                child_2.children.push_back({"Cells", std::move(child_3)});
            }
            {
                RecordInit child_3{"TitleFields", {}, {}};
                child_2.children.push_back({"Contents", std::move(child_3)});
            }
            {
                RecordInit child_3{"ColumnWidths", {}, {}};
                child_2.children.push_back({"ColWidths", std::move(child_3)});
            }
            {
                RecordInit child_3{"RowHeights", {}, {}};
                child_2.children.push_back({"RowHeights", std::move(child_3)});
            }
            child_1.children.push_back({"TitleBlock", std::move(child_2)});
        }
        {
            RecordInit child_2{"TitleBlock", {}, {}};
            child_2.values.push_back({"Name", Value{std::u16string{}}});
            child_2.values.push_back({"Width", Value{std::int64_t{0}}});
            child_2.values.push_back({"Height", Value{std::int64_t{0}}});
            {
                RecordInit child_3{"TitleCells", {}, {}};
                child_2.children.push_back({"Cells", std::move(child_3)});
            }
            {
                RecordInit child_3{"TitleFields", {}, {}};
                child_2.children.push_back({"Contents", std::move(child_3)});
            }
            {
                RecordInit child_3{"ColumnWidths", {}, {}};
                child_2.children.push_back({"ColWidths", std::move(child_3)});
            }
            {
                RecordInit child_3{"RowHeights", {}, {}};
                child_2.children.push_back({"RowHeights", std::move(child_3)});
            }
            child_1.children.push_back({"TitleBlock", std::move(child_2)});
        }
        {
            RecordInit child_2{"TitleBlock", {}, {}};
            child_2.values.push_back({"Name", Value{std::u16string{}}});
            child_2.values.push_back({"Width", Value{std::int64_t{0}}});
            child_2.values.push_back({"Height", Value{std::int64_t{0}}});
            {
                RecordInit child_3{"TitleCells", {}, {}};
                child_2.children.push_back({"Cells", std::move(child_3)});
            }
            {
                RecordInit child_3{"TitleFields", {}, {}};
                child_2.children.push_back({"Contents", std::move(child_3)});
            }
            {
                RecordInit child_3{"ColumnWidths", {}, {}};
                child_2.children.push_back({"ColWidths", std::move(child_3)});
            }
            {
                RecordInit child_3{"RowHeights", {}, {}};
                child_2.children.push_back({"RowHeights", std::move(child_3)});
            }
            child_1.children.push_back({"TitleBlock", std::move(child_2)});
        }
        {
            RecordInit child_2{"TitleBlock", {}, {}};
            child_2.values.push_back({"Name", Value{std::u16string{}}});
            child_2.values.push_back({"Width", Value{std::int64_t{0}}});
            child_2.values.push_back({"Height", Value{std::int64_t{0}}});
            {
                RecordInit child_3{"TitleCells", {}, {}};
                child_2.children.push_back({"Cells", std::move(child_3)});
            }
            {
                RecordInit child_3{"TitleFields", {}, {}};
                child_2.children.push_back({"Contents", std::move(child_3)});
            }
            {
                RecordInit child_3{"ColumnWidths", {}, {}};
                child_2.children.push_back({"ColWidths", std::move(child_3)});
            }
            {
                RecordInit child_3{"RowHeights", {}, {}};
                child_2.children.push_back({"RowHeights", std::move(child_3)});
            }
            child_1.children.push_back({"TitleBlock", std::move(child_2)});
        }
        root.children.push_back({"TitleBlocks", std::move(child_1)});
    }
    return root;
}
RecordInit default_schematic_part() {
    RecordInit root{"Part", {}, {}};
    root.values.push_back({"Enabled", Value{true}});
    root.values.push_back({"Selected", Value{false}});
    root.values.push_back({"Value", Value{std::u16string{}}});
    root.values.push_back({"BaseName", Value{std::u16string{}}});
    root.values.push_back({"BaseRefDes", Value{std::u16string{}}});
    root.values.push_back({"X", Value{std::int64_t{0}}});
    root.values.push_back({"Y", Value{std::int64_t{0}}});
    root.values.push_back({"Type", Value{std::int64_t{0}}});
    root.values.push_back({"Number1", Value{std::int64_t{0}}});
    root.values.push_back({"Number2", Value{std::int64_t{0}}});
    root.values.push_back({"Width", Value{std::int64_t{0}}});
    root.values.push_back({"Height", Value{std::int64_t{0}}});
    root.values.push_back({"PartNumber", Value{std::int64_t{0}}});
    root.values.push_back({"PartType", Value{std::int64_t{0}}});
    root.values.push_back({"PartName", Value{std::u16string{}}});
    root.values.push_back({"PartDescriptor", Value{std::u16string{}}});
    root.values.push_back({"AllowParts", Value{true}});
    root.values.push_back({"ShowNumbers", Value{std::int64_t{0}}});
    root.values.push_back({"PartString", Value{std::u16string{}}});
    root.values.push_back({"HiddenId", Value{std::int64_t{0}}});
    root.values.push_back({"Locked", Value{false}});
    root.values.push_back({"Angle", Value{std::int64_t{0}}});
    root.values.push_back({"LibPath", Value{std::u16string{}}});
    root.values.push_back({"LibPath_Variable", Value{std::u16string{}}});
    root.values.push_back({"ModelType", Value{std::int64_t{0}}});
    root.values.push_back({"ModelString", Value{std::u16string{}}});
    root.values.push_back({"LockProperties", Value{false}});
    root.values.push_back({"Origin_X", Value{std::int64_t{0}}});
    root.values.push_back({"Origin_Y", Value{std::int64_t{0}}});
    root.values.push_back({"Datasheet", Value{std::u16string{}}});
    root.values.push_back({"HorzFlip", Value{false}});
    root.values.push_back({"VertFlip", Value{false}});
    root.values.push_back({"ShowOrigin", Value{false}});
    root.values.push_back({"PageHiddenId", Value{std::int64_t{0}}});
    root.values.push_back({"Manufacturer", Value{std::u16string{}}});
    root.values.push_back({"Component_CategoryName", Value{std::u16string{}}});
    root.values.push_back({"Component_CategoryIndex", Value{std::int64_t{-1}}});
    root.values.push_back({"CustomMarkingFont", Value{false}});
    root.values.push_back({"MarkingFontSize", Value{std::int64_t{6}}});
    root.values.push_back({"MarkingFontAll", Value{false}});
    root.values.push_back({"ShowRefDes", Value{Tuple{Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}}}}});
    root.values.push_back({"ShowName", Value{Tuple{Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}}}}});
    root.values.push_back({"ShowValue", Value{Tuple{Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}}}}});
    root.values.push_back({"ShowManufacturer", Value{Tuple{Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}}}}});
    root.values.push_back({"ShowDatasheet", Value{Tuple{Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}},Value{std::int64_t{0}}}}});
    root.values.push_back({"Name", Value{std::u16string{}}});
    root.values.push_back({"RefDes", Value{std::u16string{}}});
    {
        RecordInit child_1{"Classifications", {}, {}};
        root.children.push_back({"Component_CategoryTypes", std::move(child_1)});
    }
    {
        RecordInit child_1{"Pins", {}, {}};
        root.children.push_back({"Pins", std::move(child_1)});
    }
    {
        RecordInit child_1{"SymbolDrawings", {}, {}};
        root.children.push_back({"Shapes", std::move(child_1)});
    }
    {
        RecordInit child_1{"ComponentUserFields", {}, {}};
        root.children.push_back({"UserFields", std::move(child_1)});
    }
    {
        RecordInit child_1{"Pattern", {}, {}};
        child_1.values.push_back({"Type", Value{std::int64_t{0}}});
        child_1.values.push_back({"VariableParameter1", Value{false}});
        child_1.values.push_back({"VariableParameter2", Value{false}});
        child_1.values.push_back({"VariableParameter3", Value{false}});
        child_1.values.push_back({"VariableParameter4", Value{false}});
        child_1.values.push_back({"VariableParameter5", Value{false}});
        child_1.values.push_back({"Number1", Value{std::int64_t{0}}});
        child_1.values.push_back({"Number2", Value{std::int64_t{0}}});
        child_1.values.push_back({"Spacing1", Value{std::int64_t{0}}});
        child_1.values.push_back({"Spacing2", Value{std::int64_t{0}}});
        child_1.values.push_back({"Spacing3", Value{std::int64_t{0}}});
        child_1.values.push_back({"LockProperties", Value{false}});
        child_1.values.push_back({"PatternOrientation", Value{std::int64_t{0}}});
        child_1.values.push_back({"Width", Value{std::int64_t{0}}});
        child_1.values.push_back({"Height", Value{std::int64_t{0}}});
        child_1.values.push_back({"OriginCross", Value{true}});
        child_1.values.push_back({"OriginCircle", Value{true}});
        child_1.values.push_back({"OriginCommon", Value{std::int64_t{1}}});
        child_1.values.push_back({"OriginCourtyard", Value{std::int64_t{0}}});
        child_1.values.push_back({"Name_Description", Value{std::u16string{}}});
        child_1.values.push_back({"Name_Unique", Value{std::u16string{}}});
        child_1.values.push_back({"RecoveryCode", Value{std::u16string{}}});
        child_1.values.push_back({"RecoveryCode_Generator", Value{true}});
        child_1.values.push_back({"RecoveryCode_Model", Value{true}});
        child_1.values.push_back({"Pattern_Manufacturer", Value{std::u16string{}}});
        child_1.values.push_back({"PadCorner", Value{std::int64_t{0}}});
        child_1.values.push_back({"PadShape_X", Value{std::int64_t{0}}});
        child_1.values.push_back({"PadShape_Y", Value{std::int64_t{0}}});
        child_1.values.push_back({"PadWidth", Value{std::int64_t{0}}});
        child_1.values.push_back({"PadHeight", Value{std::int64_t{0}}});
        child_1.values.push_back({"PadShape", Value{std::int64_t{0}}});
        child_1.values.push_back({"SurfacePad", Value{false}});
        child_1.values.push_back({"PadHole", Value{std::int64_t{0}}});
        child_1.values.push_back({"PadHoleH", Value{std::int64_t{0}}});
        child_1.values.push_back({"PadHoleType", Value{std::int64_t{0}}});
        child_1.values.push_back({"TopMask_State", Value{std::int64_t{0}}});
        child_1.values.push_back({"BotMask_State", Value{std::int64_t{0}}});
        child_1.values.push_back({"TopPaste_State", Value{std::int64_t{0}}});
        child_1.values.push_back({"BotPaste_State", Value{std::int64_t{0}}});
        child_1.values.push_back({"CustomSwell_New", Value{std::int64_t{-1000}}});
        child_1.values.push_back({"CustomShrink_New", Value{std::int64_t{-1000}}});
        child_1.values.push_back({"PadMask_Percent", Value{std::int64_t{50}}});
        child_1.values.push_back({"PadMask_EdgeGap", Value{0x1.ccccccccccccdp-1}});
        child_1.values.push_back({"PadMask_SegmentGap", Value{0x1.3333333333333p-1}});
        child_1.values.push_back({"PadMask_SegmentSide", Value{std::int64_t{3}}});
        child_1.values.push_back({"OriginX", Value{std::int64_t{0}}});
        child_1.values.push_back({"OriginY", Value{std::int64_t{0}}});
        child_1.values.push_back({"Mounting", Value{std::int64_t{-1}}});
        child_1.values.push_back({"Pattern_CategoryName", Value{std::u16string{}}});
        child_1.values.push_back({"Pattern_CategoryIndex", Value{std::int64_t{-1}}});
        child_1.values.push_back({"Name", Value{std::u16string{}}});
        {
            RecordInit child_2{"Classifications", {}, {}};
            child_1.children.push_back({"Pattern_CategoryTypes", std::move(child_2)});
        }
        {
            RecordInit child_2{"PossibleNames", {}, {}};
            child_1.children.push_back({"PossibleNames", std::move(child_2)});
        }
        {
            RecordInit child_2{"PasteSegments", {}, {}};
            child_1.children.push_back({"PadMask_TopSegments", std::move(child_2)});
        }
        {
            RecordInit child_2{"PasteSegments", {}, {}};
            child_1.children.push_back({"PadMask_BotSegments", std::move(child_2)});
        }
        {
            RecordInit child_2{"Pads", {}, {}};
            child_1.children.push_back({"Pads", std::move(child_2)});
        }
        {
            RecordInit child_2{"PatternDrawings", {}, {}};
            child_1.children.push_back({"Shapes", std::move(child_2)});
        }
        {
            RecordInit child_2{"Holes", {}, {}};
            child_1.children.push_back({"Holes", std::move(child_2)});
        }
        {
            RecordInit child_2{"Dimensions", {}, {}};
            child_1.children.push_back({"Dimensions", std::move(child_2)});
        }
        {
            RecordInit child_2{"UserFields", {}, {}};
            child_1.children.push_back({"UserFields", std::move(child_2)});
        }
        {
            RecordInit child_2{"Model3D", {}, {}};
            child_2.values.push_back({"Model3DFile", Value{std::u16string{}}});
            child_2.values.push_back({"Model3DFile_Variable", Value{std::u16string{}}});
            child_2.values.push_back({"Mirror", Value{false}});
            child_2.values.push_back({"NoSearch", Value{false}});
            child_2.values.push_back({"Units", Value{std::int64_t{0}}});
            child_2.values.push_back({"IPC_XOff", Value{std::int64_t{0}}});
            child_2.values.push_back({"IPC_YOff", Value{std::int64_t{0}}});
            child_2.values.push_back({"AutoHeight", Value{std::int64_t{0}}});
            child_2.values.push_back({"AutoColor", Value{std::int64_t{4934475}}});
            child_2.values.push_back({"Type", Value{std::int64_t{0}}});
            child_2.values.push_back({"KeepPins", Value{false}});
            {
                RecordInit child_3{"ModelOffset", {}, {}};
                child_3.values.push_back({"X", Value{std::int64_t{0}}});
                child_3.values.push_back({"Y", Value{std::int64_t{0}}});
                child_3.values.push_back({"Z", Value{std::int64_t{0}}});
                child_2.children.push_back({"Offset", std::move(child_3)});
            }
            {
                RecordInit child_3{"ModelRotate", {}, {}};
                child_3.values.push_back({"X", Value{std::int64_t{0}}});
                child_3.values.push_back({"Y", Value{std::int64_t{0}}});
                child_3.values.push_back({"Z", Value{std::int64_t{0}}});
                child_2.children.push_back({"Rotate", std::move(child_3)});
            }
            {
                RecordInit child_3{"ModelZoom", {}, {}};
                child_3.values.push_back({"X", Value{std::int64_t{1}}});
                child_3.values.push_back({"Y", Value{std::int64_t{1}}});
                child_3.values.push_back({"Z", Value{std::int64_t{1}}});
                child_2.children.push_back({"Zoom", std::move(child_3)});
            }
            child_1.children.push_back({"Model3D", std::move(child_2)});
        }
        {
            RecordInit child_2{"LocalGroups", {}, {}};
            child_1.children.push_back({"Pattern_Groups", std::move(child_2)});
        }
        {
            RecordInit child_2{"InternalConnections", {}, {}};
            child_1.children.push_back({"InternalConnections", std::move(child_2)});
        }
        {
            RecordInit child_2{"Points", {}, {}};
            child_1.children.push_back({"PadPoints", std::move(child_2)});
        }
        root.children.push_back({"Pattern", std::move(child_1)});
    }
    {
        RecordInit child_1{"ModelBody", {}, {}};
        root.children.push_back({"ModelBody", std::move(child_1)});
    }
    {
        RecordInit child_1{"Suppliers", {}, {}};
        child_1.values.push_back({"PartNumber", Value{std::u16string{}}});
        child_1.values.push_back({"Manufacturer", Value{std::u16string{}}});
        child_1.values.push_back({"Pattern", Value{std::u16string{}}});
        child_1.values.push_back({"Supplier", Value{std::u16string{}}});
        child_1.values.push_back({"SourceLocator", Value{std::u16string{}}});
        child_1.values.push_back({"Currency", Value{std::u16string{}}});
        child_1.values.push_back({"MainSupplier", Value{false}});
        {
            RecordInit child_2{"Prices", {}, {}};
            child_1.children.push_back({"Prices", std::move(child_2)});
        }
        root.children.push_back({"Suppliers", std::move(child_1)});
    }
    return root;
}
RecordInit default_schematic_pin() {
    RecordInit root{"Pin", {}, {}};
    root.values.push_back({"Enabled", Value{true}});
    root.values.push_back({"Type", Value{std::int64_t{0}}});
    root.values.push_back({"Orientation", Value{std::int64_t{0}}});
    root.values.push_back({"Length", Value{std::int64_t{3}}});
    root.values.push_back({"Name", Value{std::u16string{}}});
    root.values.push_back({"StringNumber", Value{std::u16string{}}});
    root.values.push_back({"FConnect", Value{false}});
    root.values.push_back({"ShowName", Value{true}});
    root.values.push_back({"PinNumXShift", Value{std::int64_t{0}}});
    root.values.push_back({"PinNumYShift", Value{std::int64_t{0}}});
    root.values.push_back({"PinNameXShift", Value{std::int64_t{0}}});
    root.values.push_back({"PinNameYShift", Value{std::int64_t{0}}});
    root.values.push_back({"ElectricType", Value{std::int64_t{0}}});
    root.values.push_back({"Hidden", Value{false}});
    root.values.push_back({"Locked", Value{false}});
    root.values.push_back({"ModelSig", Value{std::u16string{}}});
    root.values.push_back({"NoConnect", Value{false}});
    root.values.push_back({"NameFontSize", Value{std::int64_t{6}}});
    root.values.push_back({"NameFontWidth", Value{std::int64_t{-1}}});
    root.values.push_back({"NameFontScale", Value{std::int64_t{1}}});
    root.values.push_back({"NetName", Value{std::u16string{}}});
    root.values.push_back({"SignalDelay", Value{std::int64_t{0}}});
    root.values.push_back({"Group", Value{std::int64_t{-1}}});
    root.values.push_back({"PinNameRotate", Value{std::int64_t{0}}});
    root.values.push_back({"PinNumRotate", Value{std::int64_t{0}}});
    root.values.push_back({"NameFontMono", Value{false}});
    root.values.push_back({"X", Value{std::int64_t{0}}});
    root.values.push_back({"Y", Value{std::int64_t{0}}});
    return root;
}
RecordInit default_schematic_drawing() {
    RecordInit root{"SymbolDrawing", {}, {}};
    root.values.push_back({"Enabled", Value{true}});
    root.values.push_back({"Type", Value{std::int64_t{1}}});
    root.values.push_back({"FontSize", Value{std::int64_t{6}}});
    root.values.push_back({"FontColor", Value{std::int64_t{0}}});
    root.values.push_back({"FontName", Value{std::u16string{}}});
    root.values.push_back({"PenWidth", Value{0x1.3333333333333p-2}});
    root.values.push_back({"TextAngle", Value{std::int64_t{0}}});
    root.values.push_back({"TextHorz", Value{std::int64_t{0}}});
    root.values.push_back({"TextVert", Value{std::int64_t{0}}});
    root.values.push_back({"TextAlign", Value{std::int64_t{0}}});
    root.values.push_back({"LineSpacing", Value{0x1.3333333333333p+0}});
    root.values.push_back({"ShowPart", Value{false}});
    root.values.push_back({"MarkingGenerated", Value{false}});
    root.values.push_back({"Locked", Value{false}});
    root.values.push_back({"VectorFont", Value{true}});
    root.values.push_back({"FontWidth", Value{std::int64_t{-1}}});
    root.values.push_back({"FontScale", Value{std::int64_t{1}}});
    root.values.push_back({"FontMono", Value{false}});
    {
        RecordInit child_1{"Points", {}, {}};
        root.children.push_back({"Points_New", std::move(child_1)});
    }
    {
        RecordInit child_1{"TextLines", {}, {}};
        root.children.push_back({"TextLine", std::move(child_1)});
    }
    return root;
}
RecordInit default_schematic_net() {
    RecordInit root{"Net", {}, {}};
    root.values.push_back({"Enabled", Value{true}});
    root.values.push_back({"UniteByName", Value{false}});
    root.values.push_back({"ConnectPinByName", Value{false}});
    root.values.push_back({"Locked", Value{false}});
    root.values.push_back({"Width", Value{std::int64_t{-1}}});
    root.values.push_back({"Clearance", Value{std::int64_t{-1}}});
    root.values.push_back({"CustomColor", Value{false}});
    root.values.push_back({"WireColor", Value{std::int64_t{0}}});
    root.values.push_back({"Global", Value{false}});
    root.values.push_back({"HiddenId", Value{std::int64_t{0}}});
    root.values.push_back({"Name", Value{std::u16string{}}});
    {
        RecordInit child_1{"NetMembers", {}, {}};
        root.children.push_back({"Parts", std::move(child_1)});
    }
    {
        RecordInit child_1{"Wires", {}, {}};
        root.children.push_back({"Lines", std::move(child_1)});
    }
    return root;
}
RecordInit default_schematic_pad() {
    RecordInit root{"Pad", {}, {}};
    root.values.push_back({"Number_New", Value{std::int64_t{0}}});
    root.values.push_back({"Locked", Value{false}});
    root.values.push_back({"Sided", Value{false}});
    root.values.push_back({"DisableTopMask", Value{std::int64_t{0}}});
    root.values.push_back({"DisableBottomMask", Value{std::int64_t{0}}});
    root.values.push_back({"DisableTopPaste", Value{std::int64_t{0}}});
    root.values.push_back({"DisableBottomPaste", Value{std::int64_t{0}}});
    root.values.push_back({"CustomSwell_New", Value{std::int64_t{-1000}}});
    root.values.push_back({"CustomShrink_New", Value{std::int64_t{-1000}}});
    root.values.push_back({"PadHole", Value{std::int64_t{0}}});
    root.values.push_back({"PadHoleH", Value{std::int64_t{0}}});
    root.values.push_back({"PadHoleType", Value{std::int64_t{0}}});
    root.values.push_back({"SurfacePad", Value{false}});
    root.values.push_back({"PadShape_New", Value{std::int64_t{0}}});
    root.values.push_back({"PadAngle", Value{std::int64_t{0}}});
    root.values.push_back({"PadShape_X", Value{std::int64_t{0}}});
    root.values.push_back({"PadShape_Y", Value{std::int64_t{0}}});
    root.values.push_back({"PadCorner", Value{std::int64_t{0}}});
    root.values.push_back({"PadWidth_New", Value{std::int64_t{0}}});
    root.values.push_back({"PadHeight_New", Value{std::int64_t{0}}});
    root.values.push_back({"Standard", Value{false}});
    root.values.push_back({"PadMask_Percent", Value{std::int64_t{50}}});
    root.values.push_back({"PadMask_EdgeGap", Value{0x1.ccccccccccccdp-1}});
    root.values.push_back({"PadMask_SegmentGap", Value{0x1.3333333333333p-1}});
    root.values.push_back({"PadMask_SegmentSide", Value{std::int64_t{3}}});
    root.values.push_back({"StringNumber", Value{std::u16string{}}});
    root.values.push_back({"Name", Value{std::u16string{}}});
    root.values.push_back({"X", Value{std::int64_t{0}}});
    root.values.push_back({"Y", Value{std::int64_t{0}}});
    {
        RecordInit child_1{"PasteSegments", {}, {}};
        root.children.push_back({"PadMask_TopSegments", std::move(child_1)});
    }
    {
        RecordInit child_1{"PasteSegments", {}, {}};
        root.children.push_back({"PadMask_BotSegments", std::move(child_1)});
    }
    {
        RecordInit child_1{"Points", {}, {}};
        root.children.push_back({"PadPoints_New", std::move(child_1)});
    }
    return root;
}
RecordInit default_schematic_footprint_drawing() {
    RecordInit root{"PatternDrawing", {}, {}};
    root.values.push_back({"Type", Value{std::int64_t{0}}});
    root.values.push_back({"Locked", Value{false}});
    root.values.push_back({"Layer", Value{std::int64_t{0}}});
    root.values.push_back({"FontName", Value{std::u16string{}}});
    root.values.push_back({"VectorFont", Value{true}});
    root.values.push_back({"FontSize", Value{std::int64_t{6}}});
    root.values.push_back({"FontScale", Value{std::int64_t{1}}});
    root.values.push_back({"FontWidth", Value{std::int64_t{-1}}});
    root.values.push_back({"FontMono", Value{false}});
    root.values.push_back({"TextShow", Value{std::int64_t{0}}});
    root.values.push_back({"Width", Value{0x1.3333333333333p-2}});
    root.values.push_back({"TextAngle", Value{std::int64_t{0}}});
    root.values.push_back({"TextHorz", Value{std::int64_t{0}}});
    root.values.push_back({"TextVert", Value{std::int64_t{0}}});
    root.values.push_back({"TextAlign", Value{std::int64_t{0}}});
    root.values.push_back({"LineSpacing", Value{0x1.3333333333333p+0}});
    root.values.push_back({"AllLayers", Value{false}});
    {
        RecordInit child_1{"Points", {}, {}};
        root.children.push_back({"Points_New", std::move(child_1)});
    }
    {
        RecordInit child_1{"TextLines", {}, {}};
        root.children.push_back({"TextLine", std::move(child_1)});
    }
    return root;
}
RecordInit default_schematic_sheet_drawing() {
    RecordInit root{"SheetDrawing", {}, {}};
    root.values.push_back({"Enabled", Value{true}});
    root.values.push_back({"Selected", Value{false}});
    root.values.push_back({"Type", Value{std::int64_t{1}}});
    root.values.push_back({"FontSize", Value{std::int64_t{6}}});
    root.values.push_back({"FontColor", Value{std::int64_t{0}}});
    root.values.push_back({"Color", Value{std::int64_t{0}}});
    root.values.push_back({"BrushColor", Value{std::int64_t{0}}});
    root.values.push_back({"FontType", Value{std::int64_t{0}}});
    root.values.push_back({"PenWidth", Value{0x1.3333333333333p-2}});
    root.values.push_back({"FontName", Value{std::u16string{}}});
    root.values.push_back({"BitmapIndex", Value{std::int64_t{-1}}});
    root.values.push_back({"Locked", Value{false}});
    root.values.push_back({"VectorFont", Value{true}});
    root.values.push_back({"FontWidth", Value{std::int64_t{-1}}});
    root.values.push_back({"FontScale", Value{std::int64_t{1}}});
    root.values.push_back({"Picture_Width", Value{std::int64_t{0}}});
    root.values.push_back({"Picture_Height", Value{std::int64_t{0}}});
    root.values.push_back({"Picture_Transparent", Value{std::int64_t{0}}});
    root.values.push_back({"Picture_File", Value{std::u16string{}}});
    root.values.push_back({"Picture_File_Variable", Value{std::u16string{}}});
    root.values.push_back({"Picture_Proportions", Value{false}});
    root.values.push_back({"TextHorz", Value{std::int64_t{0}}});
    root.values.push_back({"TextVert", Value{std::int64_t{0}}});
    root.values.push_back({"TextAlign", Value{std::int64_t{0}}});
    root.values.push_back({"TextAngle", Value{std::int64_t{0}}});
    root.values.push_back({"LineSpacing", Value{0x1.3333333333333p+0}});
    root.values.push_back({"FontMono", Value{false}});
    root.values.push_back({"PictureFlipped", Value{false}});
    {
        RecordInit child_1{"Points", {}, {}};
        root.children.push_back({"Points_New", std::move(child_1)});
    }
    {
        RecordInit child_1{"TextLines", {}, {}};
        root.children.push_back({"TextLine", std::move(child_1)});
    }
    return root;
}
RecordInit default_schematic_user_field() {
    RecordInit root{"ComponentUserField", {}, {}};
    root.values.push_back({"Name", Value{std::u16string{}}});
    root.values.push_back({"Value", Value{std::u16string{}}});
    root.values.push_back({"Type", Value{std::int64_t{0}}});
    root.values.push_back({"Show", Value{std::int64_t{0}}});
    root.values.push_back({"Align", Value{std::int64_t{0}}});
    root.values.push_back({"Horz", Value{std::int64_t{0}}});
    root.values.push_back({"Vert", Value{std::int64_t{0}}});
    root.values.push_back({"X", Value{std::int64_t{0}}});
    root.values.push_back({"Y", Value{std::int64_t{0}}});
    root.values.push_back({"Angle", Value{std::int64_t{0}}});
    return root;
}
} // namespace diptrace::detail
