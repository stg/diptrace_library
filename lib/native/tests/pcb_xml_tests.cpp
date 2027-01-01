#include "../src/pcb_xml_input.hpp"

#include <diptrace/pcb.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>

namespace {
using namespace diptrace;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}
bool near(double a, double b) { return std::abs(a - b) < 1e-10; }

constexpr std::string_view fixture = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mil"><Board>
  <Shapes>
    <Shape Id="23" Type="Text" Layer="Signal/Plane" LayId="8" Group="9" NetId="7" Angle="8.7" LineWidth="3"
      FontSize="4" FontSizeFloat="4.5" FontWidth="2" FontMono="Y" HorzAlign="Left" VertAlign="Top" TextAlign="Right"
      TextWidth="99" TextHeight="20"><FontName>Example Font</FontName><Points><Item X="2" Y="-3"/></Points>
      <TextLines><TextLine>First</TextLine><TextLine>Second &amp; third</TextLine></TextLines></Shape>
    <Shape Id="51" Type="Picture" Layer="Non-Signal" LayId="Notes" PictureRaster="Y" PictureWidth="7" PictureHeight="5"
      PictureTransparent="25" PictureFlipped="Y"><Points><Point X="4" Y="6"/></Points>
      <PictureFile><Path>images/mark.png</Path><Var>%projectdir%/images/mark.png</Var></PictureFile>
      <PictureVector Width="8" Height="9"><Polygons><Polygon><Points>
        <Point X="1" Y="2"/><Item X="3" Y="4"/><Point X="5" Y="6"/>
      </Points></Polygon></Polygons></PictureVector>
    </Shape>
    <Shape Id="52" NetId="99"><PictureVector/></Shape>
    <Shape Id="54" Type="FillRect" Group="12"><Points><Item X="1" Y="1"/><Item X="1" Y="10"/></Points></Shape>
    <Shape Id="55" Enabled="N"/>
  </Shapes>
  <CopperPours><CopperPour Id="37" Lay="8" Group="9" NetId="7" Poured="Y" RegionsDone="Y" MinimumArea="4"
      LineWidth="3" Spoke="4 spoke 45" Type="Cross 90" RatlineMode="All Ratlines">
    <Points><Point X="1" Y="2"/><Point X="3" Y="4"/><Point X="5" Y="2"/></Points>
  </CopperPour><CopperPour Id="38"/></CopperPours>
  <ClassToClass Enabled="Y"><CTC_Cells><Cell NetClass1="79" NetClass2="79" Clearance="5"/>
    <Cell NetClass1="58" NetClass2="79"><LayerClearances><LayerClearance Id="91" Clearance="4"/>
      <LayerClearance Id="30" Clearance="-1"/></LayerClearances></Cell>
    <Cell NetClass1="58" NetClass2="58" Clearance="-1"/>
  </CTC_Cells></ClassToClass>
  <DRC AllLayers="N" CheckCopperPours="Y" CheckSameNet="Y" SilkClearance="3"><Name>Manufacturing</Name>
    <ShowList>Y</ShowList><RealTimeMode>2</RealTimeMode><DRCDone>Y</DRCDone>
    <LayClearances><LayClearance Lay="91" SameSmdToVia="3"/><LayClearance Lay="8"><ClearanceDetails TraceToPad="4"/></LayClearance>
      <LayClearance Lay="30" SameTraceToTrace="2"/></LayClearances>
    <LaySizes><LaySize Lay="8" MinDrill="7"/><LaySize Lay="91" MinTrace="9"/><LaySize Lay="30"/></LaySizes>
  </DRC>
  <LastDRC AllLayers="Y"><ShowList>Y</ShowList><DRCDone>Y</DRCDone><RealTimeMode>1</RealTimeMode>
    <LayClearances><LayClearance Lay="91" SameTraceToTrace="100"/><LayClearance Lay="0" SameTraceToTrace="3"/></LayClearances>
    <LaySizes><LaySize MinTrace="4"/></LaySizes>
  </LastDRC>
  <ViaStyles><ViaStyle Id="62" Size="30" HoleSize="12"/><ViaStyle Id="17" Lay1="0" Lay2="1" Size="25" HoleSize="10"/></ViaStyles>
  <SheetSettings><Scale>125</Scale><Xpos>10</Xpos><Ypos>-20</Ypos><SheetWidth>1000</SheetWidth><DisplaySheet>Y</DisplaySheet>
    <BorderZones><HorzZones>5</HorzZones><FontLineWidth>-2</FontLineWidth><FontSize>2</FontSize><FontSizeFloat>2.625</FontSizeFloat></BorderZones>
  </SheetSettings>
  <Settings><Markings><FontName>Board face</FontName><FontVector>Y</FontVector><FontWidth>-1</FontWidth>
    <FontSize>4</FontSize><FontSizeFloat>4.25</FontSizeFloat><RefDesGlobal SilkShow="Show" SilkAlign="Auto"/>
    <AddFieldsGlobal><AddField AssyShow="Show" AssyAlign="Left"><Name>Assembly Code</Name></AddField></AddFieldsGlobal>
  </Markings><Grid><Size>5</Size><YSize>10</YSize><Snap>N</Snap></Grid>
  <Origin><X>2</X><Y>3</Y><AxisColor>156</AxisColor></Origin><Assembly><Pads>Y</Pads><BoardOutline>N</BoardOutline></Assembly>
  <LineWidth><Silk>2</Silk><Assembly>3</Assembly></LineWidth><Routing><Router>Grid</Router><TraceWidth>10</TraceWidth>
    <TraceClearance>4</TraceClearance><ViaSize>30</ViaSize></Routing>
  <LayerPanel TopAssy="Y"><NonSignal>N</NonSignal><NonSignal>Y</NonSignal></LayerPanel>
  <RelatedSchem><Path>Control.dch</Path><Var>%projectdir%/Control.dch</Var></RelatedSchem>
  <LayerDisplayMode>Contrast</LayerDisplayMode><JumperLayer>Do Not Show</JumperLayer><LockNetStructure>Y</LockNetStructure></Settings>
  <ConnectivityCheck Traces="Y" Shapes="N" CopperPours="Y"/>
  <Panel Columns="2" Rows="3" ColumnSpacing="10" RowSpacing="20" RailShow="Y" RailLeft="6" Type="Tab Routing" TabWidth="10">
    <HorzTabsX><Item>20</Item></HorzTabsX><VertTabsY><Item>25</Item></VertTabsY></Panel>
  <ProjectLibs Sorted="Y"><Folders><Folder><Path>library</Path></Folder></Folders>
    <Libs><Lib><Path>Parts.eli</Path><Var>%projectdir%/Parts.eli</Var></Lib></Libs></ProjectLibs>
  <HierarchySheets><HSheet Number="27"><Name>Control</Name><UpdateIds><UId Name="19"><Name>Power</Name></UId></UpdateIds></HSheet></HierarchySheets>
  <BoardOutline Enabled="Y" ShieldGroup="12"><Points><Point X="10" Y="20" Arc="Y"/><Point X="30" Y="40"/></Points></BoardOutline>
  <LayerStackName>Supplied stack</LayerStackName><LayerStackItems>
    <LayerStackItem Lay="8"><Material Type="Plane" Thickness="1.5"><Name>Copper</Name></Material></LayerStackItem>
    <LayerStackItem><Material Type="Dielectric" Constant="4.6"/></LayerStackItem>
  </LayerStackItems>
  <CopperLayers><Lay Id="30"><Name>Top</Name></Lay><Lay Id="8" Type="Plane" PlanePad="Fixed Ring" PlaneRing="10" NetId="9007199254740993"><Name>Inner</Name></Lay>
    <Lay Id="91"><Name>Bottom</Name></Lay></CopperLayers>
  <NetClasses><NetClass Id="58" AllLayers="N"><Name>Default</Name><LayProperties>
    <LayProperty LayerName="Bottom" Width="12"/><LayProperty LayerName="Inner" Width="13"/>
    <LayProperty LayerName="Top" Width="11"><ClearanceDetails TraceToPad="8"/></LayProperty>
    </LayProperties><AllowedVias><ViaStyle>17</ViaStyle></AllowedVias><Autorouting RouteAllLayers="N" PriorityValue="7">
    <RouteLayers><Item>Y</Item><Item>N</Item><Item>Y</Item></RouteLayers></Autorouting></NetClass>
    <NetClass Id="79" Type="Differential Pair"><Name>Pair</Name><LayProperties><LayProperty/><LayProperty Width="99"/></LayProperties></NetClass>
  </NetClasses>
  <NonSignals><NonSignal Id="47" Side="Bottom"><Name>Notes</Name></NonSignal></NonSignals>
  <Groups><Group Id="12" Enabled="N"/><Group Id="9" Selected="Y"/></Groups><AssemblyVariants><AssemblyVariant>Demo</AssemblyVariant></AssemblyVariants>
  <Components/><Nets><Net Id="7" NetClass="79"><Name>Signal</Name><Pads/><Traces/></Net>
    <Net Id="9007199254740993" Width="15" AllowLoops="Y"><Name>Ground</Name></Net></Nets>
</Board></Source>)xml";

Document read(std::string_view xml, const Diagnostics& diagnostics = {}) {
    return pcb::read_dipxml(xml, {.diagnostics = diagnostics});
}

void omitted_class_layer_rules() {
    constexpr auto input = R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board>
      <CopperLayers><Lay Id="11"><Name>Top</Name></Lay><Lay Id="37"><Name>Bottom</Name></Lay></CopperLayers>
      <Settings><Routing><TraceWidth>0.37</TraceWidth><TraceClearance>0.24</TraceClearance></Routing></Settings>
      <NetClasses>
        <NetClass Id="18" AllLayers="N"><Name>Default</Name></NetClass>
        <NetClass Id="19" AllLayers="Y"><Name>Uniform</Name></NetClass>
        <NetClass Id="20" AllLayers="N" Type="Differential Pair"><Name>Pair</Name></NetClass>
        <NetClass Id="21" AllLayers="N"><Name>Empty</Name><LayProperties/></NetClass>
      </NetClasses><Components/>
      <Nets><Net Id="7" NetClass="21"><Name>Independent</Name></Net></Nets>
    </Board></Source>)xml";
    ConversionReport report;
    const auto document = read(input, Diagnostics{&report});
    const auto check = [](const Document& design) {
        const auto board = design.root().child("Board"), classes = board.child("NetClasses"), layers = board.child("Layers");
        const auto defaults = classes.child("NetClass").child("LayProperties");
        const auto top = defaults.child("LayProperty"), bottom = defaults.child("LayProperty", 1);
        require(defaults.child_count("LayProperty") == 2 && top.target("Layer") == layers.child("Layer")
            && bottom.target("Layer") == layers.child("Layer", 1) && near(top.number("Width"), 1.11)
            && near(top.number("Clearance"), .72)
            && bottom.number("Width") == -1. && bottom.number("Clearance") == -1.,
            "an omitted layered table initializes inherited rules with current layer references");
        const auto uniform = classes.child("NetClass", 1).child("LayProperties").child("LayProperty");
        require(!uniform.target("Layer") && uniform.number("Width") == -1. && near(uniform.number("MinWidth"), .03)
            && near(uniform.number("MaxWidth"), 300.), "an omitted uniform table initializes one unscoped rule");
        const auto pair = classes.child("NetClass", 2).child("LayProperties");
        require(pair.child_count("LayProperty") == 2 && near(pair.child("LayProperty", 1).number("DifClearance"), .72),
            "differential classes initialize their differential clearance");
        const auto empty = classes.child("NetClass", 3);
        require(empty.child("LayProperties").child_count("LayProperty") == 0
            && board.child("Nets").child("Net").target("Class") == empty,
            "a deliberately empty rule table and its net assignment survive");
    };
    check(document);
    check(read(pcb::write_dipxml(document)));
    require(std::ranges::count_if(report.notices, [](const auto& notice) {
        return notice.rule == "pcb-xml-class-layer-defaults" && notice.severity == Severity::info;
    }) == 1, "DIPXML reports its initialization of omitted rules");
}

void differential_class_routing_fallback() {
    constexpr auto input = R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board>
      <Settings><Routing><TraceWidth>0.4</TraceWidth><TraceClearance>0.2</TraceClearance></Routing></Settings>
      <NetClasses>
        <NetClass Id="0" Type="Normal" AllLayers="Y"><Name>Default</Name><LayProperties>
          <LayProperty Width="0.5" Clearance="0.3"/></LayProperties></NetClass>
        <NetClass Id="1" Type="Differential Pair" AllLayers="Y"><Name>Fallback</Name><LayProperties>
          <LayProperty Width="-0.33333" Clearance="0" DifClearance="-0.2"/></LayProperties></NetClass>
        <NetClass Id="2" Type="Differential Pair" AllLayers="Y"><Name>Active</Name><LayProperties>
          <LayProperty Width="0.6" Clearance="0.7" DifClearance="0.8"/></LayProperties></NetClass>
        <NetClass Id="3" Type="Normal" AllLayers="Y"><Name>Ordinary</Name><LayProperties>
          <LayProperty Width="-0.2" Clearance="0"/></LayProperties></NetClass>
      </NetClasses>
      <Nets><Net Id="7" NetClass="1"><Name>Pair net</Name></Net></Nets>
    </Board></Source>)xml";
    const auto property = [](const Document& document, std::size_t index) {
        return document.root().child("Board").child("NetClasses").child("NetClass", index)
            .child("LayProperties").child("LayProperty");
    };
    auto design = read(input);
    require(near(property(design, 0).number("Width"), 1.5) && near(property(design, 0).number("Clearance"), .9),
        "positive default rules take precedence over routing fallbacks");
    auto inherited = property(design, 1);
    require(near(inherited.number("Width"), 1.2) && near(inherited.number("Clearance"), .6)
        && near(inherited.number("DifClearance"), .6), "all nonpositive pair properties use the supplied fallback");
    require(near(property(design, 2).number("Width"), 1.8) && near(property(design, 2).number("Clearance"), 2.1)
        && near(property(design, 2).number("DifClearance"), 2.4) && near(property(design, 3).number("Width"), -.6)
        && property(design, 3).number("Clearance") == 0., "active pair and independent ordinary rules keep their values");

    inherited.update({{"Width", -1.}, {"Clearance", 0.}, {"DifClearance", 0.}});
    constexpr std::string_view warning = "xml-differential-class-fallback";
    for (const int version : pcb::xml_write_versions()) {
        ConversionReport report;
        const auto output = pcb::write_dipxml(design, {.version = version, .diagnostics = Diagnostics{&report}});
        const auto saved = read(output);
        const auto board = saved.root().child("Board");
        require(near(property(saved, 0).number("Width"), 1.5) && near(property(saved, 0).number("Clearance"), .9)
            && property(saved, 1).number("Width") == -1. && property(saved, 1).number("Clearance") == 0.
            && property(saved, 1).number("DifClearance") == 0. && near(property(saved, 2).number("Width"), 1.8)
            && board.child("Nets").child("Net").target("Class") == board.child("NetClasses").child("NetClass", 1),
            "DIPXML preserves the fallback separately from the positive default and the net's class target");
        require(std::ranges::none_of(report.notices, [&](const auto& notice) { return notice.rule == warning; }),
            "an exact shared fallback is lossless");
        require(pcb::write_dipxml(saved, {.version = version}) == output, "the encoded fallback is stable");
    }
    inherited.set("DifClearance", -1.);
    ConversionReport report;
    const auto conflict = read(pcb::write_dipxml(design, {.diagnostics = Diagnostics{&report}}));
    require(property(conflict, 1).number("Clearance") == -1. && property(conflict, 1).number("DifClearance") == -1.
        && inherited.number("Clearance") == 0., "a conflicting shared fallback projects on export only");
    require(std::ranges::count_if(report.notices, [&](const auto& notice) {
        return notice.rule == warning && notice.severity == Severity::warning;
    }) == 1, "distinct nonpositive clearance values produce one loss warning");
}

std::string change(std::string_view from, std::string_view to) {
    std::string changed(fixture);
    changed.replace(changed.find(from), from.size(), to);
    return changed;
}

constexpr std::string_view library = R"xml(<Library Type="DipTrace-ComponentLibrary" Version="5.3.5.1" Units="mm">
  <Categories><Category Index="12"><Name>Passives</Name></Category></Categories>
  <SubFolders><Item>Connectors</Item></SubFolders>
  <Components><Component Id="8">
    <Part PartType="Normal" RefDes="J" Width="2" Height="3" SubFolderIndex="0">
      <Name>Primary symbol</Name><LibPath><Path>connectors.eli</Path><Var>%projectdir%/connectors.eli</Var></LibPath><Category Index="12"/>
      <Groups><Item Number="81" X="1" Y="2"/></Groups>
      <Pins><Pin Id="18" X="1" Y="2" PadId="17" Group="81" Length="3"><Name>First</Name><PadNumber>1</PadNumber></Pin></Pins>
      <Shapes><Shape Id="88" Type="Line" Group="81" LineWidth="0.1"><Points><Item X="0" Y="0"/><Item X="1" Y="1"/></Points></Shape></Shapes>
      <Pattern Style="P"/><InternalConnections><IntCon X="17" Y="41"/></InternalConnections>
    </Part>
    <Part PartType="Normal"><Name>Second symbol</Name>
      <Pins><Pin Id="5" X="2" Y="1" PadId="41"><PadNumber>2</PadNumber></Pin></Pins>
    </Part>
  </Component></Components>
  <Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mil">
    <Categories><Category Number="23"><Name>Packages</Name></Category></Categories>
    <PadStyles><PadStyle Name="S" Type="Surface" Side="Top"><MainStack Shape="Rectangle" Width="12" Height="24"/></PadStyle>
      <PadStyle Name="Spare" Type="Surface"><MainStack Shape="Ellipse" Width="20" Height="10"/></PadStyle></PadStyles>
    <Patterns><Pattern PatternStyle="P" RefDes="J" Type="Free" Width="50" Height="30">
      <Name>Package</Name><Value>Default</Value><DefPad Style="S"/><Category Index="23"><Name>Packages</Name></Category>
      <Groups><Item Id="78" X="5" Y="-6"/></Groups>
      <Pads><Pad Id="17" Style="S" X="10" Y="-20" Group="78"><Number>1</Number></Pad>
        <Pad Id="41" Style="S" X="-10" Y="20"><Number>2</Number></Pad></Pads>
      <Shapes><Shape Id="9" Type="Polyline" Layer="Top Silk" Group="78" PadId="17"><Points>
        <Item X="0" Y="1"/><Item X="2" Y="-1"/></Points></Shape></Shapes>
      <Dimensions><Dimension Id="3" Type="Free" X1="1" Y1="2" X2="3" Y2="4" Connected1="Pad" SubObject1="17"/></Dimensions>
    </Pattern><Pattern PatternStyle="unused" Type="Fiducial"><Name>Independent package</Name><DefPad Style="S"/></Pattern></Patterns>
  </Library>
</Library>)xml";

void drawing_vertex_elements() {
    struct PointElements : xml::Events {
        std::string_view drawing_element;
        std::vector<std::string> path;
        std::array<int, 3> drawings{};
        std::array<int, 3> boundaries{};

        void start(std::string_view name, std::span<const xml::Attribute>, xml::Position) override {
            if (path.size() >= 4 && path.back() == "Points") {
                const auto& parent = path[path.size() - 2];
                if (parent == "Shape") {
                    const auto& owner = path[path.size() - 4];
                    require(name == drawing_element, "drawings use their DIPXML profile's vertex element");
                    if (owner == "Board") ++drawings[0];
                    else if (owner == "Pattern") ++drawings[1];
                    else if (owner == "Part") ++drawings[2];
                } else if (parent == "BoardOutline" || parent == "CopperPour" || parent == "Polygon") {
                    require(name == "Point", "board, pour and vector boundaries retain their own element");
                    ++boundaries[parent == "BoardOutline" ? 0 : (parent == "CopperPour" ? 1 : 2)];
                }
            }
            path.emplace_back(name);
        }
        void end(std::string_view, xml::Position) override { path.pop_back(); }
        void text(std::string_view, xml::Position) override {}
    };

    const auto source = read(change("<Board>", std::string(library) + "<Board>"));
    const auto original = source.root().child("Board").child("Shapes").child("Shape").child("Points").child("pt");
    for (const int version : {54, 58, 60, 62}) {
        PointElements elements;
        elements.drawing_element = version == 54 ? "Item" : "Point";
        const auto output = pcb::write_dipxml(source, {.version = version});
        xml::parse(output, elements);
        require(std::ranges::all_of(elements.drawings, [](int count) { return count > 0; })
            && std::ranges::all_of(elements.boundaries, [](int count) { return count > 0; }),
            "the fixture exercises all three drawing and boundary scopes");
        const auto reopened = read(output).root().child("Board");
        const auto drawing = reopened.child("Shapes").child("Shape").child("Points").child("pt");
        require(near(drawing.number("X"), original.number("X")) && near(drawing.number("Y"), original.number("Y")),
            "the board drawing keeps its coordinates when reopened");
    }
}

void board_drawing_default_attributes() {
    const auto design = read(R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board>
      <Shapes>
        <Shape Id="0" Type="Line" Enabled="Y" Locked="N" Selected="N" PanelExclude="N" Angle="0" NetId="-1" Group="-1">
          <Points><Point X="0" Y="0"/><Point X="1" Y="1"/></Points></Shape>
        <Shape Id="1" Type="Line" Locked="Y" Selected="Y" PanelExclude="Y" Angle="0.25" NetId="7" Group="2">
          <Points><Point X="3" Y="4"/><Point X="5" Y="6"/></Points></Shape>
      </Shapes><Groups><Group Id="2"/></Groups><Nets><Net Id="7"><Name>Signal</Name></Net></Nets>
    </Board></Source>)xml");
    for (const int version : {54, 58, 60, 62}) {
        const auto output = pcb::write_dipxml(design, {.version = version});
        const auto start = output.find("<Shape Id=\"0\"");
        const auto defaults = std::string_view(output).substr(start, output.find('>', start) - start);
        require(defaults.find(" AllLayers=\"N\"") != defaults.npos, "drawing output declares its layer scope");
        for (const auto attribute : {" Enabled=", " Selected=", " Locked=", " PanelExclude=", " Angle=", " NetId=", " Group="})
            require(defaults.find(attribute) == defaults.npos, "drawing output omits reconstructable default attributes");
        const auto saved = read(output).root().child("Board");
        const auto shapes = saved.child("Shapes"), first = shapes.child("Shape"), second = shapes.child("Shape", 1);
        require(first.boolean("Enabled") && !first.boolean("Selected") && !first.boolean("Locked")
            && !first.boolean("PanelExclude") && first.number("TextAngle") == 0.
            && !first.target("Net") && !first.target("Group"), "omitted drawing attributes reopen at the defaults");
        require(second.boolean("Selected") && second.boolean("Locked") && second.boolean("PanelExclude")
            && second.number("TextAngle") == .25 && second.target("Net") == saved.child("Nets").child("Net")
            && second.target("Group") == saved.child("Groups").child("Group"),
            "drawing output retains authored attributes and their reference targets");
    }
}

void board_settings() {
    ConversionReport report;
    const auto design = read(fixture, Diagnostics{&report});
    const auto root = design.root(), board = root.child("Board"), settings = board.child("Settings"), sheet = board.child("SheetSettings");
    require(design.schema() == pcb::schema() && root.text("Units") == u"mil" && root.number("Scale") == 125.
        && near(root.number("Xpos"), .762) && near(root.number("Ypos"), 1.524), "XML viewport uses shared units and stored axes");
    const auto border = sheet.child("BorderZones");
    require(near(sheet.number("SheetWidth"), 76.2) && sheet.boolean("DisplaySheet")
        && border.integer("HorzZones") == 5 && border.number("FontLineWidth") == -2. && border.number("FontSize") == 2.625
        && sheet.child("TitleBlocks").child_count("TitleBlock") == 6, "XML sheet dimensions, font override and default title slots");
    require(near(settings.number("GridSize"), .381) && near(settings.number("YGridSize"), .762) && !settings.boolean("GridSnap")
        && near(board.number("OriginX"), .1524) && near(board.number("OriginY"), -.2286) && settings.integer("AxisColor") == 156
        && settings.boolean("AssyPads") && !settings.boolean("AssyBoardOutline") && near(settings.number("AssemblyWidth"), .2286)
        && settings.integer("LayerDisplayMode") == 2 && settings.integer("JumperLayer") == 3
        && settings.child("Routing").integer("Router") == 1 && board.boolean("LockNetStructure"), "XML board display and routing preferences");
    const auto field = board.child("Userfields_Global").child("UserField");
    require(board.number("CompFontSize") == 4.25 && board.number("PatternFontWidth") == -1.
        && board.integer("RefDes_Global_SilkShow") == 1 && board.integer("RefDes_Global_SilkAlign") == 7
        && field.text("Value") == u"assemblycode" && field.integer("AssyAlign") == 4, "XML markings become named live preferences");
    const auto path = board.child("ProjectLibs_Libs").child("Lib");
    const auto block = board.child("HierarchySheets").child("HSheet").child("UpdateIds").child("UId");
    require(board.text("RelSchem_Variable") == u"%projectdir%/Control.dch" && path.text("Path") == u"Parts.eli"
        && path.text("VariablePath") == u"%projectdir%/Parts.eli" && board.boolean("ProjectLibs_Sorted")
        && block.integer("Id") == 19 && block.text("Name") == u"Power", "XML literal paths and hierarchy keys remain distinct");
    const auto panel = board.child("Panel");
    require(near(board.number("PanelDY"), 1.524) && near(board.number("RailLeft"), .4572)
        && near(panel.number("TabWidth"), .762) && near(panel.child("VertTabsY").child("Item").number("Position"), -1.905),
        "current panel units and vertical tab axes");
    auto legacy = change("5.3.5.1", "4.3.0.3");
    legacy.replace(legacy.find("CheckCopperPours"), std::string_view("CheckCopperPours").size(), "CheckCoperPours");
    try {
        (void)read(legacy);
        throw std::runtime_error("legacy XML pour area was accepted");
    } catch (const xml::Error& error) {
        require(std::string_view(error.what()).find("pour area") != std::string_view::npos, "legacy area limitation is explicit");
    }
    constexpr std::string_view physical_area = " MinimumArea=\"4\"";
    legacy.erase(legacy.find(physical_area), physical_area.size());
    const auto earlier = read(legacy).root().child("Board");
    const auto legacy_panel = earlier.child("Panel");
    require(near(earlier.number("PanelDY"), -1.524) && earlier.number("RailLeft") == 6.
        && legacy_panel.number("TabWidth") == 10. && legacy_panel.child("VertTabsY").child("Item").number("Position") == 25.,
        "legacy panel retains its own coordinates and shared-length fields");
    require(earlier.child("DRC").boolean("CheckCopperPours") && earlier.child("Shapes").child("Shape").number("FontWidth") == 2.,
        "legacy PCB XML check spelling and font stroke conventions are modernized");
    require(!board.child("NonSignals").child("NonSignal").boolean("Visible")
        && std::ranges::any_of(report.notices, [](const auto& entry) { return entry.rule == "non-signal-display-capacity"; }),
        "only real custom layers own visibility and unused display choices are reported");
}

void board_outline_selection_presence() {
    auto design = read(R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board>
      <BoardOutline><Points><Point X="0" Y="0"/><Point X="30" Y="0"/><Point X="30" Y="40"/></Points></BoardOutline>
    </Board></Source>)xml");
    auto board = design.root().child("Board");
    require(!board.has("Selected"), "an outline without a saved selection keeps it absent");
    for (const int version : {54, 62}) {
        const auto output = pcb::write_dipxml(design, {.version = version});
        require(output.find("<BoardOutline>") != output.npos, "DIPXML omits default outline flags");
        const auto reopened = read(output);
        require(!reopened.root().child("Board").has("Selected"), "repeated XML saves keep outline selection absent");
    }
    for (const bool selected : {false, true}) {
        board.set("Selected", selected);
        for (const int version : {54, 62}) {
            const auto reopened = read(pcb::write_dipxml(design, {.version = version}));
            const auto outline = reopened.root().child("Board");
            require(outline.has("Selected") && outline.boolean("Selected") == selected,
                "XML saves preserve both explicit outline selection values");
        }
    }
    board.set("Locked", true);
    board.set("PanelExclude", true);
    const auto locked = read(pcb::write_dipxml(design)).root().child("Board");
    require(locked.boolean("Locked") && locked.boolean("PanelExclude"), "nondefault outline flags are retained");
}

void empty_board_collections() {
    const auto design = read(R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board>
      <Components/><Nets/>
    </Board></Source>)xml");
    for (const int version : {54, 58, 60, 62}) {
        const auto output = pcb::write_dipxml(design, {.version = version});
        const auto start = output.find("<Board>");
        require(start != output.npos && output.find("<Components", start) == output.npos,
            "DIPXML omits an empty board placement collection");
        for (const auto tag : {"Nets", "Ratlines", "DifferentialPairs", "CopperPours", "Shapes"})
            require((output.find(std::string("<") + tag, start) != output.npos) == (version == 58),
                "the 4.9.5.0 PCB XML profile emits empty routing and drawing collections");
        const auto board = read(output).root().child("Board");
        for (const auto tag : {"Components", "Nets", "DifferentialPairs", "RemovedDifferentialPairs"})
            require(board.child(tag).child_count() == 0, "board import initializes empty editable collections");
    }
}

void xml_via_spans() {
    const auto design = read(R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board>
      <CopperLayers><Lay Id="0"><Name>Top</Name></Lay><Lay Id="1"><Name>Inner</Name></Lay>
        <Lay Id="2"><Name>Bottom</Name></Lay></CopperLayers>
      <ViaStyles><ViaStyle Id="0" Size="0.8" HoleSize="0.4"><Name>Through</Name></ViaStyle>
        <ViaStyle Id="1" Size="0.5" HoleSize="0.25" Lay1="0" Lay2="1"><Name>Blind</Name></ViaStyle></ViaStyles>
    </Board></Source>)xml");
    for (const int version : {54, 58, 60, 62}) {
        const auto output = pcb::write_dipxml(design, {.version = version});
        const auto start = output.find("<ViaStyle Id=\"0\"");
        const auto tag = std::string_view(output).substr(start, output.find('>', start) - start);
        require(tag.find(" Lay1=") == tag.npos && tag.find(" Lay2=") == tag.npos,
            "DIPXML omits layer selectors for through vias");
        const auto board = read(output).root().child("Board");
        const auto styles = board.child("ViaStyles"), blind = styles.child("ViaStyle", 1);
        require(styles.child("ViaStyle").boolean("Through") && !blind.boolean("Through")
            && blind.target("SpanTo") == board.child("Layers").child("Layer", 1), "blind via selectors retain their layer targets");
    }
}

void xml_class_clearance_presence() {
    auto design = read(R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board>
      <ClassToClass Enabled="N"><CTC_Cells/></ClassToClass>
    </Board></Source>)xml");
    auto board = design.root().child("Board");
    for (const int version : {54, 58, 60, 62}) {
        for (const bool enabled : {false, true}) {
            board.set("ClassToClass", enabled);
            const auto output = pcb::write_dipxml(design, {.version = version});
            const auto saved = read(output).root().child("Board");
            require(output.find("<CTC_Cells") == output.npos && saved.boolean("ClassToClass") == enabled
                && saved.child("ClassClearances").child_count("Cell") == 0,
                "DIPXML omits an empty clearance cell list and keeps its enabled flag");
        }
    }

    auto authored = read(fixture);
    auto authored_board = authored.root().child("Board");
    authored_board.set("ClassToClass", false);
    const auto output = pcb::write_dipxml(authored, {.version = 62});
    const auto saved = read(output).root().child("Board");
    const auto cells = saved.child("ClassClearances").children("Cell");
    require(output.find("<CTC_Cells>") != output.npos && !saved.boolean("ClassToClass") && cells.size() == 3
        && std::ranges::any_of(cells, [](const auto& cell) {
            const auto value = cell.get("Clearance", Null{});
            const auto* length = std::get_if<double>(&value);
            return length && near(*length, .381);
        }), "DIPXML keeps an authored clearance matrix while disabled");
}

void layer_references() {
    ConversionReport imported;
    const auto design = read(change("Width=\"15\" AllowLoops=\"Y\"",
        "Width=\"15\" AllowLoops=\"Y\" Highlighted=\"Y\" MeanderGap=\"5\""), {&imported});
    const auto board = design.root().child("Board"), layers = board.child("Layers"), nets = board.child("Nets");
    const auto plane = layers.child("Layer", 1);
    auto ground = nets.child("Net", 1);
    require(plane.integer("Type") == 1 && near(plane.number("HoleRing"), .762) && plane.target("Net") == ground
        && plane.integer("Number") == 1, "XML layer and net keys resolve without numeric truncation");
    require(near(ground.number("Width"), .8382) && near(ground.number("Clearance"), .3048)
        && std::ranges::any_of(imported.notices, [](const auto& notice) {
            return notice.rule == "pcb-net-class-routing-copy" && notice.severity == Severity::info;
        }), "XML net routing dimensions follow the board rules despite a stale width copy");
    const auto signal = nets.child("Net");
    require(!signal.boolean("Highlighted") && signal.number("MeanderGap") == -1.
        && ground.boolean("Highlighted") && near(ground.number("MeanderGap"), .381),
        "implicit net settings and explicit display-unit values are distinct");
    ground.move_to(nets, "Net", 0);
    ground.set("Name", u"Ground plane");
    require(plane.target("Net") == ground && plane.integer("NetNumber") == 0, "layer preserves identity during net edits");
    const auto stack = board.child("LayerStackItems");
    const auto copper = stack.child("LayerStackItem"), dielectric = stack.child("LayerStackItem", 1);
    require(copper.target("Layer") == plane && copper.child("Material").integer("Type") == 1
        && near(copper.child("Material").number("Thickness"), .1143) && !dielectric.target("Layer"), "XML stack owns material independently of the source layer key");
    const auto vias = board.child("ViaStyles"), through = vias.child("ViaStyle"), blind = vias.child("ViaStyle", 1);
    require(through.boolean("Through") && blind.target("FromLayer") == layers.child("Layer") && blind.target("ToLayer") == plane,
        "via style spans follow copper order and full spans remain dynamic");
    const auto classes = board.child("NetClasses"), standard = classes.child("NetClass"), pair = classes.child("NetClass", 1);
    const auto per_layer = standard.child("LayProperties").children("LayProperty");
    const auto top = layers.child("Layer");
    const auto top_rule = std::ranges::find_if(per_layer, [&](const Record& row) { return row.target("Layer") == top; });
    const auto routing = board.child("Settings").child("Routing");
    require(board.target("DefaultClass") == standard && nets.child("Net", 1).target("Class") == pair
        && top_rule != per_layer.end() && near(top_rule->number("Width"), .8382) && near(routing.number("TraceWidth"), .8382)
        && near(routing.number("TraceClearance"), .3048)
        && near(top_rule->child("ClearanceDetails").number("TraceToPad"), .6096), "class rules follow layer names and share routing defaults");
    const auto pair_rules = pair.child("LayProperties");
    const auto route_flag = standard.child("RouteLayers").child("Item", 1);
    require(pair_rules.child_count("LayProperty") == 1 && near(pair_rules.child("LayProperty").number("DifClearance"), .3048)
        && standard.child("AllowedVias").child("ViaStyle").target("Via") == blind && standard.integer("PriorityValue") == 7
        && route_flag.target("Layer") == plane && !route_flag.boolean("Enabled"), "uniform class rules, via permissions and routing flags use current records");
    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board");
    require(reopened.child("Layers").child("Layer", 1).target("Net") == reopened.child("Nets").child("Net")
        && reopened.child("Nets").child("Net").text("Name") == u"Ground plane"
        && reopened.child("Points").child("pt").boolean("Arc"), "XML board facts survive editing and native DIP output");
}

void xml_copper_layer_defaults() {
    auto design = read(fixture);
    auto plane = design.root().child("Board").child("Layers").child("Layer", 1);
    plane.set("Enabled", false);
    plane.set("Locked", true);
    for (const int version : {54, 58, 60, 62}) {
        const auto output = pcb::write_dipxml(design, {.version = version});
        const auto start = output.find("<Lay Id=\"0\"");
        const auto top_tag = std::string_view(output).substr(start, output.find('>', start) - start);
        require(top_tag.find(" Enabled=") == top_tag.npos && top_tag.find(" Locked=") == top_tag.npos
            && top_tag.find(" NetId=") == top_tag.npos, "DIPXML omits ordinary copper-layer defaults");
        const auto saved = read(output).root().child("Board");
        const auto layers = saved.child("Layers"), top = layers.child("Layer"), inner = layers.child("Layer", 1);
        require(top.boolean("Enabled") && !top.boolean("Locked") && !top.target("Net"),
            "omitted copper-layer defaults are restored when read");
        require(!inner.boolean("Enabled") && inner.boolean("Locked")
            && inner.target("Net") == saved.child("Nets").child("Net", 1),
            "nondefault copper-layer state and the assigned net are written and restored");
    }
}

void design_rules() {
    const auto design = read(fixture);
    const auto board = design.root().child("Board"), layers = board.child("Layers"), classes = board.child("NetClasses");
    const auto drc = board.child("DRC");
    auto last = board.child("LastDRC");
    const auto clearances = drc.child("LayClearances"), sizes = drc.child("LaySizes");
    const auto current = clearances.child("LayClearance", 1), previous = last.child("LayClearances");
    const auto matrix = board.child("ClassClearances"), cell = matrix.child("Cell", 1);
    const auto values = cell.child("LayerClearances");
    const auto top = layers.child("Layer"), inner = layers.child("Layer", 1);
    auto bottom = layers.child("Layer", 2), pair = classes.child("NetClass", 1);

    require(drc.text("Name") == u"Manufacturing" && drc.boolean("CheckCopperPours") && drc.boolean("CheckSameNet")
        && drc.boolean("ShowList") && drc.boolean("DRCDone") && drc.integer("RealTimeMode") == 2 && near(drc.number("SilkClearance"), .2286),
        "current check settings retain their saved values and use shared lengths");
    require(clearances.child("LayClearance").target("Layer") == top && current.target("Layer") == inner
        && current.number("SameSmdToSmd") == 0. && current.child("ClearanceDetails").number("TraceToVia") == -1.
        && near(current.child("ClearanceDetails").number("TraceToPad"), .3048)
        && sizes.child("LaySize", 2).target("Layer") == bottom && near(sizes.child("LaySize", 2).number("MinTrace"), .6858),
        "nonuniform check rules use stack order, current targets and shared defaults");
    require(last.boolean("AllLayers") && !last.has("ShowList") && !last.has("DRCDone") && !last.has("RealTimeMode")
        && previous.child_count("LayClearance") == 1 && !previous.child("LayClearance").target("Layer")
        && near(previous.child("LayClearance").number("SameTraceToTrace"), .2286)
        && near(last.child("LaySizes").child("LaySize").number("MinTrace"), .3048), "the prior profile keeps its slot-zero rule and no current UI state");
    last.set("Name", std::u16string{u"Last used rules"});
    const auto xml = pcb::write_dipxml(design, {.version = 62});
    require(xml.find(" Name=\"Manufacturing\"") != xml.npos && xml.find(" Name=\"Last used rules\"") != xml.npos
        && xml.find("<Name>Manufacturing</Name>") == xml.npos && xml.find("<Name>Last used rules</Name>") == xml.npos,
        "current DIPXML puts both profile names on the corresponding DRC attributes");
    const auto xml_board = read(xml).root().child("Board");
    require(xml_board.child("DRC").text("Name") == u"Manufacturing"
        && xml_board.child("LastDRC").text("Name") == u"Last used rules",
        "both current DIPXML profile names reopen independently");
    for (const auto revision : {54, 58, 60}) {
        ConversionReport legacy_report;
        const auto legacy = pcb::write_dipxml(design, {.version = revision, .diagnostics = Diagnostics{&legacy_report}});
        const auto legacy_drc = read(legacy).root().child("Board").child("DRC");
        require(legacy.find("Manufacturing") == legacy.npos && legacy_drc.text("Name").empty()
            && drc.text("Name") == u"Manufacturing" && legacy_drc.boolean("CheckCopperPours")
            && std::ranges::any_of(legacy_report.notices, [](const auto& notice) {
                return notice.rule == "drc-profile-name" && notice.severity == Severity::warning;
            }), "legacy DIPXML reports its active profile-name loss and preserves the rules and source name");
    }
    require(board.boolean("ClassToClass") && cell.target("Class1") == pair && cell.target("Class2") == classes.child("NetClass")
        && std::holds_alternative<Null>(matrix.child("Cell").get("Clearance"))
        && near(matrix.child("Cell", 2).number("Clearance"), .381)
        && std::holds_alternative<Null>(values.child("LayerClearance").get("Clearance"))
        && std::holds_alternative<Null>(values.child("LayerClearance", 1).get("Clearance"))
        && values.child("LayerClearance", 2).target("Layer") == bottom && near(values.child("LayerClearance", 2).number("Clearance"), .3048),
        "class pairs and per-layer values resolve independently of XML order, with independently inherited entries");

    bottom.move_to(layers, "Layer", 1);
    pair.move_to(classes, "NetClass", 0);
    require(cell.target("Class1") == pair && current.target("Layer") == inner && current.integer("Lay") == 2
        && values.child("LayerClearance", 2).target("Layer") == bottom, "reordering classes and layers keeps all current rule targets");
    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board");
    const auto saved_clearances = reopened.child("DRC").child("LayClearances");
    const auto saved_cell = reopened.child("ClassClearances").child("Cell", 1);
    require(saved_clearances.child("LayClearance", 2).target("Layer") == reopened.child("Layers").child("Layer", 2)
        && reopened.child("Layers").child("Layer", 2).text("Name") == u"Inner"
        && near(saved_clearances.child("LayClearance", 2).child("ClearanceDetails").number("TraceToPad"), .3048)
        && saved_cell.target("Class1") == reopened.child("NetClasses").child("NetClass", 1)
        && reopened.child("NetClasses").child("NetClass", 1).text("Name") == u"Pair"
        && near(saved_cell.child("LayerClearances").child("LayerClearance", 1).number("Clearance"), .3048),
        "latest DIP projects class pairs and DRC rules using edited identities");
}

void board_drawings() {
    ConversionReport report;
    const auto design = read(fixture, Diagnostics{&report});
    const auto board = design.root().child("Board"), drawings = board.child("Shapes");
    const auto groups = board.child("Groups"), layers = board.child("Layers");
    const auto text = drawings.child("Shape"), image = drawings.child("Shape", 1), plain = drawings.child("Shape", 2);
    const auto pours = board.child("CopperPours"), pour = pours.child("CopperPour"), default_pour = pours.child("CopperPour", 1);
    auto layer = layers.child("Layer", 1), net = board.child("Nets").child("Net");
    require(drawings.child_count("Shape") == 3 && groups.child_count("Group") == 1
        && std::ranges::any_of(report.notices, [](const auto& n) { return n.rule == "degenerate-board-drawing"; })
        && std::ranges::any_of(report.notices, [](const auto& n) { return n.rule == "graphic-net-normalization"; }),
        "only enabled, usable board drawings and groups remain after import");
    require(text.target("Group") == groups.child("Group") && text.target("Net") == net && text.target("LayerTarget") == layer
        && text.integer("Type") == 6 && text.integer("TextHorz") == -1 && text.integer("TextVert") == -1 && text.integer("TextAlign") == 1
        && text.number("TextAngle") == 8.7 && text.number("FontSize") == 4.5 && text.boolean("FontMono")
        && near(text.number("FontWidth"), .1524) && near(text.number("PenWidth"), .2286),
        "text fields and live references enter their shared PCB records");
    const auto anchor = text.child("Points").child("pt"), lines = text.child("TextLine");
    require(near(anchor.number("X"), .1524) && near(anchor.number("Y"), .2286) && lines.child_count("pt") == 2
        && lines.child("pt", 1).text("Text") == u"Second & third", "drawing points and decoded text enter in order");
    const auto vector = image.child("PictureVector");
    const auto vertex = vector.child("Polygons").child("Polygon").child("Points").child("Item", 1);
    require(image.target("LayerTarget") == board.child("NonSignals").child("NonSignal") && image.boolean("PictureFlipped")
        && image.boolean("PictureRaster") && image.text("Picture_File") == u"images/mark.png"
        && image.text("Picture_File_Variable") == u"%projectdir%/images/mark.png" && image.integer("BitmapIndex") == -1
        && near(image.number("PictureWidth"), .5334) && near(vector.number("Width"), .6096)
        && near(vertex.number("X"), .2286) && near(vertex.number("Y"), -.3048), "literal picture sources and vector points remain independent");
    require(!plain.target("Net") && plain.child_count("PictureVector") == 0 && plain.text("FontName") == u"Tahoma"
        && plain.number("FontSize") == 1. && plain.number("FontWidth") == -2., "unavailable net, empty picture data and drawing defaults");
    require(pour.target("Group") == text.target("Group") && pour.target("Net") == net && pour.target("Layer") == layer
        && pour.boolean("Poured") && pour.child_count("Fill") == 0 && pour.child("Points").child_count("pt") == 3
        && near(pour.number("MinimumArea"), 4 * .0762 * .0762) && near(pour.number("LineWidth"), .2286)
        && pour.number("SpokeWidth") == .99 && pour.integer("Spoke") == 3 && pour.integer("Type") == 4
        && pour.integer("RatlineMode") == 1 && default_pour.target("Layer") == layers.child("Layer")
        && default_pour.number("MinimumArea") == 9., "pours retain authored settings and absent fill, with per-layer identities");

    layer.move_to(layers, "Layer", 2);
    net.set("Name", u"Edited net");
    require(text.target("LayerTarget") == layer && text.integer("LayId") == 2 && text.target("Net") == net,
        "drawing identities follow layer reordering and net renaming");
    ConversionReport output;
    pcb::DipOutputContext context;
    context.diagnostics.report = &output;
    const auto reopened = pcb::read_dip(pcb::write_dip(design, context)).root().child("Board");
    const auto saved = reopened.child("Shapes").child("Shape");
    const auto saved_image = reopened.child("Shapes").child("Shape", 1);
    const auto saved_pour = reopened.child("CopperPours").child("CopperPour");
    require(saved.target("LayerTarget") == reopened.child("Layers").child("Layer", 2)
        && saved.target("Net") == reopened.child("Nets").child("Net") && reopened.child("Nets").child("Net").text("Name") == u"Edited net"
        && saved.child("TextLine").child("pt", 1).text("Text") == u"Second & third" && saved.number("FontSize") == 4.5
        && saved_image.boolean("PictureFlipped") && saved_image.child_count("PictureVector") == 1,
        "native DIP preserves imported drawing geometry, text, references and picture content");
    require(text.integer("Color") == -1 && saved.integer("Color") == 0
        && std::ranges::any_of(output.notices, [](const auto& n) { return n.rule == "color-rgb-range"; }),
        "binary output projects the absent XML color without altering the source");
    require(pour.boolean("Poured") && pour.child_count("Fill") == 0 && !saved_pour.boolean("Poured")
        && saved_pour.target("Layer") == reopened.child("Layers").child("Layer", 2)
        && saved_pour.child("Points").child_count("pt") == 3
        && std::ranges::any_of(output.notices, [](const auto& n) { return n.rule == "pour-fill-unavailable" && n.severity == Severity::info; }),
        "DIP writes the boundary as unfilled without changing the source pour");
}

void board_xml_monospace_style_scope() {
    auto design = read(fixture);
    auto board = design.root().child("Board");
    auto text = board.child("Shapes").child("Shape");
    const auto check = [&](bool vector, bool mono) {
        text.update({{"VectorFont", vector}, {"FontMono", mono}});
        board.update({{"PatternFontVector", vector}, {"CompFontMono", mono}});
        const auto output = pcb::write_dipxml(design, {.version = 62});
        const auto shape_offset = output.find("<Shape Id=\"0\"");
        const auto markings_offset = output.find("<Markings>");
        require(shape_offset != output.npos && markings_offset != output.npos, "board text and markings were emitted");
        const auto shape = output.substr(shape_offset, output.find('>', shape_offset)-shape_offset);
        const auto markings = output.substr(markings_offset, output.find("</Markings>", markings_offset)-markings_offset);
        require((shape.find("FontMono=") != shape.npos) == (vector || mono)
            && (markings.find("<FontMono>") != markings.npos) == (vector || mono),
            "DIPXML emits vector settings and saved choices, leaving unused system-font defaults absent");
        const auto saved = read(output).root().child("Board");
        require(saved.child("Shapes").child("Shape").boolean("FontMono") == mono
            && std::get<bool>(saved.get("CompFontMono", false)) == mono,
            "DIPXML reopens the original monospace choices");
    };
    check(true, false);
    check(false, false);
    check(false, true);
}

void compressed_pour_fills() {
    const auto source = [](std::string_view payload) {
        return change("<CopperPours>", "<CopperPourFillsZ>" + std::string(payload) + "</CopperPourFillsZ><CopperPours>");
    };
    // Base64 of raw DEFLATE containing one line, one spoke and one polygon
    // for pour 37. All three are assigned to region 2.
    const auto document = read(source("c1MwNufyUTBUMNQzVdA1AhLGIIYJkDDiCgaJA0UVjIEiCgZ6RiDBAAUQ3wAIjcBY14gLAA=="));
    const auto verify = [](const Document& design) {
        const auto pours = design.root().child("Board").child("CopperPours");
        const auto fill = pours.child("CopperPour").child("Fill");
        const auto line = fill.child("Lines").child("Line");
        const auto spoke = fill.child("SpokeLine").child("Line");
        const auto polygon = fill.child("Polygons").child("Poly");
        const auto region = fill.child("Regions").child("Region");
        const auto vertex = polygon.child("Points").child("pt", 2);
        require(near(line.number("X1"), 1.5 * .0762) && near(line.number("Y2"), 4.5 * .0762)
            && near(spoke.number("Width"), .25 * .0762) && near(vertex.number("Y"), 2 * .0762)
            && region.integer("Number") == 2 && line.target("Region") == region
            && spoke.target("Region") == region && polygon.target("Region") == region,
            "compressed copper-pour fill keeps units, geometry and region references");
        require(!pours.child("CopperPour", 1).child_count("Fill"), "a pour without a compressed fill keeps absent geometry");
    };
    verify(document);
    const auto current = pcb::write_dipxml(document);
    const auto fill_section = current.find("<CopperPourFillsZ>");
    require(fill_section != current.npos && current.find("</CopperPours>") < fill_section
        && current.find('<', current.find("</CopperPourFillsZ>") + std::string_view("</CopperPourFillsZ>").size())
            == current.find("</Board>"), "current PCB XML writes compressed fill at the end of the board");
    verify(read(current));

    ConversionReport report;
    const auto older = pcb::write_dipxml(document, {.version = 54, .diagnostics = {&report}});
    require(older.find("CopperPourFillsZ") == older.npos
        && std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "pour-fill-recalculation" && notice.severity == Severity::info;
        }), "older PCB XML omits geometric fill with an informational diagnostic");
    const auto projected = read(older).root().child("Board").child("CopperPours").child("CopperPour");
    require(projected.boolean("Poured") && !projected.child_count("Fill"), "older output preserves poured intent");

    // A header without geometry is an available empty fill for pour 37.
    const auto empty = read(source("c1MwNucCAA=="));
    const auto empty_pours = read(pcb::write_dipxml(empty)).root().child("Board").child("CopperPours");
    const auto empty_fill = empty_pours.child("CopperPour").child("Fill");
    require(!empty_fill.child_count("Lines") && !empty_fill.child_count("SpokeLine")
        && !empty_fill.child_count("Polygons") && empty_fill.child_count("Regions")
        && !empty_pours.child("CopperPour", 1).child_count("Fill"),
        "current PCB XML distinguishes available empty fill from absent fill");

    for (const auto invalid : {"%", "AA==", "c1OwtLTk8lEw4AIA", "c1MwNufyUTBSMARiYwUTBSMuAA=="}) {
        try {
            (void)read(source(invalid));
            throw std::runtime_error("invalid compressed copper-pour data was accepted");
        } catch (const xml::Error&) {}
    }
}

void embedded_library() {
    const auto design = read(change("<Board>", std::string(library) + "<Board>"));
    const auto board = design.root().child("Board"), cache = board.child("CacheLib");
    const auto slot = cache.child("Slots").child("Slot"), primary = slot.child("Definition");
    auto secondary = slot.child("Definition", 1);
    const auto pattern = primary.child("Pattern"), symbol = primary.child("Part");
    const auto pads = pattern.child("Pads"), first = pads.child("Pad");
    auto second = pads.child("Pad", 1);
    const auto pin = symbol.child("Pins").child("Pin"), other_pin = secondary.child("Part").child("Pins").child("Pin");
    const auto shape = pattern.child("Shapes").child("Shape"), dim = pattern.child("Dimensions").child("Dimension");
    const auto pair = pattern.child("InternalConnections").child("IntCon");
    require(slot.target("PinDefinition") == primary && pin.target("Pad") == first && other_pin.target("Pad") == second
        && first.integer("Id") == 17 && second.integer("Id") == 41
        && board.child("DesignCache_Links").child("Link").target("Slot") == slot,
        "all normal variant pins share the primary physical pad domain");
    require(slot.text("LibPath") == u"connectors.eli" && slot.text("VariablePath") == u"%projectdir%/connectors.eli"
        && cache.child("Subfolders").child("Folder").text("Name") == u"Connectors" && symbol.integer("SubfolderIndex") == 0
        && symbol.text("Component_CategoryName") == u"Passives" && pattern.text("Pattern_CategoryName") == u"Packages",
        "library paths and catalogues retain their own scopes");
    require(pattern.text("Value") == u"Default" && near(pattern.number("Width"), 3.81) && near(first.number("X"), .762)
        && near(first.number("Y"), 1.524) && near(first.number("PadWidth_New"), .9144) && near(pin.number("X"), 3.)
        && shape.target("Pad") == first && shape.target("Group") == first.target("Group") && dim.target("Attachment1") == first
        && pair.target("Pad1") == first && pair.target("Pad2") == second,
        "footprint geometry keeps its uncentered template frame and live local attachments");
    require(cache.child("Patterns").child_count("Pattern") == 1 && cache.child("Patterns").child("Pattern").integer("Type") == 20
        && cache.child("PadStyles").child("PadStyle").text("Name") == u"Spare", "unattached library definitions remain independently editable");

    secondary.move_to(slot, "Definition", 0);
    second.set("Id", std::int64_t{420});
    require(slot.target("PinDefinition") == primary && other_pin.target("Pad") == second,
        "reordered variants keep the selected primary pad identities");
    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board");
    const auto saved = reopened.child("CacheLib").child("Slots").child("Slot");
    const auto saved_primary = saved.child("Definition");
    require(saved_primary.child("Part").text("Name") == u"Primary symbol" && saved.target("PinDefinition") == saved_primary
        && !saved.child("Definition", 1).child_count("Pattern")
        && saved.child("Definition", 1).child("Part").child("Pins").child("Pin").target("Pad") == saved_primary.child("Pattern").child("Pads").child("Pad", 1),
        "DIP keeps the primary attachment and cross-variant pad links without adding a footprint to the secondary unit");
}

void cached_supplier_presence() {
    const auto input = change("<Board>", std::string(library) + "<Board>");
    constexpr std::string_view primary = "<Name>Primary symbol</Name>";
    const auto with_supplier = [&](std::string_view fields) {
        auto source = input;
        source.insert(source.find(primary) + primary.size(), fields);
        return read(source);
    };
    const auto parts = [](const Document& doc) {
        return doc.root().child("Board").child("CacheLib").child("Slots").child("Slot").children("Definition");
    };
    const auto no_assignment = [&](const Document& doc) {
        for (const auto& definition : parts(doc))
            require(!definition.child("Part").child_count("Suppliers"), "an unassigned supplier stays absent");
    };
    const auto omitted = read(input);
    const auto empty = with_supplier("<Suppliers/>");
    const auto blank = with_supplier("<Suppliers><Manufacturer/><Supplier/></Suppliers>");
    no_assignment(omitted);
    no_assignment(empty);
    no_assignment(blank);

    const auto populated = with_supplier(R"xml(<Suppliers>
      <PartNumber>ABC-1</PartNumber><Manufacturer>Example Maker</Manufacturer><Pattern>Header</Pattern>
      <Supplier>Example Supply</Supplier><Currency>EUR</Currency>
    </Suppliers>)xml");
    const auto check_assignment = [&](const Document& doc) {
        const auto definitions = parts(doc);
        const auto supplier = definitions[0].child("Part").child("Suppliers");
        require(supplier.text("PartNumber") == u"ABC-1" && supplier.text("Manufacturer") == u"Example Maker"
            && supplier.text("Pattern") == u"Header" && supplier.text("Supplier") == u"Example Supply"
            && supplier.text("Currency") == u"EUR", "the assigned supplier retains every DIPXML field");
        require(!definitions[1].child("Part").child_count("Suppliers"), "an assignment stays on its own variant");
    };
    check_assignment(populated);
    for (const int version : {54, 58, 60, 62}) {
        const auto output = pcb::write_dipxml(omitted, {.version = version});
        require(output == pcb::write_dipxml(empty, {.version = version})
            && output == pcb::write_dipxml(blank, {.version = version}), "blank and absent suppliers write identically");
        no_assignment(read(output));
        check_assignment(read(pcb::write_dipxml(populated, {.version = version})));
    }
}

void empty_pad_contours() {
    std::string input = R"(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">)";
    input += library;
    input += R"xml(<Board><Components><Component Id="1" RefDes="J1" PatternStyle="P"/></Components></Board></Source>)xml";
    input.insert(input.find("</PadStyles>"), R"xml(<PadStyle Name="Custom" Type="Surface" Side="Top">
      <MainStack Shape="Polygon" Width="12" Height="24"><Points>
        <Item X="-6" Y="-12"/><Item X="6" Y="-12"/><Item X="-6" Y="12"/>
      </Points></MainStack></PadStyle>)xml");
    constexpr std::string_view old_pad = R"(<Pad Id="41" Style="S")";
    input.replace(input.find(old_pad), old_pad.size(), R"(<Pad Id="41" Style="Custom")");
    const auto check = [](const Document& design) {
        const auto board = design.root().child("Board");
        const auto slot = board.child("CacheLib").child("Slots").child("Slot");
        const auto definition = slot.child("Definition");
        const auto cached = definition.child("Pattern").child("Pads");
        const auto placed = board.child("Components").child("Component").child("Pattern").child("Pads");
        for (const auto& pads : {cached, placed}) {
            require(!pads.child("Pad").child_count("PadPoints_New"), "an empty contour stays absent on the ordinary pad");
            require(pads.child("Pad", 1).child("PadPoints_New").child_count("pt") == 3,
                "the adjacent custom pad keeps its contour");
        }
        require(definition.child("Part").child("Pins").child("Pin").target("Pad") == cached.child("Pad")
            && slot.child("Definition", 1).child("Part").child("Pins").child("Pin").target("Pad") == cached.child("Pad", 1),
            "both cached pin targets stay bound to the same physical pads");
    };
    const auto omitted = read(input);
    check(omitted);
    constexpr std::string_view ordinary = R"(<MainStack Shape="Rectangle" Width="12" Height="24"/>)";
    input.replace(input.find(ordinary), ordinary.size(),
        R"(<MainStack Shape="Rectangle" Width="12" Height="24"><Points/></MainStack>)");
    const auto explicit_empty = read(input);
    check(explicit_empty);
    for (const int version : {54, 58, 60, 62}) {
        const auto output = pcb::write_dipxml(omitted, {.version = version});
        require(output == pcb::write_dipxml(explicit_empty, {.version = version}),
            "missing and empty contours write identically");
        check(read(output));
    }
}

void secondary_footprint_presence() {
    std::string source = std::string(R"(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">)")
        + std::string(library) + "<Board/></Source>";
    auto attached = source;
    constexpr std::string_view secondary = "<Name>Second symbol</Name>";
    attached.insert(attached.find(secondary) + secondary.size(), R"(<Pattern Style="Local"/>)");
    attached.insert(attached.find("</Patterns>"),
        R"(<Pattern PatternStyle="Local" Type="Free"><Origin X="20" Y="0"/><DefPad Style="S"/></Pattern>)");
    const auto slot = [](const Document& doc) { return doc.root().child("Board").child("CacheLib").child("Slots").child("Slot"); };
    const auto cleared = read(attached);
    auto placeholder = slot(cleared).child("Definition", 1).child("Pattern");
    placeholder.update({{"Width", .0001}, {"Height", .0001}, {"OriginCross", false}, {"OriginCircle", false},
        {"OriginCommon", std::int64_t{0}}, {"OriginX", 0.}, {"OriginY", 0.}, {"PadWidth", 0.}, {"PadHeight", 0.},
        {"PadShape", std::int64_t{0}}, {"SurfacePad", false}, {"Sided", false},
        {"RecoveryCode_Generator", false}, {"RecoveryCode_Model", false},
        {"CustomSwell_New", 0.}, {"CustomShrink_New", 0.}, {"PadMask_Percent", 0.}, {"PadMask_EdgeGap", 0.},
        {"PadMask_SegmentGap", 0.}, {"PadMask_SegmentSide", 0.}, {"Mounting", std::int64_t{0}},
        {"Pattern_CategoryIndex", std::int64_t{0}}});
    auto model = placeholder.child("Model3D");
    model.set("AutoColor", std::int64_t{0});
    model.child("Zoom").update({{"X", 0.}, {"Y", 0.}, {"Z", 0.}});
    for (const int version : {54, 62}) {
        const auto binary = pcb::write_dip(read(source), {.version = version});
        const auto saved = pcb::read_dip(binary);
        const auto reopened = read(pcb::write_dipxml(saved));
        require(!slot(saved).child("Definition", 1).child_count("Pattern")
            && !slot(reopened).child("Definition", 1).child_count("Pattern"),
            "a symbol-only secondary unit stays without a physical definition across the DIP/XML boundary");

        const auto with_pattern = pcb::read_dip(pcb::write_dip(read(attached), {.version = version}));
        const auto physical = slot(with_pattern).child("Definition", 1).child("Pattern");
        require(physical.text("Name").empty() && near(physical.number("OriginX"), 1.524),
            "an unnamed secondary footprint retains its explicit physical data");
        const auto cleared_reopened = pcb::read_dip(pcb::write_dip(cleared, {.version = version}));
        require(!slot(cleared_reopened).child("Definition", 1).child_count("Pattern"),
            "an all-zero secondary pattern with the minimum selection box also remains absent");
    }
}

void cached_literal_pin_pad_keys() {
    auto design = read(change("<Board>", std::string(library) + "<Board>"));
    const auto cache_slot = [](const Document& doc) {
        return doc.root().child("Board").child("CacheLib").child("Slots").child("Slot");
    };
    const auto cached_pin = [](const Record& definition) {
        return definition.child("Part").child("Pins").child("Pin");
    };
    auto pin = cached_pin(cache_slot(design).child("Definition"));
    for (const int version : {54, 58, 60, 62}) {
        for (const std::int64_t number : {0, 1, 2, 24, -2}) {
            pin.set("Number", number);
            require(!pin.target("Pad") && pin.integer("Number") == number, "a literal does not assign a physical pad");

            ConversionReport report;
            const auto exported = pcb::write_dipxml(design, {.version = version, .diagnostics = {&report}});
            const auto saved = cache_slot(read(exported));
            const auto primary = saved.child("Definition");
            const auto reopened = cached_pin(primary);
            const auto peer = cached_pin(saved.child("Definition", 1));
            require(!reopened.target("Pad") && reopened.integer("Number") == (number < 0 ? number : -1),
                "an unbound number exports without claiming a pad or rejecting the written XML");
            require(peer.target("Pad") == primary.child("Pattern").child("Pads").child("Pad", 1),
                "reserving a key leaves an explicitly selected peer pad attached");
            require(!pin.target("Pad") && pin.integer("Number") == number, "export preserves the source choice");

            require(std::ranges::count_if(report.notices, [&](const auto& note) {
                return note.rule == "unresolved-cached-pin" && note.severity == Severity::warning
                    && note.operation == Operation::export_ && std::ranges::find(note.paths, pin.path()) != note.paths.end();
            }) == (number >= 0 ? 1 : 0), "the export reports which unavailable choice will reopen unassigned");
        }
    }
    for (const std::int64_t number : {1, 2}) {
        pin.set("Number", number);
        ConversionReport report;
        const auto dip = pcb::read_dip(pcb::write_dip(design, {.version = 62, .diagnostics = {&report}}));
        const auto asc = pcb::read_asc(pcb::write_asc(design, {.version = 53, .diagnostics = {&report}}));
        for (const auto* saved : {&dip, &asc}) {
            const auto slot = cache_slot(*saved);
            const auto primary = slot.child("Definition");
            const auto unassigned = cached_pin(primary);
            require(!unassigned.target("Pad") && unassigned.integer("Number") == -1,
                "positional exporters leave a colliding literal unassigned");
            require(cached_pin(slot.child("Definition", 1)).target("Pad")
                == primary.child("Pattern").child("Pads").child("Pad", 1), "the bound peer keeps its original pad");
        }
        for (const auto rule : {"unresolved-cache-pin", "unresolved-cached-pin"}) {
            require(std::ranges::count_if(report.notices, [&](const auto& note) {
                return note.rule == rule && note.severity == Severity::warning
                    && note.operation == Operation::export_ && std::ranges::find(note.paths, pin.path()) != note.paths.end();
            }) == 1, "the positional export reports the unassigned projection");
        }
        require(!pin.target("Pad") && pin.integer("Number") == number, "positional exports preserve the source choice");
    }
}

void library_rejects_invalid_input() {
    const auto source = change("<Board>", std::string(library) + "<Board>");
    for (const auto& [before, after] : std::initializer_list<std::pair<std::string_view, std::string_view>>{
            {"PatternStyle=\"unused\"", "PatternStyle=\"P\""}, {"<Pattern Style=\"P\"", "<Pattern Style=\"unknown\""},
            {"IntCon X=\"17\"", "IntCon X=\"999\""}, {"<Name>Second symbol</Name>",
                "<Name>Second symbol</Name><LibPath><Path>another.eli</Path></LibPath>"}}) {
        auto invalid = source;
        invalid.replace(invalid.find(before), before.size(), after);
        try {
            (void)read(invalid);
            throw std::runtime_error("invalid embedded PCB library was accepted");
        } catch (const xml::Error&) {}
    }
}

void cached_conversion_diagnostics() {
    auto resources = std::string(library);
    constexpr std::string_view groups = R"(<Groups><Item Number="81" X="1" Y="2"/></Groups>)";
    resources.erase(resources.find(groups), groups.size());
    for (auto position = resources.find(R"(Group="81")"); position != std::string::npos;
         position = resources.find(R"(Group="81")"))
        resources.replace(position, std::string_view{R"(Group="81")"}.size(), R"(Group="0")");
    for (const auto key : {R"(Number="23")", R"(Index="23")"})
        resources.replace(resources.find(key), std::string_view{key}.size(), std::string_view{key}.starts_with("Number")
            ? R"(Number="0")" : R"(Index="0")");
    const auto source = change("<Board>", resources + "<Board>");
    ConversionReport report;
    const auto design = read(source, {&report});
    const auto has = [&](std::string_view rule, Severity severity) {
        return std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == rule && notice.severity == severity;
        });
    };
    require(has("empty-cached-symbol-group", Severity::info)
        && !has("unresolved-local-reference", Severity::warning), "empty symbol group zero is expected on XML import");
    const auto binary = pcb::write_dip(design, {.diagnostics = {&report}});
    const auto reopened = pcb::read_dip(binary, {.diagnostics = {&report}});
    const auto xml = read(pcb::write_dipxml(reopened, {.diagnostics = {&report}}));
    const auto cache = xml.root().child("Board").child("CacheLib");
    const auto definition = cache.child("Slots").child("Slot").child("Definition");
    const auto pin = definition.child("Part").child("Pins").child("Pin");
    require(pin.integer("UnresolvedGroupId") == 0 && std::holds_alternative<UnresolvedReference>(pin.get("Group"))
        && pin.target("Pad") == definition.child("Pattern").child("Pads").child("Pad"),
        "group zero stays unbound when binary rekeys the connected pad");
    require(has("cached-pad-persistent-key", Severity::info)
        && !has("cached-pad-persistent-key", Severity::warning)
        && !has("unresolved-local-group", Severity::warning), "lossless position and group handling is informational");
    const auto footprint = definition.child("Pattern");
    require(has("reconstructed-pattern-catalogue", Severity::info)
        && footprint.integer("Pattern_CategoryIndex") == 0 && footprint.text("Pattern_CategoryName") == u"Packages"
        && cache.child("PatternCategories").child_count("Category") == 0,
        "the classified footprint keeps the same inline selection after DIP conversion");
    require(has("independent-library-definitions", Severity::warning),
        "independent pad styles and footprints still warn");

    auto invalid_group = resources;
    invalid_group.insert(invalid_group.find("<Pins>"), groups);
    report.notices.clear();
    const auto unavailable = read(change("<Board>", invalid_group + "<Board>"), {&report});
    require(has("unresolved-local-reference", Severity::warning)
        && !has("empty-cached-symbol-group", Severity::info), "zero remains unavailable in a nonempty group table");
    require(unavailable.root().child("Board").child("CacheLib").child("Slots").child_count("Slot") == 1,
        "missing group selectors remain editable");

    auto categories = design.root().child("Board").child("CacheLib").child("PatternCategories");
    (void)categories.add("Category", {"CatalogCategory", {{"Index", std::int64_t{1}}, {"Name", u"Standalone"}}, {}});
    report.notices.clear();
    (void)pcb::write_dip(design, {.diagnostics = {&report}});
    require(!has("reconstructed-pattern-catalogue", Severity::info)
        && std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == "independent-library-definitions" && notice.severity == Severity::warning
                && notice.paths == std::vector{categories.path()};
        }), "an independent category still warns");
}

void placed_components() {
    auto source = change("<Board>", std::string(library) + "<Board>");
    constexpr std::string_view old_pad = "Id=\"17\" Style=\"S\" X=\"10\"";
    source.replace(source.find(old_pad), old_pad.size(), "Id=\"17\" Style=\"S\" X=\"20\"");
    source.insert(source.find("</Number></Pad>") + std::string_view("</Number>").size(), "<Note>Template note</Note>");
    source.replace(source.find("<Components/>"), std::string_view("<Components/>").size(), R"xml(<Components>
      <Component Id="61" PatternStyle="P" RefDes="J1" X="100" Y="-40" Angle="1.5707963267948966" Group="9"
        UpdateId="62" MarkingFontSize="4" MarkingFontSizeFloat="4.25" OriginCommon="Show" OriginCourtyard="Hide" ViaStyle="17">
        <Name>Top connector</Name><LibPath><Path>connectors.eli</Path><Var>%projectdir%/connectors.eli</Var></LibPath>
        <RefDesMarking><Silk Show="Show" Align="Position" X="8" Y="-4"/></RefDesMarking>
        <AddFields><AddField><Name>Assembly</Name><Text>Slot A</Text><Assy Show="Show"/></AddField></AddFields>
        <Pads><Pad Id="17" NetId="7" SignalDelay="2.5" ShieldGroup="3" DefStyle="N"><Note>Placed note</Note></Pad></Pads>
      </Component>
      <Component Id="82" PatternStyle="P" RefDes="J2" Side="Bottom" Flip="Y" HorzFlip="Y" X="200" Y="-40"><Value>Override</Value></Component>
    </Components>)xml");
    const auto design = read(source);
    const auto board = design.root().child("Board"), components = board.child("Components");
    const auto top = components.child("Component"), bottom = components.child("Component", 1);
    const auto top_body = top.child("Pattern"), bottom_body = bottom.child("Pattern");
    auto blank_value = source;
    constexpr std::string_view value_text = "<Value>Override</Value>";
    blank_value.replace(blank_value.find(value_text), value_text.size(), "<Value/>");
    const auto value_design = read(blank_value);
    for (const int version : {54, 62}) {
        const auto reopened = read(pcb::write_dipxml(value_design, {.version = version}));
        const auto placed = reopened.root().child("Board").child("Components");
        require(placed.child("Component").text("Value") == u"Default"
            && placed.child("Component", 1).text("Value").empty(),
            "an omitted placement value inherits the template and an explicit empty value stays empty");
    }
    const auto top_pads = top_body.child("Pads"), bottom_pads = bottom_body.child("Pads");
    auto top_pad = top_pads.child("Pad");
    const auto bottom_pad = bottom_pads.child("Pad");
    const auto template_pad = board.child("CacheLib").child("Slots").child("Slot").child("Definition").child("Pattern").child("Pads").child("Pad");
    const auto via_styles = board.child("ViaStyles");
    require(top.target("Via") == via_styles.child("ViaStyle", 1) && bottom.target("Via") == via_styles.child("ViaStyle"),
        "a missing placement selector uses the first via style and an explicit selector wins");
    require(top_pad.text("Name") == u"Placed note" && top_pad.text("Name") != template_pad.text("Name")
        && bottom_pad.text("Name") == template_pad.text("Name") && top_body.integer("OriginCommon") == 0
        && top_body.integer("OriginCourtyard") == 1, "placed notes and origin settings override the footprint");
    const auto reopened_xml = read(pcb::write_dipxml(design)).root().child("Board");
    const auto reopened_top = reopened_xml.child("Components").child("Component");
    const auto reopened_bottom = reopened_xml.child("Components").child("Component", 1);
    const auto projected_body = reopened_top.child("Pattern");
    require(reopened_top.integer("ViaStyle") == 1 && reopened_bottom.integer("ViaStyle") == 0,
        "DIPXML keeps placement style selections across a save");
    for (const auto name : {"CustomMarkingFont", "MarkingFontAll"})
        require(!top.has(name) && !reopened_top.has(name), "an omitted marking font flag stays absent in DIPXML");
    auto font_flags = design.clone();
    auto font_components = font_flags.root().child("Board").child("Components");
    font_components.child("Component").set("CustomMarkingFont", true);
    font_components.child("Component").set("MarkingFontAll", false);
    font_components.child("Component", 1).set("CustomMarkingFont", false);
    font_components.child("Component", 1).set("MarkingFontAll", true);
    for (const int version : {54, 62}) {
        const auto saved = read(pcb::write_dipxml(font_flags, {.version = version})).root().child("Board").child("Components");
        for (const auto& original : font_components.children("Component"))
            for (const auto name : {"CustomMarkingFont", "MarkingFontAll"}) {
                const auto part = saved.child("Component", original.ordinal());
                require(part.has(name) && part.boolean(name) == original.boolean(name), "both explicit marking font flag values survive");
            }
    }
    require(projected_body.child("Pads").child("Pad").text("Name") == u"Placed note"
        && projected_body.integer("OriginCommon") == 0 && projected_body.integer("OriginCourtyard") == 1,
        "DIPXML 5.3 preserves placed pad notes and origin settings");
    auto blank_note = source;
    constexpr std::string_view note_text = "<Note>Placed note</Note>";
    blank_note.replace(blank_note.find(note_text), note_text.size(), "<Note/>");
    const auto blank = read(blank_note).root().child("Board").child("Components").child("Component").child("Pattern").child("Pads").child("Pad");
    require(blank.text("Name").empty() && bottom_pad.text("Name") == u"Template note",
        "an empty note clears the template name and an omitted note inherits it");
    auto cleared_style = source;
    constexpr std::string_view style_selector = "ViaStyle=\"17\">";
    cleared_style.replace(cleared_style.find(style_selector), style_selector.size(), "ViaStyle=\"-1\">");
    const auto cleared_board = read(pcb::write_dipxml(read(cleared_style))).root().child("Board");
    require(!cleared_board.child("Components").child("Component").target("Via"),
        "an explicit absent style keeps the placement unassigned");
    require(top_body.text("RefDes") == u"J" && !top_body.has("Datasheet"), "footprint metadata follows the supplied template");
    auto missing_metadata = source;
    constexpr std::string_view prefix_attribute = "PatternStyle=\"P\" RefDes=\"J\"";
    missing_metadata.replace(missing_metadata.find(prefix_attribute), prefix_attribute.size(), "PatternStyle=\"P\"");
    const auto sparse = read(pcb::write_dipxml(read(missing_metadata))).root().child("Board").child("Components").child("Component");
    require(!sparse.child("Pattern").has("RefDes") && !sparse.child("Pattern").has("Datasheet")
        && sparse.text("RefDes") == u"J1" && sparse.text("Datasheet").empty(), "unsupplied footprint text stays absent across XML saves");
    require(top.text("RefDes") == u"J1" && top.text("BaseName") == u"Package" && top.text("Value") == u"Default"
        && top.text("LibPath_Variable") == u"%projectdir%/connectors.eli" && top.target("Group") == board.child("Groups").child("Group")
        && near(top.number("X"), 7.62) && near(top.number("Y"), 3.048) && top.number("MarkingFontSize") == 4.25
        && top.integer("GsType") == 1 && top.integer("RefDes_SilkAlign") == 8 && near(top.number("RefDes_SilkX"), .6096)
        && top.child("UserFields").child("UserField").text("Value") == u"Slot A", "placement keeps authored attributes and honors template defaults");
    require(near(top_body.number("Width"), 3.2004) && near(top_body.number("Height"), 4.8768)
        && near(top_pad.number("X"), 1.143) && near(bottom_pad.number("X"), -1.143) && near(top_pad.number("Y"), 1.524)
        && near(bottom_pad.number("Y"), top_pad.number("Y")) && near(template_pad.number("X"), 1.524)
        && bottom.boolean("BottomSide") && bottom.boolean("Flipped") && bottom.boolean("HorizontalFlip")
        && bottom.text("Value") == u"Override", "centering and bottom reflection operate on local placement geometry only");
    const auto top_shape = top_body.child("Shapes").child("Shape"), bottom_shape = bottom_body.child("Shapes").child("Shape");
    const auto top_dim = top_body.child("Dimensions").child("Dimension"), bottom_dim = bottom_body.child("Dimensions").child("Dimension");
    require(top_pad.integer("Id") == 17 && !top_pad.boolean("Standard") && top_pad.number("SignalDelay") == 2.5 && top_pad.integer("ShieldGroup") == 3
        && top_pad.target("Net") == board.child("Nets").child("Net") && !bottom_pad.target("Net")
        && top_shape.target("Pad") == top_pad && bottom_shape.target("Pad") == bottom_pad
        && top_dim.target("Attachment1") == top_pad && bottom_dim.target("Attachment1") == bottom_pad,
        "placed footprints independently own geometry, attached dimensions and pad assignments");
    top_pad.move_to(top_pads, "Pad", 1);
    top_pad.set("X", 1.25);
    auto metadata = top_body;
    metadata.update({{"Datasheet", u"Template.pdf"}, {"Pattern_Manufacturer", u"Template maker"}});
    ConversionReport report;
    const auto reopened = pcb::read_dip(pcb::write_dip(design, {.diagnostics = {&report}})).root().child("Board");
    const auto saved_top = reopened.child("Components").child("Component");
    const auto saved = saved_top.child("Pattern");
    require(std::ranges::any_of(report.notices, [&](const auto& item) {
            return item.rule == "placed-pattern-metadata" && item.severity == Severity::warning
                && item.paths == std::vector{top_body.path()};
        }) && !saved.has("RefDes") && !saved.has("Datasheet")
        && top_body.text("Datasheet") == u"Template.pdf" && top_body.text("Pattern_Manufacturer") == u"Template maker"
        && reopened.child("Components").child("Component").text("RefDes") == u"J1",
        "DIP reports loss of independent template text and writes the placed designator");
    const auto saved_pad = saved.child("Pads").child("Pad", 1);
    require(std::ranges::any_of(report.notices, [&](const auto& item) {
            return item.rule == "pad-persistent-key" && item.severity == Severity::info
                && item.paths == std::vector{top_pad.path()};
        }) && std::ranges::none_of(report.notices, [](const auto& item) {
            return item.rule == "pad-persistent-key" && item.severity == Severity::warning;
        }), "DIP reports positional keys as informational");
    const auto world_pad = [](const Record& owner, const Record& pad) {
        return geometry::transform({pad.number("X"), pad.number("Y")},
            {owner.number("X"), owner.number("Y")}, owner.number("Angle"));
    };
    const auto original_position = world_pad(top, top_pad);
    const auto saved_position = world_pad(saved_top, saved_pad);
    require(saved_pad.target("Net") == reopened.child("Nets").child("Net")
        && near(saved_position.x, original_position.x) && near(saved_position.y, original_position.y)
        && saved.child("Dimensions").child("Dimension").target("Attachment1") == saved_pad
        && near(reopened.child("Components").child("Component", 1).child("Pattern").child("Pads").child("Pad").number("X"), -1.143),
        "DIP output projects the edited pad and its live attachment without affecting other placements");

    source.insert(source.find("</PadStyles>"), R"xml(<PadStyle Name="Mark" Type="Surface"><MainStack Shape="Fiducial" Width="12" Height="24"/></PadStyle>)xml");
    source.insert(source.find("</Pads>"),
        R"xml(<Pad Id="90" Style="Mark" X="100" Y="0"><Number>3</Number></Pad>)xml");
    source.insert(source.find("PatternStyle=\"P\" RefDes=\"J1\""), "ShowFiducials=\"Hide\" ");
    const auto hidden = read(source).root().child("Board").child("Components").child("Component");
    require(near(hidden.number("X"), 7.62) && near(hidden.number("Y"), 6.096)
        && near(hidden.number("RefDes_SilkX"), .6096) && near(hidden.number("RefDes_SilkY"), -2.7432)
        && near(hidden.child("Pattern").number("Width"), 3.2004),
        "individual fiducial visibility shifts a rotated placement and the fixed marking follows board axes");
}

void legacy_placement_default_attributes() {
    auto design = pcb::new_document();
    auto components = design.root().child("Board").child("Components");
    auto neutral = components.add("Component", pcb::new_component(u"Neutral", u"J1"));
    auto edited = components.add("Component", pcb::new_component(u"Edited", u"J2"));
    neutral.update({{"Angle", 0.}, {"Flipped", false}, {"HorizontalFlip", false}, {"Selected", false},
                    {"Locked", false}, {"PanelExclude", false}, {"ShowFiducial", std::int64_t{0}},
                    {"CustomMarkingFont", false}, {"Value", u"Default"}});
    edited.update({{"X", 2.}, {"Angle", .00001}, {"Flipped", true}, {"HorizontalFlip", true}, {"Selected", true},
                   {"Locked", true}, {"PanelExclude", true}, {"ShowFiducial", std::int64_t{1}}});

    for (const int version : {54, 62}) {
        const auto output = pcb::write_dipxml(design, {.version = version});
        const auto first = output.find("<Component ", output.find("<Board"));
        require(first != std::string::npos, "DIPXML writes the placed component");
        const auto wire = std::string_view(output).substr(first, output.find("</Component>", first) - first);
        const auto header = wire.substr(0, wire.find('>'));
        for (const auto field : {"Angle", "Flip", "HorzFlip", "Selected", "Locked", "PanelExclude", "ShowFiducials"}) {
            const auto attribute = std::string(" ") + field + "=";
            require((header.find(attribute) != std::string_view::npos) == (version == 62),
                "legacy DIPXML omits initialized placement attributes");
        }
        require(header.find(" CustomMarkingFont=\"N\"") != std::string_view::npos,
            "an explicit optional font flag remains present");
        const auto reference = wire.find("<RefDes>J1</RefDes>"), name = wire.find("<Name>Neutral</Name>");
        require(reference != std::string_view::npos && name != std::string_view::npos
            && (reference < name) == (version == 54), "placement text follows the XML profile's field order");

        const auto saved = read(output).root().child("Board").child("Components");
        for (const auto& component : components.children("Component")) {
            const auto reopened = saved.child("Component", component.ordinal());
            require(reopened.number("Angle") == component.number("Angle")
                && reopened.integer("ShowFiducial") == component.integer("ShowFiducial"),
                "omitted defaults and an authored nonzero pose survive reopening");
            for (const auto flag : {"Flipped", "HorizontalFlip", "Selected", "Locked", "PanelExclude"})
                require(reopened.boolean(flag) == component.boolean(flag), "authored placement flags survive reopening");
        }
    }
}

void placed_pad_options() {
    std::string package(library);
    const auto pad_style = package.find("</PadStyle>");
    package.insert(pad_style, R"xml(<MaskPaste TopMask="Open" BotMask="Tented" TopPaste="Segments" BotPaste="No Solder"
        CustomSwell="2" CustomShrink="3" Segment_Gap="4"><TopSegments>
        <Item X1="1" Y1="2" X2="4" Y2="5"/></TopSegments></MaskPaste>)xml");
    auto source = change("<Board>", package + "<Board>");
    source.replace(source.find("<Components/>"), std::string_view("<Components/>").size(), R"xml(<Components>
      <Component Id="61" PatternStyle="P" RefDes="J1"><Pads>
        <Pad Id="17" DefStyle="N"><HideRingLay><Item>8</Item></HideRingLay><BlindLay><Item>91</Item></BlindLay>
          <MaskPaste TopMask="By Paste" Segment_Percent="35" Segment_Side="39.37007874015748"><TopSegments/></MaskPaste>
          <CustomSpokes><CustomSpoke Lay="8" Type="1" Spoke="2" Width="3"/><CustomSpoke Type="2" Width="5"/></CustomSpokes>
          <TeardropParams PadVia="2" PadViaWidth="42" SmdLength="12.5"/>
        </Pad>
        <Pad Id="41"><MaskPaste TopMask="Tented"/>
          <TeardropParams PadViaWidth="17" SmdLength="9" TraceLength="6"/>
        </Pad>
      </Pads></Component>
      <Component Id="82" PatternStyle="P" RefDes="J2" Side="Bottom"><Pads>
        <Pad Id="17" DefStyle="Y"><MaskPaste CustomSwell=".5"><BotSegments><Item X1="2" Y1="-1" X2="7" Y2="3"/></BotSegments></MaskPaste>
          <TeardropParams PadViaWidth=".7" PadViaLength=".3" SmdWidth="2" SmdLength="1" TraceLength="1" TJuncLength="1"/>
        </Pad>
      </Pads></Component>
    </Components>)xml");
    const auto net_name = source.find("<Name>Signal</Name>");
    source.insert(net_name, "<TeardropParams Trace=\"2\" TraceLength=\"80\"/>");
    ConversionReport report;
    const auto design = read(source, Diagnostics{&report});
    const auto board = design.root().child("Board"), components = board.child("Components"), layers = board.child("Layers");
    const auto top = components.child("Component").child("Pattern").child("Pads");
    const auto bottom = components.child("Component", 1).child("Pattern").child("Pads");
    const auto first = top.child("Pad"), implicit = top.child("Pad", 1), reflected = bottom.child("Pad");
    const auto hidden = first.child("HideLayer").child("Item"), blind = first.child("BlindLayer").child("Item");
    const auto thermals = first.child("CustomSpokes"), thermal = thermals.child("CustomSpoke");
    auto inner = layers.child("Layer", 1);
    require(hidden.target("Layer") == inner && blind.target("Layer") == layers.child("Layer", 2)
        && thermal.target("Layer") == inner && thermal.integer("Spoke") == 2 && near(thermal.number("Width"), .2286)
        && !thermals.child("CustomSpoke", 1).target("Layer"), "placed pad selectors bind by the saved copper keys");
    require(first.integer("DisableTopMask") == 3 && first.integer("DisableBottomMask") == 2 && first.integer("DisableTopPaste") == 3
        && first.number("PadMask_Percent") == 35. && near(first.number("PadMask_SegmentGap"), .3048)
        && first.number("PadMask_SegmentSide") == 3.
        && first.number("CustomSwell_New") == -1000. && first.number("CustomShrink_New") == -1000.
        && !first.child_count("PadMask_TopSegments") && implicit.child("PadMask_TopSegments").child_count("pt") == 1
        && !first.boolean("Standard") && !implicit.boolean("Standard") && !reflected.boolean("Standard")
        && std::ranges::any_of(report.notices, [](const auto& n) { return n.rule == "pad-default-status" && n.severity == Severity::info; }),
        "partial mask overrides keep unrelated settings and normalize contradictory inheritance");
    const auto segment = reflected.child("PadMask_BotSegments").child("pt");
    require(near(reflected.number("CustomSwell_New"), .0381) && near(segment.number("X1"), -.5334) && near(segment.number("X2"), -.1524)
        && near(segment.number("Y1"), .0762) && near(segment.number("Y2"), -.2286), "bottom-side paste rectangles keep their reflected horizontal intervals");
    require(first.child("TeardropParams").number("PadViaWidth") == 42. && first.child("TeardropParams").number("SmdLength") == 12.5
        && board.child("Nets").child("Net").child("TeardropParams").number("TraceLength") == 80.,
        "pad and net teardrop percentages are independent of display units");
    require(!reflected.child_count("TeardropParams"), "an explicit XML default can use the implicit settings");

    inner.move_to(layers, "Layer", 2);
    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board");
    const auto saved = reopened.child("Components").child("Component").child("Pattern").child("Pads").child("Pad");
    require(saved.child("HideLayer").child("Item").target("Layer") == reopened.child("Layers").child("Layer", 2)
        && saved.child("CustomSpokes").child("CustomSpoke").target("Layer") == reopened.child("Layers").child("Layer", 2)
        && saved.integer("DisableTopMask") == 3 && saved.child("TeardropParams").integer("PadVia") == 2,
        "DIP preserves pad settings and projects their current copper layer positions");
    const auto disabled_parameters_survive = [](const Record& placed) {
        const auto params = placed.child("Pattern").child("Pads").child("Pad", 1).child("TeardropParams");
        return params.integer("PadVia") == 0 && params.integer("Smd") == 0 && params.integer("Trace") == 0
            && params.number("PadViaWidth") == 17. && params.number("SmdLength") == 9.
            && params.number("TraceLength") == 6.;
    };
    require(disabled_parameters_survive(reopened.child("Components").child("Component")),
        "DIP retains authored parameters even while teardrops are disabled");
    const auto resolved_paste = [](const Record& board) {
        const auto pattern = board.child("Components").child("Component").child("Pattern");
        const auto pads = pattern.child("Pads");
        return !pads.child("Pad").child_count("PadMask_TopSegments")
            && pads.child("Pad", 1).child("PadMask_TopSegments").child_count("pt") == 1;
    };
    require(resolved_paste(reopened), "DIP preserves the difference between cleared and inherited geometry");
    const auto asc = pcb::write_asc(design);
    require(asc.find(u"(PadMask_TopSegments") != std::u16string::npos
        && resolved_paste(pcb::read_asc(asc).root().child("Board")), "ASC retains the resolved paste segment geometry");

    auto independently_placed = reflected;
    independently_placed.update({{"DisableTopPaste", std::int64_t{0}}, {"DisableBottomPaste", std::int64_t{3}}});
    independently_placed.child("PadMask_TopSegments").erase();
    const auto cached_pad = [](const Record& board) {
        return board.child("CacheLib").child("Slots").child("Slot").child("Definition")
            .child("Pattern").child("Pads").child("Pad");
    };
    const auto cached_segment = cached_pad(board).child("PadMask_TopSegments").child("pt");
    for (const auto revision : {54, 58, 60, 62}) {
        const auto saved_board = read(pcb::write_dipxml(design, {.version = revision})).root().child("Board");
        const auto cached = cached_pad(saved_board);
        const auto placed = saved_board.child("Components").child("Component", 1).child("Pattern").child("Pads").child("Pad");
        const auto cached_rectangle = cached.child("PadMask_TopSegments").child("pt");
        const auto placed_rectangle = placed.child("PadMask_BotSegments").child("pt");
        require(cached.integer("DisableTopPaste") == 3 && cached.integer("DisableBottomPaste") == 2
            && placed.integer("DisableTopPaste") == 0 && placed.integer("DisableBottomPaste") == 3
            && near(cached_rectangle.number("X1"), cached_segment.number("X1"))
            && near(cached_rectangle.number("X2"), cached_segment.number("X2"))
            && near(placed_rectangle.number("X1"), segment.number("X1"))
            && near(placed_rectangle.number("X2"), segment.number("X2")),
            "XML preserves independent paste settings and rectangles for the cache and bottom-side placement");
        require(disabled_parameters_survive(saved_board.child("Components").child("Component")),
            "XML retains authored parameters even while teardrops are disabled");
        require(resolved_paste(saved_board), "the cleared pad does not regain a segment from the cached style");
    }
    require(cached_pad(board).integer("DisableTopPaste") == 3 && segment.valid(), "XML projection leaves both owners editable");

    source.replace(source.find("<Item>91</Item>"), std::string_view("<Item>91</Item>").size(), "<Item>999</Item>");
    try {
        (void)read(source);
        throw std::runtime_error("unavailable pad layer was accepted");
    } catch (const xml::Error&) {}
}

void static_via_output_with_independent_pad_data() {
    const auto document = read(change("<Components/>", R"xml(<Components>
      <Component Id="100" Type="Via" ViaStyle="17" RefDes="Via1" X="21" Y="-12"><Pads>
        <Pad Id="501" NetId="7" SignalDelay="3"><MaskPaste TopMask="Open"/></Pad>
      </Pads></Component>
    </Components>)xml"));
    auto component = document.root().child("Board").child("Components").child("Component");
    auto pad = component.child("Pattern").child("Pads").child("Pad");
    pad.update({{"Name", u"1"}, {"StringNumber", u""}});
    ConversionReport generated_report;
    const auto generated = pcb::write_dipxml(document, {.diagnostics = {&generated_report}});
    require(generated.find("PatternStyle=") == generated.npos
        && std::ranges::none_of(generated_report.notices, [](const auto& item) { return item.rule == "xml-via-pad-data"; }),
        "equivalent generated via terminal label uses the implicit XML representation");
    require(generated.find("<RefDesMarking>") == generated.npos && generated.find("<NameMarking>") == generated.npos
        && component.integer("RefDes_SilkShow") == 2, "implicit via omits its reconstructed default markings without changing the source");
    require(generated.find("<TopSegments") == generated.npos && generated.find("<BotSegments") == generated.npos,
        "via mask settings do not need empty segment elements");
    pad.set("Name", u"");
    const auto implicit = pcb::write_dipxml(document);
    const auto implicit_reopen = read(implicit);
    const auto implicit_pad = implicit_reopen.root().child("Board").child("Components").child("Component")
        .child("Pattern").child("Pads").child("Pad");
    require(implicit.find("PatternStyle=") == implicit.npos && implicit_pad.text("Name").empty()
        && implicit_pad.text("StringNumber") == u"1" && pad.text("StringNumber").empty(),
        "blank legacy pad labels use the implicit XML via without editing the model");
    component.set("RefDes_SilkAngle", .125);
    const auto authored = pcb::write_dipxml(document);
    const auto authored_via = read(authored).root().child("Board").child("Components").child("Component");
    require(authored.find("<RefDesMarking>") != authored.npos && authored.find("<NameMarking>") == authored.npos
        && authored_via.number("RefDes_SilkAngle") == .125 && authored_via.integer("RefDes_SilkShow") == 2,
        "an independently supplied hidden via marking still round trips");
    auto pattern = component.child("Pattern");
    const auto original_drill = pattern.number("PadHole");
    const auto original_drill_height = pattern.number("PadHoleH");
    pattern.update({{"Name", u"Named via footprint"}, {"PadHole", .5}, {"PadHoleH", .5}});
    const auto styled = pcb::write_dipxml(document);
    const auto styled_reopen = read(styled);
    auto styled_via = styled_reopen.root().child("Board").child("Components").child("Component");
    require(styled.find("PatternStyle=") != styled.npos && styled.find("<Number>1</Number>") != styled.npos,
        "an explicit via template declares the generated pad number");
    require(near(styled_via.child("Pattern").number("PadHole"), .5), "an explicit via template keeps its own drill");
    require(styled.find("<RefDesMarking>") != styled.npos && styled.find("<NameMarking>") == styled.npos
        && styled_via.number("RefDes_SilkAngle") == .125 && styled_via.integer("Name_SilkShow") == 2,
        "an explicit via template also reconstructs default markings and retains authored offsets");
    require(pcb::write_dipxml(styled_reopen).find("<Number>1</Number>") != styled.npos
        && pad.text("StringNumber").empty(), "an explicit via template uses the generated number from its first save");
    pattern.update({{"Name", u""}, {"PadHole", original_drill}, {"PadHoleH", original_drill_height}});
    pad.update({{"Name", u"Local via label"}, {"StringNumber", u"1"}});
    ConversionReport report;
    const auto text = pcb::write_dipxml(document, {.diagnostics = {&report}});
    require(text.find("PatternStyle=") == text.npos
        && text.find("<Note>Local via label</Note>") != text.npos && pad.text("Name") == u"Local via label"
        && std::ranges::none_of(report.notices, [](const auto& item) {
            return item.rule == "xml-via-pad-data" && item.severity == Severity::warning;
        }), "current DIPXML stores a via pad note on the placement");
    const auto board = read(text).root().child("Board");
    const auto via = board.child("Components").child("Component");
    const auto saved = via.child("Pattern").child("Pads").child("Pad");
    require(saved.text("Name") == u"Local via label" && saved.target("Net") == board.child("Nets").child("Net")
        && via.target("Via") == board.child("ViaStyles").child("ViaStyle", 1)
        && near(saved.number("PadWidth_New"), pad.number("PadWidth_New"))
        && saved.number("SignalDelay") == 3. && saved.integer("DisableTopMask") == 1,
        "via reload preserves current style, net and placed pad settings");
}

void static_via_placements() {
    std::string templates(library);
    templates.insert(templates.find("</Patterns>"), R"xml(<Pattern PatternStyle="V" Type="Free" Mounting="SMD" LockTypeChange="Y">
        <Name>Via template</Name><DefPad Style="S"/><Pads><Pad Id="15" Style="S" X="10" Y="-20"><Number>CUSTOM</Number></Pad></Pads>
      </Pattern>)xml");
    auto source = change("<Board>", templates + "<Board>");
    source.replace(source.find("<Components/>"), std::string_view("<Components/>").size(), R"xml(<Components>
      <Component Id="100" Type="Via" ViaStyle="17" RefDes="Via1" X="21" Y="-12"><Pads>
        <Pad Id="501" NetId="7" SignalDelay="3"><MaskPaste TopMask="Open"/><BlindLay><Item>30</Item></BlindLay></Pad>
      </Pads></Component>
      <Component Id="101" Type="Via" PatternStyle="V" ViaStyle="62" RefDes="Via2" X="42" Y="-12"><Pads>
        <Pad Id="502"/>
      </Pads></Component>
      <Component Id="102" Type="Via" PatternStyle="P" ViaStyle="62" RefDes="Via3" X="62" Y="-12"><Pads><Pad/></Pads></Component>
      <Component Id="103" Type="Via" PatternStyle="V" RefDes="Via4" X="82" Y="-12"><Pads><Pad/></Pads></Component>
    </Components>)xml");
    const auto design = read(source);
    const auto board = design.root().child("Board"), slots = board.child("Components"), via_styles = board.child("ViaStyles");
    auto blind = slots.child("Component"), blind_style = via_styles.child("ViaStyle", 1);
    const auto through = slots.child("Component", 1), through_style = via_styles.child("ViaStyle");
    const auto blind_body = blind.child("Pattern"), through_body = through.child("Pattern");
    const auto compound = slots.child("Component", 2).child("Pattern"), independent = slots.child("Component", 3).child("Pattern");
    auto blind_pad = blind_body.child("Pads").child("Pad");
    const auto through_pad = through_body.child("Pads").child("Pad");
    auto layers = board.child("Layers");
    const auto top = layers.child("Layer"), inner = layers.child("Layer", 1), bottom = layers.child("Layer", 2);
    require(blind.target("Via") == blind_style && blind_body.integer("Mounting") == 0 && near(blind_body.number("Width"), 1.905)
        && near(blind_pad.number("PadWidth_New"), 1.905) && near(blind_pad.number("PadHole"), .762)
        && blind_pad.child("BlindLayer").child("Item").target("Layer") == bottom && blind_pad.number("SignalDelay") == 3.
        && blind_pad.integer("DisableTopMask") == 1 && blind_pad.target("Net") == board.child("Nets").child("Net"),
        "implicit via constructs the pad in the selected style and retains independent options");
    require(through.target("Via") == through_style && through_pad.text("StringNumber") == u"1" && through_pad.text("Name").empty()
        && !through_pad.has("Id") && through_pad.number("X") == 0. && through_pad.number("Y") == 0.
        && near(through_body.number("PadWidth"), 2.286) && near(through_pad.number("PadHole"), .9144)
        && through_body.integer("Mounting") == 1 && through_body.boolean("LockProperties"),
        "explicit styles retain physical template settings and use placement-owned via pad data");
    const auto compound_pad = compound.child("Pads").child("Pad");
    require(compound.integer("Type") == 0 && near(compound.number("Width"), .1524)
        && compound.child("Shapes").child("Shape").target("Pad") == compound_pad
        && std::holds_alternative<Null>(compound_pad.get("PadWidth_New")),
        "extra physical geometry changes kind and keeps placement pad and drawing relationships");
    const auto independent_pad = independent.child("Pads").child("Pad");
    require(std::holds_alternative<Null>(independent_pad.get("PadWidth_New")) && independent_pad.number("PadHole") == .5,
        "a via with no selected style retains independent initialization");

    blind_style.update({{"SpanFrom", inner}, {"SpanTo", bottom}});
    require(std::get<Tuple>(blind_pad.get("EffectiveBlindLayers")) == Tuple{top}, "copper exclusions follow edited span endpoints");
    auto edited_copy = design.clone();
    const auto copied_board = edited_copy.root().child("Board");
    const auto copied_pad = copied_board.child("Components").child("Component").child("Pattern").child("Pads").child("Pad");
    require(std::get<Tuple>(copied_pad.get("EffectiveBlindLayers")) == Tuple{copied_board.child("Layers").child("Layer")}
        && near(copied_pad.number("PadHole"), .762), "cloned via style and projected layers use copied identities");
    blind_style.update({{"SpanFrom", top}, {"SpanTo", inner}});

    blind_style.update({{"Size", 2.25}, {"HoleSize", .85}});
    require(blind_body.number("PadHeight") == 2.25 && blind_pad.number("PadHeight_New") == 2.25 && blind_pad.number("PadHoleH") == .85,
        "controlled dimensions follow style edits without individual size copies");
    try {
        blind_pad.set("PadWidth_New", 9.);
        throw std::runtime_error("independent edit to a controlled via size was accepted");
    } catch (const std::invalid_argument&) {}
    blind.set("Via", Null{});
    blind_style.set("Size", 2.75);
    require(blind_pad.number("PadWidth_New") == 2.25 && blind_body.number("Width") == 2.25,
        "detaching a style leaves the latest dimensions as independent data");
    blind.set("Via", through_style);
    require(near(blind_pad.number("PadWidth_New"), 2.286) && near(blind_body.number("Width"), 2.286), "retargeting follows the new style");
    require(std::get<Tuple>(blind_pad.get("EffectiveBlindLayers")).empty(), "a through style covers the entire copper stack");
    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board");
    const auto saved_component = reopened.child("Components").child("Component");
    const auto saved_pad = saved_component.child("Pattern").child("Pads").child("Pad");
    require(near(saved_pad.number("PadWidth_New"), 2.286) && saved_pad.child("BlindLayer").child_count("Item") == 0
        && saved_pad.target("Net") == reopened.child("Nets").child("Net") && saved_pad.number("SignalDelay") == 3.,
        "DIP output derives the current via span and reopens with pad identity and settings");
}

void static_via_legacy_pad_style_reuse() {
    const auto design = read(change("<Components/>", R"xml(<Components>
      <Component Id="100" Type="Via" ViaStyle="62" RefDes="Via1" X="21" Y="-12"><Pads>
        <Pad Id="501" NetId="7" SignalDelay="3"/>
      </Pads></Component>
    </Components>)xml"));
    const auto board = design.root().child("Board");
    const auto placed = board.child("Components").child("Component");
    auto pattern = placed.child("Pattern");
    auto pad = pattern.child("Pads").child("Pad");
    pattern.set("Name", u"Via body");
    pattern.set("PadHole", pad.number("PadHole"));
    pattern.set("PadHoleH", pad.number("PadHoleH"));
    pad.set("Standard", true);

    const auto uses_one_style = [](const std::string& data) {
        const auto style = data.find("<PadStyle ");
        return style != data.npos && data.find("<PadStyle ", style + 1) == data.npos;
    };
    for (const auto revision : {54, 58, 60, 62}) {
        ConversionReport report;
        const auto first = pcb::write_dipxml(design, {.version = revision, .diagnostics = {&report}});
        const auto reopened = read(first);
        const auto saved_board = reopened.root().child("Board");
        const auto saved = saved_board.child("Components").child("Component");
        const auto saved_pad = saved.child("Pattern").child("Pads").child("Pad");
        require(uses_one_style(first) && uses_one_style(pcb::write_dipxml(reopened, {.version = revision})),
            "equal via styles share a declaration through repeated DIPXML saves");
        const bool current = revision == 62;
        require(saved_pad.boolean("Standard") == current && pad.boolean("Standard")
            && std::ranges::any_of(report.notices, [](const auto& notice) {
                return notice.rule == "pad-style-inheritance";
            }) == !current, "via style sharing retains explicit inheritance and the older-format warning");
        require(near(saved_pad.number("PadHole"), pad.number("PadHole")) && near(saved_pad.number("PadWidth_New"), pad.number("PadWidth_New"))
            && saved.target("Via") == saved_board.child("ViaStyles").child("ViaStyle")
            && saved_pad.target("Net") == saved_board.child("Nets").child("Net") && saved_pad.number("SignalDelay") == 3.,
            "via style sharing keeps the drill, copper size, selected via and placed connectivity");
    }
}

void ordinary_legacy_pad_inheritance_notice() {
    auto design = pcb::new_document();
    auto components = design.root().child("Board").child("Components");
    for (const auto* refdes : {u"J1", u"J2"}) {
        const auto component = components.add("Component", pcb::new_component(u"Connector", refdes));
        auto footprint = component.child("Pattern");
        footprint.update({{"Name", u"Shared connector"}, {"PadWidth", 3.}, {"PadHeight", 3.}});
        auto pad = footprint.child("Pads").add("Pad", pcb::new_pad(u"1"));
        pad.update({{"PadWidth_New", 3.}, {"PadHeight_New", 3.}, {"Standard", component.ordinal() == 1}});
    }
    const auto first_pad = [](const Record& placements, std::size_t owner) {
        return placements.child("Component", owner).child("Pattern").child("Pads").child("Pad");
    };
    const auto independent = first_pad(components, 0);
    for (const auto version : {54, 58, 60, 62}) {
        const bool current = version == 62;
        ConversionReport report;
        const auto wire = pcb::write_dipxml(design, {.version = version, .diagnostics = {&report}});
        const auto reopened = read(wire);
        const auto placements = reopened.root().child("Board").child("Components");
        require(first_pad(placements, 0).boolean("Standard") == !current
            && first_pad(placements, 1).boolean("Standard") && !independent.boolean("Standard"),
            "legacy placement inference changes only the reopened choice");
        require(near(first_pad(placements, 0).number("PadWidth_New"), 3.)
            && near(first_pad(placements, 1).number("PadWidth_New"), 3.), "shared legacy geometry is unchanged");
        require(std::ranges::count_if(report.notices, [&](const auto& notice) {
            return notice.rule == "pad-style-inheritance" && notice.paths == std::vector{independent.path()}
                && notice.severity == Severity::warning;
        }) == (current ? 0 : 1), "legacy conversion warns at the actual pad losing its choice");
    }

    auto changed = independent;
    changed.set("PadWidth_New", 3.75);
    ConversionReport report;
    const auto wire = pcb::write_dipxml(design, {.version = 54, .diagnostics = {&report}});
    require(wire.find("<Pattern PatternStyle=\"PatType1\"") != wire.npos
        && std::ranges::none_of(report.notices, [](const auto& notice) { return notice.rule == "pad-style-inheritance"; }),
        "an individual geometry override requires its own style and does not lose its inheritance choice");
}

void xml_unset_pad_drills_keep_their_exact_value() {
    auto design = pcb::new_document();
    const auto placed = design.root().child("Board").child("Components").add("Component", pcb::new_component(u"Connector", u"J1"));
    auto pattern = placed.child("Pattern");
    pattern.set("SurfacePad", true);
    pattern.set("PadHole", -1.);
    pattern.set("PadHoleH", -1.);
    auto pads = pattern.child("Pads");
    auto unset = pads.add("Pad", pcb::new_pad(u"1"));
    auto explicit_drill = pads.add("Pad", pcb::new_pad(u"2", {}, 3., 0.));
    for (auto pad : {unset, explicit_drill}) {
        pad.set("Standard", false);
        pad.set("SurfacePad", true);
        pad.set("PadHole", -1.);
        pad.set("PadHoleH", -1.);
    }
    explicit_drill.set("PadHole", -.9999);
    explicit_drill.set("PadHoleH", .762);

    for (const auto version : {54, 62}) for (const auto units : {LengthUnit::mm, LengthUnit::mil, LengthUnit::inch}) {
        const LengthScale scale(units);
        const pcb::XmlOutputContext options{.version = version, .units = units};
        const auto first = read(pcb::write_dipxml(design, options));
        const auto second = read(pcb::write_dipxml(first, options));
        for (const auto* document : {&first, &second}) {
            const auto body = document->root().child("Board").child("Components").child("Component").child("Pattern");
            const auto rows = body.child("Pads").children("Pad");
            require(rows.size() == 2, "both placed pads survive the XML round trip");
            require(body.number("PadHole") == -1. && body.number("PadHoleH") == -1.
                && rows[0].number("PadHole") == -1. && rows[0].number("PadHoleH") == -1.,
                "default and individual unset drills survive XML display-unit conversion exactly");
            require(rows[1].number("PadHole") == scale.to_shared(scale.from_shared(-.9999))
                && rows[1].number("PadHoleH") == scale.to_shared(scale.from_shared(.762)),
                "a nearby explicit drill and a positive drill still use numeric conversion");
        }
    }
}

void implicit_teardrop_defaults() {
    auto design = pcb::new_document();
    const auto board = design.root().child("Board");
    auto nets = board.child("Nets");
    (void)nets.add("Net", pcb::new_net(u"Default"));
    auto other_net = nets.add("Net", pcb::new_net(u"Other"));
    (void)other_net.add("TeardropParams", {"TeardropParameters", {{"Trace", std::int64_t{1}}, {"TraceLength", 5.}}, {}});

    const auto component = board.child("Components").add("Component", pcb::new_component(u"Connector", u"J1"));
    auto pads = component.child("Pattern").child("Pads");
    (void)pads.add("Pad", pcb::new_pad(u"1"));
    auto other_pad = pads.add("Pad", pcb::new_pad(u"2", {}, 3., 0.));
    (void)other_pad.add("TeardropParams", {"TeardropParameters",
        {{"PadVia", std::int64_t{0}}, {"PadViaWidth", 1.5}, {"Trace", std::int64_t{1}}}, {}});
    const auto asc = pcb::write_asc(design);
    require(asc.find(u"(Teardrop_PadVia_Width 0.7") != std::u16string::npos
        && asc.find(u"(Teardrop_Trace_Length 1") != std::u16string::npos, "ASC materializes the implicit parameter values");
    const auto pad_table = asc.find(u"(Components");
    const auto net_table = asc.find(u"(Nets");
    require(pad_table < net_table && asc.find(u"(Teardrop_Trace 0)", pad_table) < net_table
        && asc.find(u"(Teardrop_Trace 1)", pad_table) < net_table
        && asc.find(u"(TearDrop_Trace 0)", net_table) != std::u16string::npos
        && asc.find(u"(TearDrop_Trace 1)", net_table) != std::u16string::npos,
        "ASC writes the editor's trace-mode spelling for each owner");

    auto old_asc = asc;
    old_asc.replace(asc.find(u"(TearDrop_Trace 1)", net_table), std::u16string_view(u"(TearDrop_Trace 1)").size(),
        u"(Teardrop_Trace 1)");
    const std::array reopened{pcb::read_dip(pcb::write_dip(design)), pcb::read_asc(asc),
        read(pcb::write_dipxml(design)), pcb::read_asc(old_asc)};
    for (const auto& model : reopened) {
        const auto saved_board = model.root().child("Board");
        const auto saved_nets = saved_board.child("Nets");
        const auto saved_pads = saved_board.child("Components").child("Component").child("Pattern").child("Pads");
        require(!saved_nets.child("Net").child_count("TeardropParams") && !saved_pads.child("Pad").child_count("TeardropParams"),
            "each format reopens default teardrop settings implicitly");
        const auto net_params = saved_nets.child("Net", 1).child("TeardropParams");
        const auto pad_params = saved_pads.child("Pad", 1).child("TeardropParams");
        require(net_params.integer("Trace") == 1 && net_params.number("TraceLength") == 5.
            && pad_params.integer("Trace") == 1 && pad_params.integer("PadVia") == 0
            && pad_params.number("PadViaWidth") == 1.5,
            "independently authored modes and preset values survive, including older library ASC");
    }
}

void standalone_object_conversion() {
    auto design = pcb::new_document();
    const auto board = design.root().child("Board");
    auto components = board.child("Components"), nets = board.child("Nets"), styles = board.child("ViaStyles");
    const auto net = nets.add("Net", pcb::new_net(u"Test"));
    const auto style = styles.add("ViaStyle", pcb::new_via_style(u"Default", 3., 1.));
    auto standalone_pad = components.add("Component", pcb::new_component(u"Test point", u"TP1"));
    standalone_pad.update({{"Via", style}, {"RefDes_SilkShow", std::int64_t{1}}});
    auto terminal = standalone_pad.child("Pattern").child("Pads").add("Pad", pcb::new_pad(u"1"));
    terminal.update({{"PadWidth_New", 2.}, {"PadHeight_New", 2.}, {"DirectNet", net}});

    auto mounting_hole = components.add("Component", pcb::new_component(u"Mounting hole", u"H1"));
    mounting_hole.update({{"X", 12.}, {"Y", 6.}, {"RefDes_SilkShow", std::int64_t{1}}});
    auto hole_pattern = mounting_hole.child("Pattern");
    hole_pattern.update({{"OriginX", 3.}, {"Width", 1.}, {"Height", 1.}});
    auto holes = hole_pattern.child("Holes");
    (void)holes.add("Hole", {"Hole", {{"Enabled", true}, {"Locked", false}, {"X", 0.}, {"Y", 0.},
        {"Diam", 2.}, {"HoleDiam", 1.}, {"Group", std::int64_t{-1}}}, {}});
    auto users = mounting_hole.child("UserFields");
    auto field = users.add("UserField", pcb::new_user_field(u"Finish", u"Bare"));
    field.set("AssyShow", std::int64_t{1});

    auto compound = components.add("Component", pcb::new_component(u"Two terminals", u"J1")).child("Pattern");
    compound.set("Type", std::int64_t{14});
    auto compound_pads = compound.child("Pads");
    (void)compound_pads.add("Pad", pcb::new_pad(u"1"));
    (void)compound_pads.add("Pad", pcb::new_pad(u"2", {}, 3., 0.));

    ConversionReport report;
    const auto binary = pcb::write_dip(design, {.diagnostics = Diagnostics{&report}});
    const auto ascii = pcb::write_asc(design, {.diagnostics = Diagnostics{&report}});
    const auto xml = pcb::write_dipxml(design, {.diagnostics = Diagnostics{&report}});
    const auto ascii_hole = ascii.find(u"(Component \"Mounting hole\" H1");
    const auto ascii_next = ascii.find(u"(Component \"Two terminals\" J1", ascii_hole);
    require(ascii_hole != ascii.npos && ascii_next != ascii.npos, "PCB ASC includes both placement records");
    const auto ascii_hole_record = std::u16string_view(ascii).substr(ascii_hole, ascii_next - ascii_hole);
    require(ascii_hole_record.find(u"(Width 2)") != ascii_hole_record.npos
        && ascii_hole_record.find(u"(Height 2)") != ascii_hole_record.npos
        && hole_pattern.number("Width") == 1. && hole_pattern.number("Height") == 1.,
        "PCB ASC writes the mounting hole outer extent without editing the saved dimensions in memory");
    require(xml.find("<Component Id=\"0\" Type=\"Pad\"") != std::string::npos
        && xml.find("<Component Id=\"1\" Type=\"MtHole\"") != std::string::npos,
        "DIPXML writes the projected standalone types before import.");
    const auto hole_start = xml.find("<Component Id=\"1\" Type=\"MtHole\"");
    const auto hole_tag = std::string_view(xml).substr(hole_start, xml.find('>', hole_start) - hole_start);
    const auto hole_record = std::string_view(xml).substr(hole_start, xml.find("</Component>", hole_start) - hole_start);
    require(hole_tag.find(" Angle=") == hole_tag.npos && hole_tag.find(" MarkingFontSize=") == hole_tag.npos
        && hole_record.find("<Pads") == hole_record.npos && hole_record.find("<LibPath") == hole_record.npos
        && hole_record.find("<DatasheetMarking") == hole_record.npos && hole_record.find("<RefDesMarking") != hole_record.npos
        && hole_record.find("<AddFields>") != hole_record.npos,
        "DIPXML omits mounting hole defaults while retaining authored marking and custom field data");
    require(std::ranges::count_if(report.notices, [](const auto& notice) {
        return notice.rule == "standalone-marking-visibility" && notice.severity == Severity::warning
            && notice.operation == Operation::export_;
    }) == 3, "Each destination reports the mounting hole's projected marking visibility.");
    require(standalone_pad.child("Pattern").integer("Type") == 0 && hole_pattern.integer("Type") == 0
        && hole_pattern.number("OriginX") == 3. && field.integer("AssyShow") == 1 && terminal.target("Net") == net
        && compound.integer("Type") == 14, "Export leaves placement kinds, settings and links in the authored model.");
    const std::array reopens{pcb::read_dip(binary), pcb::read_asc(ascii), read(xml)};
    for (const auto& reopened : reopens) {
        const auto saved = reopened.root().child("Board");
        const auto placements = saved.child("Components");
        const auto test = placements.child("Component"), mount = placements.child("Component", 1);
        const auto test_pattern = test.child("Pattern"), mount_pattern = mount.child("Pattern");
        require(test_pattern.integer("Type") == 14 && test.integer("RefDes_SilkShow") == 1
            && test.target("Via") == saved.child("ViaStyles").child("ViaStyle"),
            "A standalone pad retains its marking visibility and independent via style.");
        const auto pad = test_pattern.child("Pads").child("Pad");
        require(pad.target("Net") == saved.child("Nets").child("Net") && near(pad.number("PadWidth_New"), 2.),
            "Physical classification preserves pad placement links and size.");
        require(mount_pattern.integer("Type") == 15 && near(mount_pattern.number("OriginX"), 0.)
            && near(mount.number("X"), 12.) && near(mount.number("Y"), 6.)
            && near(mount_pattern.number("Width"), 2.) && near(mount_pattern.number("Height"), 2.)
            && near(mount_pattern.child("Holes").child("Hole").number("Diam"), 2.)
            && near(mount_pattern.child("Holes").child("Hole").number("HoleDiam"), 1.)
            && mount.integer("RefDes_SilkShow") == 2 && mount.child("UserFields").child("UserField").integer("AssyShow") == 2,
            "A lone mounting hole keeps its physical geometry and initializes standalone marking choices.");
        require(placements.child("Component", 2).child("Pattern").integer("Type") == 0,
            "Two physical terminals release an incompatible standalone pad kind.");
        reopened.validate();
    }

    mounting_hole.update({{"BottomSide", true}, {"Angle", .25}, {"Locked", true}, {"MarkingFontSize", 7.},
                          {"Manufacturer", u"Example"}, {"LibPath", u"holes.lib"}});
    for (const int version : {54, 58, 60, 62}) {
        const auto output = pcb::write_dipxml(design, {.version = version});
        const auto saved = read(output).root().child("Board").child("Components").child("Component", 1);
        require(saved.boolean("BottomSide") && saved.boolean("Locked") && near(saved.number("Angle"), .25)
            && saved.number("MarkingFontSize") == 7. && saved.text("Manufacturer") == u"Example"
            && saved.text("LibPath") == u"holes.lib", "authored mounting hole attributes survive their XML projection");
    }
}

void net_members_and_teardrops() {
    auto input = change("<Board>", std::string(library) + "<Board>");
    input.replace(input.find("<Pads/><Traces/>"), std::string_view("<Pads/><Traces/>").size(), R"xml(<Pads>
        <Item Comp="100" Pad="501"/><Item Comp="61" Pad="17"/>
      </Pads><Traces/><Teardrops><Teardrop Id="981" Lay="8" DrawX="2" DrawY="-3">
        <Points><Point Id="77" X="10" Y="-11"/><Point Id="77" X="12" Y="-11"/><Point X="11" Y="-14"/></Points>
      </Teardrop></Teardrops>)xml");
    input.erase(input.find("<Components/>"), std::string_view("<Components/>").size());
    input.insert(input.find("</Nets>") + std::string_view("</Nets>").size(), R"xml(<Components>
      <Component Id="61" PatternStyle="P" RefDes="J1"><Pads><Pad Id="17" NetId="7"/><Pad Id="41" NetId="7"/></Pads></Component>
      <Component Id="100" Type="Via" ViaStyle="17" RefDes="Via1"><Pads><Pad Id="501" NetId="7"/></Pads></Component>
    </Components>)xml");
    const auto design = read(input);
    const auto board = design.root().child("Board"), components = board.child("Components");
    const auto ordinary_pads = components.child("Component").child("Pattern").child("Pads");
    const auto first = ordinary_pads.child("Pad"), second = ordinary_pads.child("Pad", 1);
    const auto via = components.child("Component", 1).child("Pattern").child("Pads").child("Pad");
    const auto net = board.child("Nets").child("Net"), layer = board.child("Layers").child("Layer", 1);
    const auto members = net.child("Pads");
    require(members.child_count("Item") == 2 && members.child("Item").target("Pad") == via
        && members.child("Item", 1).target("Pad") == first, "explicit net membership uses saved placement and pad keys in authored order");
    require(first.target("Net") == net && !first.target("DirectNet") && via.target("Net") == net && !via.target("DirectNet")
        && second.target("DirectNet") == net, "listed and unlisted pads keep a single net relationship each");
    const auto polygon = net.child("Teardrops").child("Teardrop"), vertices = polygon.child("Points");
    require(polygon.integer("Id") == 0 && polygon.target("Layer") == layer && near(polygon.number("DrawX"), .1524)
        && near(polygon.number("DrawY"), .2286) && vertices.child_count("pt") == 3
        && near(vertices.child("pt", 2).number("Y"), 1.0668), "teardrop geometry uses current layer identities and ordered display-unit coordinates");
    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board");
    const auto rebuilt_net = reopened.child("Nets").child("Net");
    require(rebuilt_net.child("Pads").child("Item").target("Pad") == reopened.child("Components").child("Component", 1)
            .child("Pattern").child("Pads").child("Pad")
        && rebuilt_net.child("Teardrops").child("Teardrop").target("Layer") == reopened.child("Layers").child("Layer", 1),
        "DIP regenerates selectors from imported net members and polygon targets");

    for (const auto& [from, to] : {std::pair<std::string_view, std::string_view>{"Comp=\"100\" Pad=\"501\"", "Comp=\"100\" Pad=\"999\""},
            {"<Item Comp=\"61\" Pad=\"17\"/>", "<Item Comp=\"100\" Pad=\"501\"/>"},
            {"<Pad Id=\"17\" NetId=\"7\"/>", "<Pad Id=\"17\"/>"}, {"Id=\"981\" Lay=\"8\"", "Id=\"981\" Lay=\"9\""},
            {"</Teardrop></Teardrops>", "</Teardrop><Teardrop Id=\"981\" Lay=\"8\" DrawX=\"0\" DrawY=\"0\"/></Teardrops>"}}) {
        auto invalid = input;
        invalid.replace(invalid.find(from), from.size(), to);
        try {
            (void)read(invalid);
            throw std::runtime_error("invalid electrical identity was accepted");
        } catch (const xml::Error&) {}
    }
}

void net_link_ids_on_output() {
    auto design = pcb::new_document();
    auto nets = design.root().child("Board").child("Nets");
    const auto implicit = nets.add("Net", pcb::new_net(u"Implicitly unlinked"));
    auto explicit_unlinked = nets.add("Net", pcb::new_net(u"Explicitly unlinked"));
    explicit_unlinked.set("HiddenId", std::int64_t{-1});
    auto zero = nets.add("Net", pcb::new_net(u"Zero"));
    zero.set("HiddenId", std::int64_t{0});
    auto linked = nets.add("Net", pcb::new_net(u"Linked"));
    linked.set("HiddenId", std::int64_t{73});
    require(!implicit.has("HiddenId"), "an authored net has no link key before export");

    for (const auto version : pcb::xml_write_versions()) {
        const auto output = pcb::write_dipxml(design, {.version = version});
        const auto saved = read(output).root().child("Board").child("Nets");
        if (version == 54) {
            for (const auto& net : saved.children("Net"))
                require(!net.has("HiddenId"), "the initial DIPXML profile omits net link keys");
        } else {
            require(saved.child("Net", 0).integer("HiddenId") == -1 && saved.child("Net", 1).integer("HiddenId") == -1,
                "DIPXML writes the unlinked sentinel for both absent and explicit keys");
            require(saved.child("Net", 2).integer("HiddenId") == 0 && saved.child("Net", 3).integer("HiddenId") == 73,
                "DIPXML preserves zero and other authored link keys");
        }
    }
    require(!implicit.has("HiddenId"), "export does not assign a key in the authoring model");
}

void ordinary_traces() {
    auto input = change("<Components/>", R"xml(<Components>
        <Component Id="100" Type="Via" ViaStyle="17"><Pads><Pad Id="501" NetId="7"/></Pads></Component>
    </Components>)xml");
    input.replace(input.find("<Pads/><Traces/>"), std::string_view("<Pads/><Traces/>").size(), R"xml(<Pads><Item Comp="100" Pad="501"/></Pads>
      <Traces>
        <Trace Id="91" Connected1="Pad" Object1="100" SubObject1="501" Connected2="Trace" Object2="7" SubObject2="13" Point2="1" Group="9">
          <Points><Point Id="9" X="40" Y="50" Lay="30" Width="4" PhaseFwd="2" PhaseBack="-1312335.958" Selected="Y"/>
            <Point X="45" Y="60" Lay="8" ViaStyle="17" Arc="Y" ShieldGroup="2" MeanderAngle=".25"/></Points>
          <ConnectedTeardrops><Item>22</Item><Item>981</Item><Item>933</Item><Item>-1</Item></ConnectedTeardrops>
        </Trace>
        <Trace Id="13" Connected2="Trace" Object2="7" SubObject2="82" Point2="0">
          <Points><Point Id="77" X="20" Y="40" Lay="30"/><Point Id="77" X="45" Y="60" Lay="30"/></Points>
        </Trace>
        <Trace Id="82"><Points><Point X="45" Y="60"/></Points></Trace>
        <Trace Id="88"><Points><Point X="0" Y="0"/><Point X=".001" Y="0"/></Points>
          <ConnectedTeardrops><Item>981</Item></ConnectedTeardrops>
        </Trace>
      </Traces><Teardrops>
        <Teardrop Id="22" Lay="30" DrawX="0" DrawY="0"><Points><Point X="1" Y="1"/><Point X="1" Y="2"/><Point X="2" Y="2"/></Points></Teardrop>
        <Teardrop Id="981" Lay="8" DrawX="0" DrawY="0"><Points><Point X="0" Y="0"/><Point X="0" Y="1"/><Point X="1" Y="1"/></Points></Teardrop>
      </Teardrops>)xml");
    ConversionReport report;
    const auto design = read(input, Diagnostics{&report});
    const auto board = design.root().child("Board"), net = board.child("Nets").child("Net"), traces = net.child("Traces");
    require(traces.child_count("Trace") == 2, "XML cleanup retains the two usable ordinary routes");
    const auto first = traces.child("Trace"), second = traces.child("Trace", 1), geometry = first.child("Points");
    const auto first_point = geometry.child("Point"), corner = geometry.child("Point", 1);
    const auto pad = board.child("Components").child("Component").child("Pattern").child("Pads").child("Pad");
    require(first.target("Target1") == pad
        && first.target("Target2") == second.child("Points").child("Point", 1) && !second.target("Target2"),
        "ordinary endpoints follow placement keys and ordered trace points through cleanup");
    require(first.target("Group") == board.child("Groups").child("Group")
        && first_point.target("Layer") == board.child("Layers").child("Layer"), "ordinary trace group and copper layer are identities");
    require(near(first_point.number("X"), 3.048) && near(first_point.number("Y"), -3.81)
        && near(first_point.number("Width"), .3048) && near(first_point.number("PhaseFwd"), .1524)
        && std::holds_alternative<Null>(first_point.get("PhaseBack", Null{})) && first_point.boolean("Selected")
        && corner.boolean("Arc") && corner.integer("ShieldGroup") == 2 && corner.number("MeanderAngle") == .25
        && corner.target("Via") == board.child("ViaStyles").child("ViaStyle", 1),
        "route geometry, display units, phase absence and via style reach current records");
    const auto polygons = net.child("Teardrops"), links = first.child("ConnectedTeardrops");
    require(polygons.child_count("Teardrop") == 1 && links.child_count("Item") == 1
        && links.child("Item").target("Teardrop") == polygons.child("Teardrop")
        && std::ranges::any_of(report.notices, [](const auto& note) { return note.rule == "unusable-trace-normalization"; }),
        "discarded stubs remove their teardrops and retained paths keep surviving polygon targets");

    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board").child("Nets").child("Net");
    const auto reopened_traces = reopened.child("Traces");
    require(reopened_traces.child_count("Trace") == 2, "DIP retains the two usable ordinary routes");
    require(reopened_traces.child("Trace").target("Target2") == reopened_traces.child("Trace", 1).child("Points").child("Point", 1)
        && reopened_traces.child("Trace").child("ConnectedTeardrops").child("Item").target("Teardrop")
            == reopened.child("Teardrops").child("Teardrop"), "DIP regenerates ordinary route selectors");

    auto repaired = input;
    repaired.replace(repaired.find("Object1=\"100\""), std::string_view("Object1=\"100\"").size(), "Object1=\"999\"");
    ConversionReport repair_report;
    const auto repaired_net = read(repaired, Diagnostics{&repair_report}).root().child("Board").child("Nets").child("Net");
    require(!repaired_net.child("Traces").child("Trace").target("Target1") && repaired_net.child("Pads").child_count("Item") == 0
        && std::ranges::any_of(repair_report.notices, [](const auto& note) { return note.rule == "missing-component-route-target"; }),
        "a missing component frees its endpoint and rebuilds the affected net member list");
    for (const auto& [from, to] : {std::pair<std::string_view, std::string_view>{"SubObject1=\"501\"", "SubObject1=\"11\""},
            {"Point2=\"1\"", "Point2=\"77\""}, {"Id=\"13\" Connected2", "Id=\"91\" Connected2"}}) {
        auto invalid = input;
        invalid.replace(invalid.find(from), from.size(), to);
        try {
            (void)read(invalid);
            throw std::runtime_error("invalid route selector was accepted");
        } catch (const xml::Error&) {}
    }
    auto legacy = input;
    legacy.replace(legacy.find("5.3.5.1"), std::string_view("5.3.5.1").size(), "5.3.4.9");
    const auto old_point = read(legacy).root().child("Board").child("Nets").child("Net").child("Traces").child("Trace")
        .child("Points").child("Point");
    require(old_point.number("PhaseFwd") == 2. && near(old_point.number("Width"), .3048), "legacy phase uses shared length units");
}

constexpr std::string_view differential_placements = R"xml(<Components>
      <Component Id="100" Type="Via" ViaStyle="17" X="1"><Pads><Pad Id="501" NetId="7"/></Pads></Component>
      <Component Id="101" Type="Via" ViaStyle="17" X="3"><Pads><Pad Id="502" NetId="9007199254740993"/></Pads></Component>
    </Components>)xml";
constexpr std::string_view differential_nets = R"xml(<Pads><Item Comp="100" Pad="501"/></Pads>
      <Traces>
        <Trace Id="91" Connected1="Pad" Object1="100" SubObject1="501" Connected2="Separate Trace" SubObject2="77" Point2="0">
          <Points><Point X="1" Y="0" Lay="30" PairPoint="0" PairSubPoint="0"/>
            <Point X="2" Y="0" Lay="30" PairNecked="N" MeanderAngle="0.125"/>
            <Point X="5" Y="0" Lay="30" PairNecked="Y" Meander="2"/></Points>
        </Trace>
        <Trace Id="13" PairSeparateTrace="777"><Points><Point X="5" Y="0" Lay="30"/><Point X="7" Y="1" Lay="30"/></Points></Trace>
      </Traces>)xml";
constexpr std::string_view differential_geometry = R"xml(<DifferentialPairs>
      <DifferentialPair Id="100" PosNet="7" NegNet="9007199254740993" NetClass="79" RouteMode="Full Reroute" AutoPadPoints="N">
        <Name>Data</Name><PadPoints><PadPoint Id="42" PosComp="100" PosPad="501" NegComp="101" NegPad="502"/></PadPoints>
        <Segments><Segment PosTrace="91" StartPoint="0" EndPoint="0">
          <CenterPoints><CenterPoint Id="8" X="4" Y="3" Lay="30" ViaStyle="17" Type="Unpaired" Necked="Y"
              PosTrace_StartPoint="0" PosTrace_EndPoint="1" PosShieldGroup="31">
            <PosPoints><PosPoint Id="5" X="4" Y="3" Lay="30" ViaStyle="17" Necked="Y" Meander="2" Arc="Y" ShieldGroup="27"/>
              <PosPoint X="6" Y="3" Lay="30"/></PosPoints>
            <NegPoints><NegPoint X="4" Y="2" Lay="8"/></NegPoints>
          </CenterPoint><CenterPoint X="5" Y="3" Lay="30" Type="Connection"/></CenterPoints>
        </Segment></Segments>
        <PosSeparateTraces><PosTrace Id="77" Connected1="Segment" Object1="0" SubObject1="0" Point1="0"
            Connected2="Pad" Object2="100" SubObject2="501" TraceId="13">
          <Points><Point X="5" Y="0" Lay="30" Width="4" Necked="Y"/><Point X="8" Y="2" Lay="30"/></Points>
        </PosTrace></PosSeparateTraces>
        <NegSeparateTraces><NegTrace Id="88" Connected1="Segment" Object1="0" SubObject1="0" Point1="0"
            Connected2="Pad" Object2="101" SubObject2="502">
          <Points><Point X="6" Y="0" Lay="8"/><Point X="8" Y="-2" Lay="8"/></Points>
        </NegTrace></NegSeparateTraces>
      </DifferentialPair>
      <DifferentialPair Id="101" Enabled="N" PosNet="7" NegNet="9007199254740993"/>
    </DifferentialPairs><RemovedDifferentialPairs>
      <RemovedDifferentialPair Id="200" Enabled="N" PosNet="7" NegNet="9007199254740993" NetClass="79"><Name>Archived</Name>
        <Segments><Segment PosTrace="91"><CenterPoints><CenterPoint X="2" Y="3" PosTrace_StartPoint="1"/></CenterPoints></Segment></Segments>
      </RemovedDifferentialPair>
    </RemovedDifferentialPairs>)xml";

std::string differential_input() {
    auto input = change("<Components/>", differential_placements);
    input.replace(input.find("<Pads/><Traces/>"), std::string_view("<Pads/><Traces/>").size(), differential_nets);
    input.insert(input.find("</Board>"), differential_geometry);
    return input;
}

void differential_routes() {
    auto input = differential_input();
    input.insert(input.find("</Board>"), R"xml(<DesignErrors>
      <DesignError ObjectType1="DiffPair" Object1="0" SubObject1="0" Point1="0"
        ObjectType2="DiffPair" Object2="0" SubObject2="0" Point2="99"/>
    </DesignErrors>)xml");
    const auto design = read(input);
    const auto board = design.root().child("Board"), nets = board.child("Nets"), pairs = board.child("DifferentialPairs");
    require(pairs.child_count("DifferentialPair") == 1, "disabled live pairs are discarded");
    const auto pair = pairs.child("DifferentialPair"), segment = pair.child("Segments").child("Segment");
    const auto net = nets.child("Net"), routes = net.child("Traces"), ordinary = routes.child("Trace"), peer = routes.child("Trace", 1);
    const auto center = segment.child("CenterPoints").child("CenterPoint"), member = pair.child("PadPoints").child("PadPoint");
    const auto side = center.child("PosPoints").child("PosPoint"), neg_side = center.child("NegPoints").child("NegPoint");
    const auto pos_trace = pair.child("PosSeparateTraces").child("PosTrace"), neg_trace = pair.child("NegSeparateTraces").child("NegTrace");
    const auto separate_point = pos_trace.child("Points").child("Point"), ordinary_point = ordinary.child("Points").child("Point");
    require(pair.target("PosNet") == net && pair.target("NegNet") == nets.child("Net", 1)
        && pair.integer("RouteMode") == 2 && segment.target("Start") == member && segment.target("PosTrace") == ordinary
        && member.target("PosPad") == ordinary.target("Target1") && member.target("NegPad") == neg_trace.target("Target2"),
        "pair nets, segment and paired-pad owners share live routing identities");
    require(center.target("PosStartPoint") == ordinary_point && ordinary_point.target("PairTarget") == side
        && center.integer("Type") == 3 && side.boolean("Necked") && side.integer("Meander") == 2
        && side.target("Via") == board.child("ViaStyles").child("ViaStyle", 1), "center ranges and ordinary point membership bind to the chosen side");
    require(pos_trace.target("Target1") == side && neg_trace.target("Target1") == neg_side && pos_trace.target("NetTrace") == peer
        && ordinary.target("Target2") == separate_point && separate_point.boolean("PairNecked")
        && near(separate_point.number("Width"), .3048) && std::holds_alternative<Null>(separate_point.get("PhaseFwd", Null{})),
        "separate endpoints, authoritative peer and modern width are retained");
    const auto archived = board.child("RemovedDifferentialPairs").child("RemovedDifferentialPair");
    require(!archived.boolean("Enabled") && archived.child("Segments").child("Segment").target("PosTrace") == ordinary,
        "archived pair geometry binds without claiming live route memberships");
    const auto check = board.child("DesignErrors").child("DesignError");
    require(check.target("Target1") == center && check.target("TargetScope2") == segment && check.integer("Point2") == 99,
        "saved checks use the active pair's ordered center points and preserve their unavailable scope");

    const auto check_trace_flags = [](const Record& saved_board) {
        const auto points = saved_board.child("Nets").child("Net").child("Traces").child("Trace").child("Points");
        const auto first = points.child("Point"), second = points.child("Point", 1), third = points.child("Point", 2);
        require(!first.boolean("PairNecked") && first.integer("Meander") == 0 && first.number("MeanderAngle") == 0.
            && !second.boolean("PairNecked") && second.integer("Meander") == 0 && second.number("MeanderAngle") == .125
            && third.boolean("PairNecked") && third.integer("Meander") == 2 && third.number("MeanderAngle") == 0.,
            "route defaults and independent nonzero flags survive import");
    };
    check_trace_flags(board);
    const auto saved_xml = pcb::write_dipxml(design);
    require(saved_xml.find("</Nets>") < saved_xml.find("<DifferentialPairs>"),
        "PCB XML writes nets before the differential pairs that reference them");
    require(saved_xml.find(" PairNecked=\"N\"") == std::string::npos
        && saved_xml.find(" PairNecked=\"Y\"") != std::string::npos
        && saved_xml.find(" MeanderAngle=\"0.125\"") != std::string::npos
        && saved_xml.find(" Meander=\"0\" MeanderAngle=\"0\" Necked=\"N\"") != std::string::npos,
        "ordinary XML omits default routing flags and separate XML writes them");
    check_trace_flags(read(saved_xml).root().child("Board"));

    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board");
    check_trace_flags(reopened);
    const auto saved_pair = reopened.child("DifferentialPairs").child("DifferentialPair");
    require(saved_pair.child("Segments").child("Segment").target("PosTrace") == reopened.child("Nets").child("Net").child("Traces").child("Trace"),
        "DIP regenerates differential trace selectors from the common model");

    auto automatic = input;
    const auto pad_row = std::string_view(R"xml(<PadPoint Id="42" PosComp="100" PosPad="501" NegComp="101" NegPad="502"/>)xml");
    automatic.erase(automatic.find(pad_row), pad_row.size());
    automatic.replace(automatic.find("AutoPadPoints=\"N\""), std::string_view("AutoPadPoints=\"N\"").size(), "AutoPadPoints=\"Y\"");
    const auto inferred = read(automatic).root().child("Board").child("DifferentialPairs").child("DifferentialPair");
    require(inferred.child("PadPoints").child_count("PadPoint") == 1
        && inferred.child("Segments").child("Segment").target("Start") == inferred.child("PadPoints").child("PadPoint"),
        "missing automatic members are inferred with the selected class and preserve segment endpoints");

    auto unavailable = input;
    const auto end = std::string_view("PosTrace_EndPoint=\"1\"");
    unavailable.replace(unavailable.find(end), end.size(), "PosTrace_EndPoint=\"91\"");
    ConversionReport report;
    const auto unresolved = read(unavailable, Diagnostics{&report}).root().child("Board").child("DifferentialPairs")
        .child("DifferentialPair").child("Segments").child("Segment").child("CenterPoints").child("CenterPoint");
    require(unresolved.integer("UnresolvedPosEndPointIndex") == 91
        && std::ranges::any_of(report.notices, [](const auto& note) { return note.rule == "unresolved-pair-range"; }),
        "out-of-range center selectors retain their editable intended value and report a warning");

    auto invalid = input;
    const auto peer_key = std::string_view("TraceId=\"13\"");
    invalid.replace(invalid.find(peer_key), peer_key.size(), "TraceId=\"999\"");
    try {
        (void)read(invalid);
        throw std::runtime_error("unavailable differential peer was accepted");
    } catch (const xml::Error&) {}

    auto legacy = input;
    legacy.replace(legacy.find("5.3.5.1"), std::string_view("5.3.5.1").size(), "5.3.4.9");
    const auto old_point = read(legacy).root().child("Board").child("DifferentialPairs").child("DifferentialPair")
        .child("PosSeparateTraces").child("PosTrace").child("Points").child("Point");
    require(old_point.number("Width") == 4., "older separate widths already use shared length units");
}

void differential_route_output() {
    auto input = differential_input();
    const auto end_range = std::string_view("PosTrace_EndPoint=\"1\"");
    input.replace(input.find(end_range), end_range.size(), "PosTrace_EndPoint=\"91\"");
    const auto design = read(input);
    const auto board = design.root().child("Board"), nets = board.child("Nets"), components = board.child("Components");
    const auto positive_routes = nets.child("Net").child("Traces");
    const auto ordinary = positive_routes.child("Trace");
    auto peer = positive_routes.child("Trace", 1), negative = components.child("Component", 1);
    peer.move_to(positive_routes, "Trace", 0);
    negative.move_to(components, "Component", 0);
    const auto pair = board.child("DifferentialPairs").child("DifferentialPair");
    auto segment = pair.child("Segments").child("Segment");
    const auto centers = segment.child("CenterPoints"), unpaired = centers.child("CenterPoint");
    auto connection = centers.child("CenterPoint", 1);
    connection.move_to(centers, "CenterPoint", 0);
    segment.set("End", connection);
    const auto sides = unpaired.child("PosPoints");
    auto other = sides.child("PosPoint", 1);
    other.move_to(sides, "PosPoint", 0);
    const auto points = ordinary.child("Points");
    points.child("Point", 1).set("PairTarget", connection);
    points.child("Point", 2).set("PairTarget", connection);
    const auto separate = pair.child("PosSeparateTraces").child("PosTrace").child("Points").child("Point");
    auto with_phase = separate;
    with_phase.set("PhaseFwd", 19.);

    for (const auto revision : {54, 58, 60, 62}) {
        const auto check = [&](const Document& loaded) {
            const auto saved = loaded.root().child("Board");
            const auto layout = saved.child("Components");
            const auto saved_pair = saved.child("DifferentialPairs").child("DifferentialPair");
            const auto saved_segment = saved_pair.child("Segments").child("Segment");
            const auto saved_centers = saved_segment.child("CenterPoints");
            const auto range = saved_centers.child("CenterPoint", 1);
            const auto side = range.child("PosPoints").child("PosPoint", 1);
            const auto members = saved_pair.child("PadPoints").child("PadPoint");
            const auto routes = saved.child("Nets").child("Net").child("Traces");
            const auto saved_ordinary = routes.child("Trace", 1), saved_points = saved_ordinary.child("Points");
            const auto pos = saved_pair.child("PosSeparateTraces").child("PosTrace");
            const auto neg = saved_pair.child("NegSeparateTraces").child("NegTrace");
            const auto pos_point = pos.child("Points").child("Point");
            require(members.target("PosPad") == layout.child("Component", 1).child("Pattern").child("Pads").child("Pad")
                && neg.target("Target2") == members.target("NegPad") && saved_segment.target("Start") == members
                && saved_segment.target("End") == saved_centers.child("CenterPoint"), "pair ends follow the current pads and centers");
            require(saved_segment.target("PosTrace") == saved_ordinary && pos.target("NetTrace") == routes.child("Trace")
                && pos.target("Target1") == side && saved_ordinary.target("Target2") == pos_point,
                "differential routes use the correct endpoint scopes and peer keys");
            require(range.target("PosStartPoint") == saved_points.child("Point") && range.integer("UnresolvedPosEndPointIndex") == 91
                && saved_points.child("Point").target("PairTarget") == side
                && saved_points.child("Point", 1).target("PairTarget") == saved_centers.child("CenterPoint")
                && saved_points.child("Point", 2).target("PairTarget") == saved_centers.child("CenterPoint"),
                "ordinary trace memberships and unresolved range facts survive output");
            require(near(pos_point.number("Width"), separate.number("Width")) && pos_point.boolean("PairNecked")
                && std::holds_alternative<Null>(pos_point.get("PhaseFwd", Null{}))
                && side.get("ShieldGroup", std::int64_t{-1}) == Value{std::int64_t{revision == 54 ? -1 : 27}},
                "separate width, necking, phase and shielding use the destination profile");
            const auto archived = saved.child("RemovedDifferentialPairs").child("RemovedDifferentialPair");
            require(!archived.boolean("Enabled") && archived.child("Segments").child("Segment").target("PosTrace") == saved_ordinary,
                "archived differential routes retain their own state and trace references");
        };
        ConversionReport report;
        const auto xml = pcb::write_dipxml(design, {.version = revision, .diagnostics = Diagnostics{&report}});
        require(xml.find("PairPoint=\"0\" PairSubPoint=\"1\"") != std::string::npos
            && xml.find("PairPoint=\"0\" PairSubPoint=\"2\"") != std::string::npos, "connection members regenerate consecutive numbers");
        for (const auto rule : {"unresolved-pair-range", "separate-phase-calculation"})
            require(std::ranges::any_of(report.notices, [&](const auto& item) { return item.rule == rule; }),
                "differential route adaptation is reported");
        const auto loaded = read(xml);
        check(loaded);
        check(read(pcb::write_dipxml(loaded, {.version = revision})));
    }
    require(with_phase.number("PhaseFwd") == 19. && unpaired.integer("PosShieldGroup") == 31,
        "export preserves phase and shield settings in the source model");
}

void length_rules_and_ratlines() {
    auto input = change("<Components/>", R"xml(<Components>
      <Component Id="100" Type="Via" ViaStyle="17"><Pads><Pad Id="501" NetId="7"/></Pads></Component>
      <Component Id="101" Type="Via" ViaStyle="17"><Pads><Pad Id="502" NetId="9007199254740993"/></Pads></Component>
    </Components>)xml");
    const auto active_class = std::string_view("<NetClass Id=\"79\" Type=\"Differential Pair\"");
    input.insert(input.find(active_class) + active_class.size(), " CheckLength=\"Y\" LengthDelta=\"3\" FixedLength=\"25\"");
    input.insert(input.find("</Board>"), R"xml(<Ratlines>
      <Ratline Id="71" X1="2" Y1="-3" X2="5" Y2="-7" Comp1="100" Pad1="501" Comp2="101" Pad2="0" Hidden="Y"/>
      <Ratline Id="71" Comp1="100" Pad1="501" Comp2="101" Pad2="502"/>
      <Ratline Id="88" Comp1="999" Pad1="501"/>
      <Ratline Id="89" Comp1="100" Pad1="501" Enabled="N"/>
    </Ratlines><MainLengthRule Type="By NetClass" NetClass="79" FixedLength="13" Delta="2" AnyError="N">
      <Name>Working</Name><Rules><Rule NetId="7" Comp1="100" Pad1="501" Comp2="101" Pad2="0" Length="20" Error="Y"/></Rules>
    </MainLengthRule><LengthRules>
      <LengthRule Type="By NetClass" NetClass="79"><Rules><Rule NetId="7" Comp1="100" Pad1="501" Comp2="-1" Pad2="-1" Length="5"/></Rules></LengthRule>
      <LengthRule Type="By User" NetClass="999"><Name>Manual</Name><Rules>
        <Rule NetId="7" Comp1="999" Pad1="501" Comp2="-1" Pad2="-1" Length="11"/>
        <Rule NetId="7" Comp1="100" Pad1="501" Comp2="-1" Pad2="-1" Length="12"/>
        <Rule NetId="-1" Comp1="123" Pad1="0" Comp2="-1" Pad2="-1"/>
      </Rules></LengthRule>
      <LengthRule Type="By NetClass" NetClass="58"><Rules/></LengthRule>
      <LengthRule Type="By NetClass" NetClass="79" FixedLength="999" AnyError="Y"><Name>Discarded snapshot limits</Name><Rules>
        <Rule NetId="9007199254740993" Comp1="101" Pad1="502" Comp2="-1" Pad2="-1" Length="22"/>
        <Rule NetId="7" Comp1="100" Pad1="501" Comp2="-1" Pad2="-1" Length="30"/>
      </Rules></LengthRule>
    </LengthRules>)xml");
    ConversionReport report;
    auto design = read(input, Diagnostics{&report});
    const auto board = design.root().child("Board"), components = board.child("Components"), classes = board.child("NetClasses");
    const auto active = classes.child("NetClass", 1), net = board.child("Nets").child("Net"), main = board.child("MainLengthRule");
    auto component = components.child("Component");
    const auto first = component.child("Pattern").child("Pads").child("Pad");
    const auto second = components.child("Component", 1).child("Pattern").child("Pads").child("Pad");
    const auto guides = board.child("Ratlines");
    require(guides.child_count("Ratline") == 2, "inactive and stale guides compact on import");
    const auto anchored = guides.child("Ratline"), two_ends = guides.child("Ratline", 1);
    require(anchored.target("Pad1") == first && !anchored.target("Pad2") && anchored.boolean("Hidden")
        && near(anchored.number("X1"), .1524) && near(anchored.number("Y2"), .5334)
        && two_ends.target("Pad1") == first && two_ends.target("Pad2") == second,
        "supplied guides keep their geometry and optional live pad anchors");
    require(main.target("Class") == active && near(main.number("FixedLength"), .9906) && main.boolean("AnyError")
        && main.child("Rules").child("Rule").target("Net") == net, "working rules own independent limits and derive their error flag");
    const auto rules = board.child("LengthRules"), user = rules.child("LengthRule"), rows = user.child("Rules");
    require(rules.child_count("LengthRule") == 1 && user.text("Name") == u"Manual" && !user.target("Class")
        && near(user.number("Delta"), 7.62) && rows.child_count("Rule") == 2 && rows.child("Rule").target("Pad1") == first
        && !rows.child("Rule", 1).target("Net"), "user rules retain valid ordered results and keep defaults independent of display units");
    const auto results = active.child("LengthResults"), class_rows = results.child("Rules");
    require(!classes.child("NetClass").child_count("LengthResults") && class_rows.child_count("Rule") == 1
        && near(active.number("FixedLength"), 1.905) && near(active.number("LengthDelta"), .2286)
        && near(class_rows.child("Rule").number("Length"), 2.286) && !results.boolean("AnyError"),
        "latest class results follow class ownership, with limits sourced from the class");
    for (const auto rule : {"stale-ratlines", "stale-length-connections", "obsolete-class-length-results", "stale-class-length-connections"})
        require(std::ranges::any_of(report.notices, [&](const auto& note) { return note.rule == rule; }), "known import cleanup is reported");

    component.move_to(components, "Component", 1);
    require(anchored.target("Pad1") == first && rows.child("Rule").target("Pad1") == first,
        "reordering placements does not reattach supplied guides or policy results");
    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board");
    const auto saved_first = reopened.child("Components").child("Component", 1).child("Pattern").child("Pads").child("Pad");
    require(reopened.child("Ratlines").child("Ratline").target("Pad1") == saved_first
        && reopened.child("LengthRules").child("LengthRule").child("Rules").child("Rule").target("Pad1") == saved_first,
        "DIP regenerates selectors after a native placement edit");

    auto invalid = input;
    const auto entry = std::string_view("NetId=\"7\" Comp1=\"100\" Pad1=\"501\" Comp2=\"101\" Pad2=\"0\" Length=\"20\"");
    invalid.replace(invalid.find(entry), entry.size(), "NetId=\"7\" Comp1=\"100\" Pad1=\"501\" Comp2=\"101\" Pad2=\"502\" Length=\"20\"");
    try {
        (void)read(invalid);
        throw std::runtime_error("contradictory saved length pad was accepted");
    } catch (const xml::Error&) {}
}

void design_check_results() {
    std::string footprint(library);
    footprint.insert(footprint.find("<Dimensions>"), R"xml(<Holes>
      <Hole Id="742" X="12" Y="10" Diam="4" HoleDiam="3"/><Hole Id="11" X="-6" Y="8" Diam="5" HoleDiam="4"/>
    </Holes>)xml");
    auto input = change("<Board>", footprint + "<Board>");
    const auto replace = [&](std::string_view old, std::string_view current) { input.replace(input.find(old), old.size(), current); };
    replace("<Components/>", R"xml(<Components>
      <Component Id="61" PatternStyle="P" RefDes="J1"><Pads><Pad Id="17" NetId="7"/></Pads></Component>
      <Component Id="62" PatternStyle="P" RefDes="J2" X="25"/>
    </Components>)xml");
    replace("<Pads/><Traces/>", R"xml(<Pads><Item Comp="61" Pad="17"/></Pads><Traces>
      <Trace Id="91" Connected1="Pad" Object1="61" SubObject1="17">
        <Points><Point X="1" Y="2" Lay="30"/><Point X="3" Y="4" Lay="8"/></Points>
      </Trace><Trace Id="505"><Points><Point X="1" Y="2"/><Point X="1.001" Y="2"/></Points>
        <ConnectedTeardrops><Item>301</Item></ConnectedTeardrops></Trace>
    </Traces><Teardrops>
      <Teardrop Id="22" Lay="8" DrawX="1" DrawY="2"><Points><Point X="1" Y="2"/><Point X="2" Y="3"/></Points></Teardrop>
      <Teardrop Id="301" Lay="8" DrawX="0" DrawY="0"><Points/></Teardrop>
    </Teardrops>)xml");
    input.insert(input.find("</Board>"), R"xml(<LengthRules><LengthRule><Rules>
      <Rule NetId="7" Comp1="61" Pad1="999" Comp2="-1" Pad2="-1"/>
      <Rule NetId="7" Comp1="61" Pad1="17" Comp2="-1" Pad2="-1" Length="20"/>
    </Rules></LengthRule></LengthRules><DesignErrors>
      <DesignError Id="500" X="4" Y="-5" Value="2" Rule="3" Type="11" RuleType="ClassToClass" RuleLay="8"
          ObjectNetClass1="79" ObjectNetClass2="58" ObjectType1="Pad" Object1="61" SubObject1="17" Point1="95"
          ObjectType2="MtHole" Object2="62" SubObject2="11"><Lays><Item>Y</Item><Item>N</Item><Item>Y</Item><Item>Y</Item></Lays></DesignError>
      <DesignError Id="500" ObjectType1="Trace" Object1="7" SubObject1="91" Point1="1"
          ObjectType2="LengthMatch" Object2="0" SubObject2="1"/>
      <DesignError ObjectType1="Teardrop" Object1="7" SubObject1="22" ObjectType2="Teardrop" Object2="7" SubObject2="301"/>
      <DesignError ObjectType1="Shape" Object1="23" Point1="30" ObjectType2="CopperPour" Object2="37"/>
      <DesignError ObjectType1="Trace" Object1="7" SubObject1="91" Point1="14" ObjectType2="BoardOutline" Point2="1"/>
      <DesignError ObjectType1="216" Object1="2" SubObject1="1" ObjectType2="PanelHole" Object2="3"/>
      <DesignError Enabled="N"/>
    </DesignErrors>)xml");
    ConversionReport report;
    auto design = read(input, Diagnostics{&report});
    auto board = design.root().child("Board");
    auto places = board.child("Components"), second = places.child("Component", 1);
    const auto pad = places.child("Component").child("Pattern").child("Pads").child("Pad");
    const auto hole = second.child("Pattern").child("Holes").child("Hole", 1);
    const auto checks = board.child("DesignErrors"), first = checks.child("DesignError");
    const auto layers = board.child("Layers"), classes = board.child("NetClasses"), mask = first.child("Layers");
    require(checks.child_count("DesignError") == 6, "inactive check snapshots are discarded");
    require(first.target("Target1") == pad, "saved check resolves its placement pad key");
    require(first.target("Target2") == hole, "saved check resolves its owner's template hole key");
    require(first.integer("Point1") == -1, "a whole-object pad check consumes its incidental point selector");
    require(first.integer("Type") == 11 && first.integer("RuleType") == 5, "saved check retains its exact kind and rule source");
    require(first.target("RuleLayer") == layers.child("Layer", 1) && first.target("NetClass1") == classes.child("NetClass", 1)
        && first.target("NetClass2") == classes.child("NetClass") && near(first.number("X"), .3048)
        && near(first.number("Y"), .381) && near(first.number("Value"), .1524) && near(first.number("Rule"), .2286)
        && mask.child_count("Layer") == 3 && mask.child("Layer", 1).target("Layer") == layers.child("Layer", 2)
        && mask.child("Layer", 2).integer("UnresolvedIndex") == 3, "measurements and layer masks retain live and unavailable selections");
    const auto net = board.child("Nets").child("Net"), trace = net.child("Traces").child("Trace");
    const auto length = board.child("LengthRules").child("LengthRule").child("Rules").child("Rule");
    const auto routed = checks.child("DesignError", 1), polygons = checks.child("DesignError", 2);
    require(routed.target("Target1") == trace.child("Points").child("Point", 1) && routed.target("Target2") == length,
        "checks bind trace and length descriptors before saved ordinals are compacted");
    require(polygons.target("Target1") == net.child("Teardrops").child("Teardrop") && !polygons.target("Target2"),
        "a removed trace's teardrop selector clears without touching retained polygons");
    const auto graphics = checks.child("DesignError", 3), unavailable = checks.child("DesignError", 4), generated = checks.child("DesignError", 5);
    require(graphics.target("Target1") == board.child("Shapes").child("Shape") && graphics.target("Target2") == board.child("CopperPours").child("CopperPour")
        && unavailable.target("TargetScope1") == trace && unavailable.integer("Point1") == 14
        && unavailable.target("Target2") == board.child("Points").child("pt", 1)
        && generated.integer("ObjectType1") == 25 && std::holds_alternative<UnresolvedReference>(generated.get("Target2")),
        "unavailable scoped and calculated targets retain editable selectors");
    for (const auto rule : {"stale-design-error-targets", "unused-design-error-point", "unresolved-design-error-targets",
            "paused-design-error-targets", "generated-panel-hole-targets"})
        require(std::ranges::any_of(report.notices, [&](const auto& note) { return note.rule == rule; }), "known design-check outcomes are reported");

    second.move_to(places, "Component", 0);
    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board");
    const auto moved_hole = reopened.child("Components").child("Component").child("Pattern").child("Holes").child("Hole", 1);
    require(first.target("Target2") == hole && reopened.child("DesignErrors").child("DesignError").target("Target2") == moved_hole,
        "DIP serializes check targets by current identity after a native edit");

    for (const auto revision : {54, 58, 60, 62}) {
        const auto save = [&](const Document& current, ConversionReport* output = nullptr) {
            return read(pcb::write_dipxml(current, {.version = revision, .units = LengthUnit::inch,
                .diagnostics = Diagnostics{output}}));
        };
        const auto check = [&](const Document& loaded) {
            const auto board = loaded.root().child("Board");
            const auto results = board.child("DesignErrors"), first = results.child("DesignError");
            const auto components = board.child("Components"), layers = board.child("Layers"), classes = board.child("NetClasses");
            require(results.child_count("DesignError") == 6 && first.integer("Type") == 11 && first.integer("RuleType") == 5
                && near(first.number("X"), .3048) && near(first.number("Y"), .381)
                && near(first.number("Value"), .1524) && near(first.number("Rule"), .2286),
                "DIPXML retains the exact check kind and saved measurements under a unit change");
            require(first.target("Target1") == components.child("Component", 1).child("Pattern").child("Pads").child("Pad")
                && first.target("Target2") == components.child("Component").child("Pattern").child("Holes").child("Hole", 1)
                && first.target("RuleLayer") == layers.child("Layer", 1) && first.target("NetClass1") == classes.child("NetClass", 1)
                && first.target("NetClass2") == classes.child("NetClass")
                && first.child("Layers").child("Layer", 2).integer("UnresolvedIndex") == 3,
                "DIPXML uses the current physical keys, named qualifications and repairable layer mask");
            const auto trace = board.child("Nets").child("Net").child("Traces").child("Trace");
            require(results.child("DesignError", 1).target("Target1") == trace.child("Points").child("Point", 1)
                && results.child("DesignError", 1).target("Target2") == board.child("LengthRules").child("LengthRule").child("Rules").child("Rule")
                && results.child("DesignError", 4).target("TargetScope1") == trace && results.child("DesignError", 4).integer("Point1") == 14
                && results.child("DesignError", 5).integer("ObjectType1") == 25
                && std::holds_alternative<UnresolvedReference>(results.child("DesignError", 5).get("Target2")),
                "DIPXML retains route and length target identities, unavailable point scope and calculated-target selectors");
        };
        ConversionReport output;
        const auto loaded = save(design, &output);
        check(loaded);
        check(save(loaded));
        for (const auto rule : {"unresolved-design-error-layer", "unresolved-design-error-targets", "paused-design-error-targets",
                "generated-panel-hole-targets"})
            require(std::ranges::any_of(output.notices, [&](const auto& note) { return note.rule == rule; }), "check export reports unavailable selections");
    }
    require(first.target("Target2") == hole && first.number("Value") == .1524, "check export leaves the current measurement and attachment unchanged");

    replace("RuleLay=\"8\"", "RuleLay=\"999\"");
    try {
        (void)read(input);
        throw std::runtime_error("unavailable named rule layer was accepted");
    } catch (const xml::Error&) {}
}

void board_dimensions() {
    std::string footprint(library);
    footprint.insert(footprint.find("<Shape Id=\"9\""), R"xml(<Shape Id="3" Type="None"/>)xml");
    footprint.insert(footprint.find("<Dimensions>"), R"xml(<Holes><Hole Id="501" X="4" Y="8" Diam="3" HoleDiam="2"/></Holes>)xml");
    auto input = change("<Board>", footprint + "<Board>");
    const auto replace = [&](std::string_view old, std::string_view current) { input.replace(input.find(old), old.size(), current); };
    replace("<Components/>", R"xml(<Components><Component Id="61" PatternStyle="P" RefDes="J1"/>
      <Component Id="62" PatternStyle="P" RefDes="J2" X="25"/></Components>)xml");
    replace("<Pads/><Traces/>", R"xml(<Pads/><Traces><Trace Id="91"><Points>
      <Point X="1" Y="2" Lay="30"/><Point X="3" Y="4" Lay="8"/><Point X="8" Y="4" Lay="8"/>
    </Points></Trace></Traces>)xml");
    input.insert(input.find("</Shapes>", input.find("<Board>")), R"xml(<Shape Id="66" Type="Polyline"><Points>
      <Item X="1" Y="2"/><Item X="5" Y="6"/>
    </Points></Shape>)xml");
    input.insert(input.find("</Board>"), R"xml(<Dimensions>
      <Dimension Id="90" Type="Pointer" Group="9" Layer="Non-Signal" NonSignal="47" FontSize="4" FontSizeFloat="4.75"
          Selected="Y" Locked="Y" PanelExclude="Y"
          FontMono="Y" FontWidth="2" ArrowSize="8" X1="2" Y1="3" YD="6" PointerMode="Comment" TextWidth="99" TextHeight="20"
          Connected1="Pattern Shape" Object1="62" SubObject1="9" Point1="1"
          Connected2="Pattern Hole" Object2="62" SubObject2="501" Point2="4"><PointerText>Placement</PointerText></Dimension>
      <Dimension Id="90" Type="Radius" NonSignal="47" Connected1="Net" Object1="7" SubObject1="91" Point1="1"
          Connected2="Board Outline" Point2="1"/>
      <Dimension NonSignal="47" Connected1="Pad" Object1="61" SubObject1="17" Point1="8" Connected2="Origin" Object2="62"/>
      <Dimension NonSignal="47" Connected1="Shape" Object1="23" Point1="2" Connected2="Plane" Object2="37" Point2="2"/>
      <Dimension Layer="Non-Signal" NonSignal="88" Connected1="Shape" Object1="66" Point1="4"
          Connected2="Panel" Object2="6" SubObject2="7" Point2="8"/>
      <Dimension NonSignal="88" X1="9" Connected1="Pad" Object1="0" SubObject1="17" Connected2="42" Object2="8"/>
      <Dimension Type="Radius" Connected1="Net" Object1="7" SubObject1="91" Point1="0"/>
      <Dimension Enabled="N" Group="1234"/>
    </Dimensions>)xml");
    ConversionReport report;
    auto design = read(input, Diagnostics{&report});
    auto board = design.root().child("Board"), components = board.child("Components");
    auto placements = components.children("Component");
    const auto body = placements[1].child("Pattern"), drawing = body.child("Shapes").child("Shape");
    const auto hole = body.child("Holes").child("Hole"), custom = board.child("NonSignals").child("NonSignal");
    const auto dims = board.child("Dimensions").children("Dimension");
    require(dims.size() == 6, "inactive and invalid radius dimensions are discarded");
    const auto first = dims.front(), interior = dims[1], physical = dims[2], graphics = dims[3], scoped = dims[4], detached = dims[5];
    require(first.target("Attachment1") == drawing.child("Points_New").child("pt", 1)
        && first.target("Attachment2") == hole && first.integer("Point2") == 4,
        "board dimensions resolve footprint drawing and hole IDs after template compaction");
    require(first.target("Group") == board.child("Groups").child("Group") && first.target("NonSignalLayer") == custom
        && near(first.number("ArrowSize"), .6096) && near(first.number("FontWidth"), .1524) && first.number("FontSize") == 4.75
        && first.boolean("FontMono") && near(first.number("Y1"), -.2286) && near(first.number("YD"), -.4572)
        && std::get<std::u16string>(first.get("PointerText")) == u"Placement", "dimension retains current unit, style and group properties");
    const auto path = board.child("Nets").child("Net").child("Traces").child("Trace").child("Points");
    require(interior.target("Attachment1") == path.child("Point", 1) && interior.target("Attachment2") == board.child("Points").child("pt", 1),
        "radius dimensions can attach to an interior route point and to the outline");
    require(physical.target("Attachment1") == placements[0].child("Pattern").child("Pads").child("Pad")
        && physical.integer("Point1") == 8 && physical.target("Attachment2") == placements[1]
        && physical.number("ArrowSize") == 3. && physical.number("FontWidth") == -2., "fixed anchors and schematic-independent defaults");
    require(graphics.target("Attachment1") == board.child("Shapes").child("Shape")
        && graphics.target("Attachment2") == board.child("CopperPours").child("CopperPour").child("Points").child("pt", 2),
        "board drawing anchors and pour vertices are distinct targets");
    require(scoped.target("AttachmentContainer1") == board.child("Shapes").child("Shape", 3) && scoped.integer("Point1") == 4
        && scoped.integer("Connected2") == 8 && scoped.integer("Object2") == 6 && scoped.integer("SubObject2") == 7
        && scoped.integer("Point2") == 8 && scoped.target("NonSignalLayer") == custom, "unavailable drawing vertex and panel anchor remain editable");
    require(detached.integer("Connected1") == -1 && near(detached.number("X1"), .6858) && detached.integer("Connected2") == 42
        && std::holds_alternative<UnresolvedReference>(detached.get("NonSignalLayer")), "detaching a stale endpoint keeps its geometry");
    for (const auto rule : {"dimension-attachment-normalization", "unresolved-dimension-attachment", "non-signal-layer-normalization",
            "unresolved-non-signal-layer"})
        require(std::ranges::any_of(report.notices, [&](const auto& note) { return note.rule == rule; }), "dimension projection outcomes are reported");

    placements[1].move_to(components, "Component", 0);
    auto vertices = drawing.child("Points_New");
    auto vertex = vertices.child("pt", 1);
    vertex.move_to(vertices, "pt", 0);
    require(first.target("Attachment1") == vertex && first.integer("Object1") == 0 && first.integer("Point1") == 0,
        "moving the attachment's component and vertex keeps its identity");
    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board");
    const auto restored = reopened.child("Dimensions").child("Dimension");
    const auto moved = reopened.child("Components").child("Component").child("Pattern");
    require(restored.target("Attachment1") == moved.child("Shapes").child("Shape").child("Points_New").child("pt")
        && restored.target("Attachment2") == moved.child("Holes").child("Hole"), "DIP projects edited dimension attachments");

    try {
        (void)pcb::write_dipxml(design);
        throw std::runtime_error("unmapped board dimension selector was accepted");
    } catch (const ReferenceError&) {}
    auto unsupported = detached;
    unsupported.set("Attachment2", Null{});
    for (const auto revision : {54, 58, 60, 62}) {
        const auto save = [&](const Document& current, ConversionReport* report = nullptr) {
            const auto payload = pcb::write_dipxml(current, {.version = revision, .units = LengthUnit::inch,
                .diagnostics = Diagnostics{report}});
            const std::string wire(payload.begin(), payload.end());
            const auto attributes = [&](std::string_view start) {
                const auto position = wire.find(start);
                require(position != std::string::npos, "DIPXML dimension record is present");
                return wire.substr(position, wire.find('>', position) - position);
            };
            const auto ordinary = attributes("<Dimension Id=\"1\"");
            for (const auto attribute : {" Enabled=", " Selected=", " Locked=", " PanelExclude=", " Group=", " PointerMode="})
                require(ordinary.find(attribute) == std::string::npos, "DIPXML omits ordinary dimension defaults");
            const auto authored = attributes("<Dimension Id=\"0\"");
            for (const auto attribute : {" Selected=\"Y\"", " Locked=\"Y\"", " PanelExclude=\"Y\"", " Group=\"0\"", " PointerMode=\"Comment\""})
                require(authored.find(attribute) != std::string::npos, "DIPXML writes authored dimension flags and selectors");
            return read(payload);
        };
        const auto check = [&](const Document& loaded) {
            const auto current = loaded.root().child("Board"), placements = current.child("Components");
            const auto pattern = placements.child("Component").child("Pattern");
            const auto saved = current.child("Dimensions").children("Dimension");
            require(saved.size() == 6 && saved[0].target("Attachment1") == pattern.child("Shapes").child("Shape").child("Points_New").child("pt")
                && saved[0].target("Attachment2") == pattern.child("Holes").child("Hole")
                && saved[0].target("NonSignalLayer") == current.child("NonSignals").child("NonSignal"),
                "DIPXML projects the edited footprint selectors through the emitted physical keys");
            require(saved[1].target("Attachment1") == current.child("Nets").child("Net").child("Traces").child("Trace").child("Points").child("Point", 1)
                && saved[1].target("Attachment2") == current.child("Points").child("pt", 1)
                && saved[2].target("Attachment1") == placements.child("Component", 1).child("Pattern").child("Pads").child("Pad")
                && saved[2].target("Attachment2") == placements.child("Component"), "DIPXML retains route, outline, pad and placement anchors");
            require(saved[3].target("Attachment2") == current.child("CopperPours").child("CopperPour").child("Points").child("pt", 2)
                && saved[4].target("AttachmentContainer1") == current.child("Shapes").child("Shape", 3)
                && saved[4].integer("Point1") == 4 && saved[4].integer("Connected2") == 8 && saved[4].integer("Point2") == 8
                && std::holds_alternative<UnresolvedReference>(saved[5].get("NonSignalLayer")),
                "DIPXML keeps scoped unavailable vertices, panel anchors and remembered custom layers");
            require(near(saved[0].number("Y1"), -.2286) && near(saved[0].number("ArrowSize"), .6096)
                && near(saved[0].number("FontWidth"), .1524) && saved[0].number("FontSize") == (revision == 62 ? 4.75 : 5.)
                && saved[0].boolean("FontMono") == (revision == 62) && saved[0].text("PointerText") == u"Placement",
                "dimension projection keeps authored geometry and version-supported font settings");
            require(saved[0].target("Group") == current.child("Groups").child("Group")
                && saved[0].boolean("Selected") && saved[0].boolean("Locked") && saved[0].boolean("PanelExclude")
                && saved[0].integer("PointerMode") == 1, "authored dimension flags and pointer mode survive reopening");
            require(saved[1].boolean("Enabled") && !saved[1].boolean("Selected") && !saved[1].boolean("Locked")
                && !saved[1].boolean("PanelExclude") && !saved[1].target("Group") && saved[1].integer("PointerMode") == 0,
                "omitted dimension fields reopen with their ordinary defaults");
        };
        ConversionReport exported;
        const auto loaded = save(design, &exported);
        check(loaded);
        check(save(loaded));
        for (const auto rule : {"unresolved-dimension-attachment", "unresolved-non-signal-layer"})
            require(std::ranges::any_of(exported.notices, [&](const auto& note) { return note.rule == rule; }),
                "DIPXML reports unavailable dimension selections");
    }
    require(first.number("FontSize") == 4.75 && first.target("Attachment1") == vertex && first.boolean("FontMono"),
        "DIPXML dimension export leaves the edited geometry and font unchanged");

    replace("Version=\"5.3.5.1\"", "Version=\"4.3.0.3\"");
    replace(" MinimumArea=\"4\"", "");
    replace("CheckCopperPours", "CheckCoperPours");
    const auto older = read(input).root().child("Board").child("Dimensions").child("Dimension");
    require(older.number("ArrowSize") == 8. && older.number("FontWidth") == 2., "4.3 uses shared arrow and stroke units");

    replace("TextWidth=\"99\" TextHeight=\"20\"\n", "TextWidth=\"bad\" TextHeight=\"20\"\n");
    try {
        (void)read(input);
        throw std::runtime_error("invalid dimension text extent was accepted");
    } catch (const xml::Error&) {}
}

constexpr std::string_view title_grid_control = R"xml(<TopRightBlock Width="1"/>
    <TopLeftBlock Width="8" Height="9">
      <Name>Revision box</Name><Cells><Item><Item FieldId="1001" BottomLine="Y"/></Item></Cells>
      <Fields><Field Id="87" TextShow="File"/><Field Id="1001" TextShow="Sheet" FontSize="5" FontSizeFloat="5.25"
          FontWidth="4" FontMono="Y" FontColor="123" X1="2" Y1="3"><TextLines><TextLine>Revision</TextLine><TextLine>   </TextLine></TextLines></Field></Fields>
      <ColumnWidths><Item>8</Item></ColumnWidths><RowHeights><Item>9</Item></RowHeights>
    </TopLeftBlock>)xml";

constexpr std::string_view documentation_placements = R"xml(<Components><Component Id="61" PatternStyle="P" RefDes="J1"/>
      <Component Id="62" PatternStyle="P" RefDes="J2" X="50"/></Components>)xml";
constexpr std::string_view documentation_tables = R"xml(<Tables>
      <Table Id="99" Layer="Non-Signal" NonSignal="47" Group="9" Orientation="270" X1="5" Y1="6" CellWidth="20"
          FontSize="3" FontSizeFloat="3.25" FontWidth="2" FontMono="Y" TextAlign="Center"><Name>Parts</Name>
        <AutoUpdate Type="BOM" Units="mm" RowType="Name and Value" AssemblyVariant="1" Header="Y" BomRowNumber="Y" PickOffY="3">
          <AssemblyName>Production</AssemblyName><Supplier>Example vendor</Supplier><Separator>.</Separator>
          <Columns><Column Type="2" Width="5" TextAlign="Right"><Name>Value</Name><Title>Rating</Title></Column></Columns>
        </AutoUpdate>
        <Cells><Cell><Cell FontSizeFloat="2.75" FontWidth="3" LineSpacing="1.2" FontVector="Y" FontMono="Y"
            X1="1" Y1="2"><TextLines><TextLine>Part one</TextLine><TextLine/><TextLine>Rating</TextLine><TextLine>   </TextLine></TextLines>
        </Cell></Cell><Cell><Cell/></Cell></Cells>
        <RowComponents><RowCom><Item>1</Item><Item>72</Item><Item>-1</Item></RowCom></RowComponents>
        <RowHeights><Item>5</Item></RowHeights><ColWidths><Item>15</Item><Item>20</Item></ColWidths>
      </Table><Table NonSignal="47"><AutoUpdate Type="Pick and Place" RowType="Bottom" AssemblyVariant="87"/></Table>
      <Table Enabled="N" Group="123"/>
    </Tables>)xml";

std::string documentation_input() {
    auto input = change("<Board>", std::string(library) + "<Board>");
    input.replace(input.find("<Components/>"), std::string_view("<Components/>").size(), documentation_placements);
    input.insert(input.find("</AssemblyVariants>"), "<AssemblyVariant>Production</AssemblyVariant>");
    input.insert(input.find("</SheetSettings>"), title_grid_control);
    input.insert(input.find("</Board>"), documentation_tables);
    return input;
}

void sheet_grids_and_documentation_tables() {
    auto input = documentation_input();
    const auto replace = [&](std::string_view old, std::string_view current) { input.replace(input.find(old), old.size(), current); };

    ConversionReport report;
    auto design = read(input, Diagnostics{&report});
    auto board = design.root().child("Board"), places = board.child("Components"), variants = board.child("AssemblyVariants");
    auto component = places.child("Component", 1), variant = variants.child("AssemblyVariant", 1);
    const auto titles = board.child("SheetSettings").child("TitleBlocks");
    require(titles.child_count("TitleBlock") == 6, "sheet retains all six title slots");
    const auto title = titles.child("TitleBlock", 3), title_cell = title.child("Cells").child("Cell");
    auto fields = title.child("Contents"), content = fields.child("Content", 1);
    require(title.text("Name") == u"Revision box" && near(title.number("Width"), .6096)
        && std::get<bool>(title_cell.member("Edges", "BottomLine")) && title_cell.target("Field") == content
        && content.integer("FontType") == 1 && content.number("FontSize") == 5.25 && content.boolean("FontMono")
        && content.text("Text") == u"Revision\n   " && near(content.number("FontWidth"), .3048),
        "title field keys and style bind to the current grid");
    const auto tables = board.child("Tables"), primary = tables.child("Table"), fallback = tables.child("Table", 1);
    const auto parts = primary.child("AutoUpdate"), column = parts.child("Columns").child("Column");
    const auto members = primary.child("RowComponents").child("Row").children("Item");
    const auto cells = primary.child("Cells").children("Cell");
    require(tables.child_count("Table") == 2 && primary.integer("Orientation") == 3 && primary.integer("DocType") == 2
        && primary.integer("DocUnits") == 3 && primary.text("Name") == u"Parts" && primary.text("Supplier") == u"Example vendor"
        && primary.target("Group") == board.child("Groups").child("Group")
        && primary.target("NonSignalLayer") == board.child("NonSignals").child("NonSignal"), "documentation table placement and identity");
    require(primary.number("DefFontSize") == 3.25 && primary.boolean("DefFontMono") && near(primary.number("DefFontWidth"), .1524)
        && near(primary.number("Y1"), -.4572) && primary.number("Y2") == 24.
        && cells[0].text("Text") == u"Part one\n\nRating" && cells[0].number("FontSize") == 2.75
        && near(cells[0].number("FontWidth"), .2286) && cells[0].number("LineSpacing") == 1.2
        && !cells[1].boolean("VectorFont") && cells[1].integer("Column") == 1, "table cell styles retain coordinates and normalized text");
    require(parts.target("Variant") == variant && parts.integer("RowType") == 2 && parts.boolean("Header")
        && near(parts.number("PickOffY"), .2286) && column.text("Title") == u"Rating" && column.integer("TextAlign") == 2
        && members[0].target("Component") == component && members[1].integer("UnresolvedComponentIndex") == 72
        && !members[2].target("Component") && fallback.child("AutoUpdate").integer("UnresolvedAssemblyVariant") == 87,
        "documentation row and variant selectors resolve by position, with repairable missing choices");
    require(fallback.integer("DocType") == 3 && fallback.child("AutoUpdate").integer("RowType") == 2
        && fallback.text("Name") == u"Table" && fallback.number("DefCellWidth") == 45. && fallback.number("DefCellHeight") == 12.,
        "documentation defaults remain in shared units and row types follow the table kind");
    for (const auto rule : {"unresolved-table-component", "unresolved-assembly-variant"})
        require(std::ranges::any_of(report.notices, [&](const auto& note) { return note.rule == rule; }), "unavailable selections are reported");

    content.move_to(fields, "Content", 0);
    // Repair unavailable references before reordering their candidate collections.
    auto missing_member = members[1], other_update = fallback.child("AutoUpdate");
    missing_member.set("Component", Null{});
    other_update.set("Variant", Null{});
    component.move_to(places, "Component", 0);
    variant.move_to(variants, "AssemblyVariant", 0);
    require(title_cell.integer("FieldId") == 0 && members[0].integer("ComponentIndex") == 0 && parts.integer("AssemblyVariant") == 0,
        "title fields, table members and variants follow edits");
    const auto reopened = pcb::read_dip(pcb::write_dip(design)).root().child("Board");
    const auto saved_title = reopened.child("SheetSettings").child("TitleBlocks").child("TitleBlock", 3);
    const auto saved_table = reopened.child("Tables").child("Table");
    require(saved_title.child("Cells").child("Cell").target("Field") == saved_title.child("Contents").child("Content")
        && saved_table.child("RowComponents").child("Row").child("Item").target("Component") == reopened.child("Components").child("Component")
        && saved_table.child("AutoUpdate").target("Variant") == reopened.child("AssemblyVariants").child("AssemblyVariant"),
        "DIP reopening preserves the edited grid and documentation identity links");

    replace("Version=\"5.3.5.1\"", "Version=\"4.3.0.3\"");
    replace(" MinimumArea=\"4\"", "");
    replace("CheckCopperPours", "CheckCoperPours");
    const auto older = read(input).root().child("Board").child("Tables").child("Table");
    require(near(older.child("AutoUpdate").number("PickOffY"), -.2286) && older.number("DefFontWidth") == 2.
        && near(older.child("Cells").child("Cell").number("LineSpacing"), .09144), "older XML documentation offsets, widths and line spacing");

    const auto malformed = [&](std::string_view old, std::string_view current) {
        auto changed = input;
        changed.replace(changed.find(old), old.size(), current);
        try {
            (void)read(changed);
            throw std::runtime_error("malformed XML grid was accepted");
        } catch (const xml::Error&) {}
    };
    malformed("FieldId=\"1001\"", "FieldId=\"4000\"");
    malformed("<Item>20</Item></ColWidths>", "</ColWidths>");
    malformed("<RowCom><Item>1</Item>", "<RowCom><Item>1.25</Item>");
}

void title_grid_output() {
    const auto source = read(change("</SheetSettings>", std::string(title_grid_control) + "</SheetSettings>"));
    const auto titles_of = [](const Document& document) {
        return document.root().child("Board").child("SheetSettings").child("TitleBlocks");
    };
    const auto title = titles_of(source).child("TitleBlock", 3), contents = title.child("Contents");
    auto field = contents.child("Content", 1);
    field.move_to(contents, "Content", 0);
    field.set("Text", u"Issued\n\nChecked\n  ");
    field.set("FOrientation", true);
    for (const auto revision : {54, 58, 60, 62}) {
        const auto check = [&](const Document& reopened) {
            const auto titles = titles_of(reopened);
            const auto unnamed = titles.child("TitleBlock", 2), grid = titles.child("TitleBlock", 3);
            const auto cell = grid.child("Cells").child("Cell"), selected = grid.child("Contents").child("Content");
            require(titles.child_count("TitleBlock") == 6 && unnamed.text("Name").empty() && near(unnamed.number("Width"), .0762)
                && grid.text("Name") == u"Revision box" && near(grid.child("ColWidths").child("pt").number("Width"), .6096)
                && near(grid.child("RowHeights").child("pt").number("Height"), .6858), "both named and unnamed PCB title grids retain their axes");
            require(cell.target("Field") == selected && cell.integer("FieldId") == 0 && std::get<bool>(cell.member("Edges", "BottomLine"))
                && selected.text("Text") == u"Issued\n\nChecked" && selected.integer("FontType") == 1
                && near(selected.number("FontWidth"), field.number("FontWidth")) && selected.get("Placement") == field.get("Placement"),
                "edited title field identity, text, edges and bounds survive XML output");
            require(selected.integer("FontColor") == (revision == 62 ? 123 : 0)
                && selected.number("FontSize") == (revision == 62 ? 5.25 : 5.) && selected.boolean("FontMono") == (revision == 62),
                "PCB title font size, color and mono flags follow the selected output profile");
        };
        ConversionReport report;
        const auto loaded = read(pcb::write_dipxml(source, {.version = revision, .diagnostics = Diagnostics{&report}}));
        check(loaded);
        check(read(pcb::write_dipxml(loaded, {.version = revision})));
        require(std::ranges::any_of(report.notices, [](const auto& notice) { return notice.rule == "title-text-orientation"; }),
            "independent orientation loss is reported");
    }
    require(field.text("Text") == u"Issued\n\nChecked\n  " && field.boolean("FOrientation") && field.integer("FontColor") == 123,
        "grid emission leaves the authored title text and font values unchanged");
}

void documentation_table_output() {
    const auto source = read(documentation_input());
    const auto board = source.root().child("Board");
    const auto tables = board.child("Tables");
    const auto primary = tables.child("Table"), fallback = tables.child("Table", 1);
    auto cell = primary.child("Cells").child("Cell");
    cell.set("FontColor", std::int64_t{146});
    cell.set("FOrientation", true);
    cell.set("FontName", u"Vector fallback");
    primary.child("Cells").child("Cell", 1).set("FontName", u"Cell font");
    const auto saved = [](const Document& design, int revision, ConversionReport* report = nullptr) {
        return read(pcb::write_dipxml(design, {.version = revision, .units = LengthUnit::inch, .diagnostics = Diagnostics{report}}));
    };
    for (const auto revision : {54, 58, 60, 62}) {
        ConversionReport report;
        const auto loaded = saved(source, revision, &report);
        const auto first = loaded.root().child("Board").child("Tables").child("Table");
        require(first.child("RowComponents").child("Row").child("Item", 1).integer("UnresolvedComponentIndex") == 72
            && first.parent()->child("Table", 1).child("AutoUpdate").integer("UnresolvedAssemblyVariant") == 87,
            "unavailable documentation choices survive export");
        for (const auto rule : {"unresolved-table-component", "unresolved-assembly-variant", "table-font-color", "table-cell-text-mode"})
            require(std::ranges::any_of(report.notices, [&](const auto& notice) { return notice.rule == rule; }),
                "documentation export reports unavailable choices and independent text properties");
    }

    auto missing = primary.child("RowComponents").child("Row").child("Item", 1);
    auto update = fallback.child("AutoUpdate");
    missing.set("Component", Null{});
    update.set("Variant", Null{});
    const auto places = board.child("Components"), variants = board.child("AssemblyVariants");
    auto component = places.child("Component", 1), variant = variants.child("AssemblyVariant", 1);
    component.move_to(places, "Component", 0);
    variant.move_to(variants, "AssemblyVariant", 0);
    for (const auto revision : {54, 58, 60, 62}) {
        const auto check = [&](const Document& design) {
            const auto current = design.root().child("Board");
            const auto table = current.child("Tables").child("Table"), settings = table.child("AutoUpdate");
            const auto text = table.child("Cells").child("Cell"), other = table.child("Cells").child("Cell", 1);
            require(table.integer("Orientation") == 3 && table.target("Group") == current.child("Groups").child("Group")
                && table.target("NonSignalLayer") == current.child("NonSignals").child("NonSignal")
                && near(table.number("Y1"), -.4572) && near(table.number("DefCellWidth"), 1.524),
                "documentation table retains its bounds and current layer and group");
            require(table.child("RowComponents").child("Row").child("Item").target("Component") == current.child("Components").child("Component")
                && settings.target("Variant") == current.child("AssemblyVariants").child("AssemblyVariant")
                && near(settings.number("PickOffY"), .2286) && settings.child("Columns").child("Column").text("Title") == u"Rating",
                "documentation output uses the edited component and variant positions");
            require(text.text("Text") == u"Part one\n\nRating" && near(text.number("LineSpacing"), 1.2)
                && near(text.number("FontWidth"), .2286) && near(text.number("Y1"), -.1524)
                && other.integer("Column") == 1, "table grid retains text, spacing and coordinates through a unit change");
            require(text.boolean("FontMono") == (revision == 62) && text.number("FontSize") == (revision == 62 ? 2.75 : 3.)
                && text.integer("FontColor") == 0 && !text.boolean("FOrientation"), "table font and cell projection follow the destination");
            require(text.boolean("VectorFont") && text.text("FontName") == u"Vector fallback"
                && !other.boolean("VectorFont") && other.text("FontName") == u"Cell font",
                "DIPXML retains both cell font families independently of text and vector mode");
        };
        const auto loaded = saved(source, revision);
        check(loaded);
        check(saved(loaded, revision));
    }
    require(cell.integer("FontColor") == 146 && cell.boolean("FOrientation") && cell.number("FontSize") == 2.75
        && cell.text("FontName") == u"Vector fallback",
        "documentation export leaves the source style editable");
}

void placement_hierarchy_and_connections() {
    auto input = change("<Board>", std::string(library) + "<Board>");
    const auto replace = [&](std::string_view old, std::string_view current) { input.replace(input.find(old), old.size(), current); };
    replace("</HierarchySheets>", R"xml(<HSheet Number="39"><Name>Inner sheet</Name><UpdateIds>
      <UId Name="71"><Name>Inner block</Name></UId><UId Name="45"><Name>Other block</Name></UId>
    </UpdateIds></HSheet><HSheet Number="56"><UpdateIds><UId Name="45"/></UpdateIds></HSheet></HierarchySheets>)xml");
    replace("</AssemblyVariants>", "<AssemblyVariant>Optional</AssemblyVariant></AssemblyVariants>");
    replace("<Components/>", R"xml(<Components>
      <Component Id="61" UpdateId="901" PatternStyle="P" RefDes="J1">
        <Category Index="65"><Name>Board connectors</Name><CategoryTypes>
          <CategoryType><Type Index="73">Signal</Type><SubType Index="74">External</SubType></CategoryType>
          <CategoryType><Type>Power</Type></CategoryType>
        </CategoryTypes></Category>
        <HierarchyPath><Item>19</Item><Item>71</Item><Item>901</Item></HierarchyPath>
        <AssemblyExclude><Item>1</Item><Item>99</Item><Item>-1</Item></AssemblyExclude>
        <Pads><Pad Id="17" InternalConnection="999"/></Pads>
        <InternalConnections><IntCon ConnectAll="Y"><PadId><Item>41</Item><Item>17</Item><Item>41</Item></PadId>
          <Ratlines><Ratline X="99" Y="98"/></Ratlines></IntCon></InternalConnections>
        <IntConRecords><Item X="17" Y="41"/></IntConRecords>
      </Component>
      <Component Id="62" UpdateId="902" PatternStyle="P" RefDes="J2" X="25">
        <Category Index="0"/>
        <HierarchyPath><Item>45</Item><Item>666</Item><Item>902</Item></HierarchyPath>
        <IntConRecords><Item X="17" Y="17"/></IntConRecords>
      </Component>
      <Component Id="63" PatternStyle="P" RefDes="J3" X="50">
        <HierarchyPath><Item>75</Item><Item>9999</Item></HierarchyPath>
      </Component>
    </Components>)xml");

    ConversionReport report;
    auto design = read(input, Diagnostics{&report});
    const auto board = design.root().child("Board"), places = board.child("Components");
    const auto first = places.child("Component"), second = places.child("Component", 1), third = places.child("Component", 2);
    const auto classifications = first.child("Component_CategoryTypes");
    require(first.text("Component_CategoryName") == u"Board connectors" && first.integer("Component_CategoryIndex") == 65
        && classifications.child("CategoryType").text("SubType") == u"External"
        && classifications.child("CategoryType").integer("TypeIndex") == 73
        && classifications.child("CategoryType", 1).text("Type") == u"Power"
        && classifications.child("CategoryType", 1).integer("SubTypeIndex") == -1,
        "placed classifications retain names and literal keys independently of cached definitions");
    auto sheets = board.child("HierarchySheets"), inner = sheets.child("HSheet", 1);
    auto block = sheets.child("HSheet").child("UpdateIds").child("UId");
    const auto path = first.child("HierarchyPath"), uncertain = second.child("HierarchyPath");
    require(path.child_count("Item") == 2 && path.child("Item").target("Block") == block
        && path.child("Item", 1).target("Block") == inner.child("UpdateIds").child("UId")
        && first.integer("HiddenId") == 901 && third.child("HierarchyPath").child_count("Item") == 0,
        "hierarchy consumes the repeated terminal ID and binds only enclosing blocks");
    require(uncertain.child("Item").integer("Id") == 45 && std::holds_alternative<UnresolvedReference>(uncertain.child("Item").get("Block"))
        && uncertain.child("Item", 1).integer("Id") == 666 && std::holds_alternative<UnresolvedReference>(uncertain.child("Item", 1).get("Block")),
        "ambiguous and absent block IDs remain explicit selectors");
    auto variants = board.child("AssemblyVariants"), optional = variants.child("AssemblyVariant", 1);
    const auto excluded = first.child("AssemblyExclude").children("Item");
    require(excluded[0].target("Variant") == optional && excluded[1].integer("UnresolvedIndex") == 99
        && !excluded[2].target("Variant"), "assembly exclusions retain live, unavailable and empty positions");
    auto pads = first.child("Pattern").child("Pads"), pad1 = pads.child("Pad"), pad2 = pads.child("Pad", 1);
    const auto pair = first.child("IntConRecords").child("Item"), policy = first.child("InternalConnections").child("IntCon");
    require(pair.target("Pad1") == pad1 && pair.target("Pad2") == pad2 && policy.target("Pad") == pad1
        && policy.boolean("ConnectAll") && policy.child_count() == 0, "authored pad pairs and group policy survive with no stored ratlines");
    require(second.child("InternalConnections").child_count("IntCon") == 1
        && !second.child("InternalConnections").child("IntCon").boolean("ConnectAll")
        && third.child("InternalConnections").child_count("IntCon") == 0, "explicit self-pair and unconnected pads retain distinct topology");
    for (const auto rule : {"unresolved-hierarchy-block", "unresolved-assembly-variant"})
        require(std::ranges::any_of(report.notices, [&](const auto& note) { return note.rule == rule; }), "unavailable placement references reported");

    block.set("Id", std::int64_t{87});
    inner.move_to(sheets, "HSheet", 0);
    auto stale = excluded[1];
    stale.set("Variant", Null{});
    optional.move_to(variants, "AssemblyVariant", 0);
    pad2.move_to(pads, "Pad", 0);
    require(path.child("Item").integer("Id") == 87 && excluded[0].integer("Index") == 0
        && pair.target("Pad1") == pad1 && pair.target("Pad2") == pad2, "resolved placement references follow edits");
    const auto saved = pcb::read_dip(pcb::write_dip(design)).root().child("Board").child("Components").child("Component");
    const auto saved_pads = saved.child("Pattern").child("Pads"), saved_pair = saved.child("IntConRecords").child("Item");
    require(saved.child("HierarchyPath").child("Item").integer("Id") == 87 && saved.child("HierarchyPath").child_count("Item") == 2
        && saved_pair.target("Pad1") == saved_pads.child("Pad", 1) && saved_pair.target("Pad2") == saved_pads.child("Pad")
        && saved.child("InternalConnections").child("IntCon").boolean("ConnectAll")
        && saved.child("AssemblyExclude").child("Item").target("Variant")->text("Name") == u"Optional",
        "DIP regenerates placement selectors while retaining editable authored connections");
    require(saved.child("Component_CategoryTypes").child("CategoryType").integer("SubTypeIndex") == 74,
        "DIP preserves the placed classification separately from the template");

    for (const int version : {54, 58, 62}) {
        const auto output = pcb::write_dipxml(design, {.version = version});
        const auto table = output.find("<AssemblyVariants>");
        require(table != std::string::npos && output.find("<Settings>") < table && table < output.find("</Settings>"),
            "DIPXML writes assembly variants under Settings");
        const auto start = output.find("<Components>", output.find("<Board>"));
        const auto first_end = output.find("</Component>", start);
        const auto second_end = output.find("</Component>", first_end + 1);
        const auto category = output.find("<Category Index=\"65\">", start);
        const auto key_only = output.find("<Category Index=\"0\"/>", first_end);
        require(output.find("</Pads>", start) < category && category < first_end && key_only < second_end,
            "DIPXML writes placement classifications after pads and compacts a category with only a key");
        const auto reopened = read(output).root().child("Board");
        const auto variant = reopened.child("AssemblyVariants").child("AssemblyVariant");
        const auto exclusion = reopened.child("Components").child("Component").child("AssemblyExclude").child("Item");
        require(variant.text("Name") == u"Optional" && exclusion.target("Variant") == variant,
            "the nested variants retain their identities and exclusion links");

        const auto placement = reopened.child("Components").child("Component");
        const auto key_only_placement = reopened.child("Components").child("Component", 1);
        require(placement.text("Component_CategoryName") == u"Board connectors"
            && placement.child("Component_CategoryTypes").child("CategoryType").integer("SubTypeIndex") == 74
            && key_only_placement.text("Component_CategoryName").empty()
            && key_only_placement.integer("Component_CategoryIndex") == 0,
            "placed category names, keys and ordered subtype entries reopen independently of the footprint");
        const auto placed_pads = placement.child("Pattern").child("Pads");
        const auto guide = "<Ratline X=\"" + std::to_string(placed_pads.child("Pad").integer("Id")) + "\" Y=\""
            + std::to_string(placed_pads.child("Pad", 1).integer("Id")) + "\"/>";
        require(output.find(guide) != std::string::npos && output.find("<Ratline X=\"99\"") == std::string::npos,
            "DIPXML rebuilds internal display guides from current pad keys after a reorder");
        require(placement.child("InternalConnections").child("IntCon").child_count() == 0,
            "rebuilt guides do not become authored connection state");
    }

    pad1.set("X", 300'000.);
    const auto wide_output = pcb::write_dipxml(design);
    const auto wide = read(wide_output).root().child("Board").child("Components").child("Component");
    const auto wide_pair = wide.child("IntConRecords").child("Item");
    require(wide_pair.target("Pad1").has_value() && wide_pair.target("Pad2").has_value()
        && wide.child("InternalConnections").child("IntCon").boolean("ConnectAll")
        && wide_output.find("<Ratline X=") == std::string::npos,
        "XML placements outside the positional guide grid retain their authored pad pairs and policy");

    const auto malformed = [&](std::string_view old, std::string_view corrected) {
        auto changed = input;
        changed.replace(changed.find(old), old.size(), corrected);
        try {
            (void)read(changed);
            throw std::runtime_error("contradictory XML placement links were accepted");
        } catch (const xml::Error&) {}
    };
    malformed("<Item>901</Item>", "<Item>900</Item>");
    malformed("</Settings>", "<AssemblyVariants><AssemblyVariant>Duplicate</AssemblyVariant></AssemblyVariants></Settings>");
    malformed("<Type>Power</Type>", "<SubType>Power</SubType>");
    malformed("<Item X=\"17\" Y=\"41\"/>", "<Item X=\"17\" Y=\"89\"/>");
    malformed("<Item>41</Item><Item>17</Item><Item>41</Item>", "<Item>17</Item>");
    malformed("</IntCon></InternalConnections>",
        "</IntCon><IntCon ConnectAll=\"N\"><PadId><Item>17</Item><Item>41</Item></PadId></IntCon></InternalConnections>");
}

constexpr std::string_view output_control = R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mil">
<Library Type="DipTrace-ComponentLibrary" Version="5.3.5.1" Units="mil">
  <Categories><Category Index="18"><Name>Control parts</Name></Category></Categories>
  <SubFolders><Item>Board resources &amp; notes</Item></SubFolders>
  <Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mil">
    <Categories><Category Number="22"><Name>Package classes</Name><Types><Type Number="9"><Name>Rectangular</Name>
      <SubTypes><SubType Number="14"><Name>Long body</Name></SubType></SubTypes></Type></Types></Category></Categories>
    <PadStyles/><Patterns/>
  </Library><Components/>
</Library><Board>
  <BoardOutline Enabled="Y" Selected="Y" Locked="Y" ShieldGroup="21"><Points>
    <Point X="10" Y="20" Arc="Y"/><Point X="35" Y="19"/><Point X="18" Y="41"/>
  </Points></BoardOutline>
  <CopperLayers><Lay Id="3"><Name>Outer</Name></Lay><Lay Id="12" Type="Plane" PlanePad="Fixed Ring" PlaneRing="8" NetId="173"><Name>Inner</Name></Lay>
    <Lay Id="29"><Name>Return</Name></Lay><Lay Id="30"><Name>Other</Name></Lay></CopperLayers>
  <NonSignals><NonSignal Id="87" Side="Top"><Name>Fabrication</Name></NonSignal><NonSignal Id="99" Side="Bottom"><Name>Assembly notes</Name></NonSignal></NonSignals>
  <ViaStyles><ViaStyle Id="200" Size="30" HoleSize="15" Lay1="1" Lay2="2"><Name>Blind via</Name></ViaStyle></ViaStyles>
  <LayerStackName>Test laminate</LayerStackName><LayerStackItems>
    <LayerStackItem Lay="12"><Material Type="Plane" Thickness="1.25"><Name>Copper</Name></Material></LayerStackItem>
    <LayerStackItem><Material Type="Dielectric" Thickness="4" Constant="3.65"><Name>Core</Name></Material></LayerStackItem>
  </LayerStackItems>
  <NetClasses>
    <NetClass Id="31" AllLayers="N"><Name>Default</Name><LayProperties>
      <LayProperty Width="10" Clearance="4"><LayerName>Outer</LayerName></LayProperty>
      <LayProperty Width="12" Clearance="5"><LayerName>Inner</LayerName><ClearanceDetails TraceToPad="6"/></LayProperty>
      <LayProperty Width="14" Clearance="6"><LayerName>Return</LayerName></LayProperty>
      <LayProperty Width="16" Clearance="7"><LayerName>Other</LayerName></LayProperty>
    </LayProperties><AllowedVias><ViaStyle>200</ViaStyle></AllowedVias><Autorouting RouteAllLayers="N" PriorityValue="7">
      <RouteLayers><Item>Y</Item><Item>N</Item><Item>Y</Item><Item>Y</Item></RouteLayers>
    </Autorouting></NetClass>
    <NetClass Id="53" Type="Differential Pair" CheckLength="Y" Phase="7" FixedLength="100"><Name>Pair</Name>
      <LayProperties><LayProperty Width="15" Clearance="9" DifClearance="10"/></LayProperties>
    </NetClass>
  </NetClasses>
  <ClassToClass Enabled="Y"><CTC_Cells><Cell NetClass1="31" NetClass2="31" Clearance="-1"/>
    <Cell NetClass1="31" NetClass2="53"><LayerClearances><LayerClearance Id="12" Clearance="0"/>
      <LayerClearance Id="3" Clearance="3"/></LayerClearances></Cell>
    <Cell NetClass1="53" NetClass2="53" Clearance="11"/>
  </CTC_Cells></ClassToClass>
  <DRC AllLayers="N" CheckCopperPours="Y" SilkClearance="3"><Name>Manufacturing</Name><ShowList>Y</ShowList>
    <LayClearances><LayClearance Lay="3"/><LayClearance Lay="12" SameSmdToPad="2"><ClearanceDetails TraceToPad="4"/></LayClearance>
      <LayClearance Lay="29"/><LayClearance Lay="30"/></LayClearances>
    <LaySizes><LaySize Lay="3"/><LaySize Lay="12" MinTrace="9"/><LaySize Lay="29"/><LaySize Lay="30"/></LaySizes>
  </DRC>
  <LastDRC AllLayers="Y" CheckLength="Y"><Name>Previous</Name><LaySizes><LaySize Lay="0" MinTrace="6"/></LaySizes></LastDRC>
  <Groups><Group Id="39" Selected="Y"/></Groups>
  <Components>
    <Component Id="240" Type="Via" ViaStyle="200" X="10" Y="5" RefDes="V1" Group="39">
      <Category Index="18"><Name>Control parts</Name></Category>
      <Pads><Pad Id="501" NetId="173" SignalDelay="3.5" ShieldGroup="18">
        <MaskPaste TopMask="Open" CustomSwell="4"><TopSegments><Item X1="0" Y1="1" X2="3" Y2="4"/></TopSegments></MaskPaste>
        <HideRingLay><Item>12</Item></HideRingLay>
        <CustomSpokes><CustomSpoke Lay="12" Type="1" Spoke="4" Width="3"/>
          <CustomSpoke Lay="-1" Type="0" Spoke="2" Width="5"/></CustomSpokes>
        <TeardropParams PadVia="2" PadViaLength="57"/>
      </Pad></Pads>
    </Component>
    <Component Id="241" Type="Via" ViaStyle="200" X="30" Y="9" RefDes="V2"><Pads><Pad Id="502" NetId="173"/></Pads></Component>
  </Components>
  <Nets><Net Id="94" NetClass="31"><Name>Spare</Name></Net>
    <Net Id="173" NetClass="31" HiddenId="700" AllowLoops="Y" RouteMode="Dont Route"><Name>Plane</Name>
      <Pads><Item Comp="240" Pad="501"/></Pads>
      <Traces>
        <Trace Id="181" Connected1="Pad" Object1="240" SubObject1="501"
            Connected2="Trace" Object2="173" SubObject2="79" Point2="1" Group="39">
          <Points><Point Id="408" X="10" Y="5" Lay="12" Width="6" PhaseFwd="0" PhaseBack="-10000000" Selected="Y"/>
            <Point Id="409" X="17" Y="12" Lay="12" Arc="Y" ViaStyle="200" MeanderAngle=".5" PhaseFwd="5" ShieldGroup="27"/>
            <Point Id="410" X="25" Y="9" Lay="3"/></Points>
          <ConnectedTeardrops><Item>81</Item></ConnectedTeardrops>
        </Trace>
        <Trace Id="79">
          <Points><Point Id="501" X="5" Y="9" Lay="3"/><Point Id="502" X="25" Y="9" Lay="3"/><Point Id="503" X="30" Y="9" Lay="3"/></Points>
        </Trace>
      </Traces>
      <Teardrops>
        <Teardrop Id="67" Lay="3" DrawX="1" DrawY="2"><Points><Point X="1" Y="2"/><Point X="3" Y="4"/><Point X="5" Y="2"/></Points></Teardrop>
        <Teardrop Id="81" Lay="12" DrawX="6" DrawY="7"><Points><Point X="4" Y="3"/><Point X="7" Y="5"/><Point X="9" Y="3"/></Points></Teardrop>
      </Teardrops>
      <TeardropParams Trace="2" TraceLength="62.5"/>
    </Net>
    <Net Id="174" NetClass="53"><Name>Pair signal</Name></Net></Nets>
  <Ratlines><Ratline Id="10" X1="10" Y1="5" X2="30" Y2="9" Comp1="240" Pad1="501" Comp2="241" Pad2="502" Hidden="Y"/></Ratlines>
  <MainLengthRule Type="By NetClass" NetClass="53" Delta="30" FixedLength="75"><Name>Working route check</Name>
    <Rules><Rule NetId="174" Comp1="-1" Pad1="-1" Comp2="-1" Pad2="-1" Length="50" Error="Y"/></Rules>
  </MainLengthRule>
  <LengthRules>
    <LengthRule Type="By NetClass" NetClass="53" Delta="100">
      <Rules><Rule NetId="174" Comp1="-1" Pad1="-1" Comp2="-1" Pad2="-1" Length="56"/></Rules>
    </LengthRule>
    <LengthRule Type="By User" Delta="10"><Name>Plane check</Name>
      <Rules><Rule NetId="173" Comp1="240" Pad1="501" Comp2="-1" Pad2="-1" Length="46"/></Rules>
    </LengthRule>
  </LengthRules>
  <Shapes>
    <Shape Id="87" Type="Text" Layer="Signal/Plane" LayId="12" Group="39" NetId="173" Angle="3.1"
        FontSize="4" FontSizeFloat="4.25" FontWidth="3" FontMono="Y" HorzAlign="Right" VertAlign="Top" TextAlign="Center">
      <FontName>Example Board Font</FontName><TextLines><TextLine>Power &amp; control</TextLine><TextLine>Second line</TextLine></TextLines>
      <Points><Point X="3" Y="-5"/></Points>
    </Shape>
    <Shape Id="92" Type="Picture" Layer="Non-Signal" LayId="99" PictureRaster="Y" PictureFlipped="Y" PictureWidth="6" PictureHeight="4">
      <Points><Point X="-5" Y="4"/></Points>
      <PictureFile><Path>images/example.png</Path><Var>%projectdir%/images/example.png</Var></PictureFile>
      <PictureVector Width="6" Height="4"><Polygons><Polygon><Points>
        <Point X="1" Y="2"/><Point X="3" Y="4"/><Point X="5" Y="6"/>
      </Points></Polygon></Polygons></PictureVector>
    </Shape>
    <Shape Id="96" Type="FillRect" Layer="Top Silk">
      <Points><Point X="3" Y="-1"/><Point X="1" Y="-4"/></Points>
    </Shape>
  </Shapes>
  <CopperPours><CopperPour Id="47" Lay="12" NetId="173" Group="39" Type="Cross 90" Spoke="4 spoke 45"
      RatlineMode="All Ratlines" Poured="Y" Clearance="5" MinimumArea="4" ShieldGroup="21" TraceShieldGroup="22">
    <Points><Point X="3" Y="5"/><Point X="15" Y="5"/><Point X="10" Y="20"/></Points>
  </CopperPour></CopperPours>
  <HierarchySheets><HSheet Number="91"><Name>Controller</Name><UpdateIds>
    <UId Name="415"><Name>Nested board &amp; I/O</Name></UId></UpdateIds></HSheet></HierarchySheets>
  <AssemblyVariants><AssemblyVariant>Production</AssemblyVariant></AssemblyVariants>
  <Panel Columns="2" Rows="3" ColumnSpacing="9" RowSpacing="12" RailLeft="3" RailShow="Y" Type="Tab Routing" TabWidth="4" LeftGap="5">
    <HorzTabsX><Item>9</Item></HorzTabsX><VertTabsY><Item>17</Item></VertTabsY>
  </Panel>
  <SheetSettings><Scale>125</Scale><Xpos>10</Xpos><Ypos>-20</Ypos><SheetWidth>1000</SheetWidth><DisplaySheet>Y</DisplaySheet>
    <BorderZones><Visible>Y</Visible><HorzZones>5</HorzZones><FontSize>2</FontSize><FontSizeFloat>2.625</FontSizeFloat><FontLineWidth>-2</FontLineWidth></BorderZones>
  </SheetSettings>
  <Settings><Markings><FontName>Example</FontName><FontMono>Y</FontMono><FontSize>4</FontSize><FontSizeFloat>4.25</FontSizeFloat>
    <RefDesGlobal SilkShow="Show" SilkAlign="Auto"/><AddFieldsGlobal><AddField AssyShow="Show"><Name>Drawing number</Name></AddField></AddFieldsGlobal>
  </Markings><Grid><Size>5</Size><YSize>10</YSize><Snap>N</Snap><YIdentical>N</YIdentical></Grid>
    <Origin><X>2</X><Y>3</Y><AxisColor>100</AxisColor></Origin><Assembly><Silk>N</Silk></Assembly>
    <LineWidth><Silk>2</Silk><Titles>3</Titles></LineWidth><LayerPanel TopAssy="Y"><NonSignal>N</NonSignal><NonSignal>Y</NonSignal></LayerPanel>
    <RelatedSchem><Path>Controller.dch</Path><Var>%projectdir%/Controller.dch</Var></RelatedSchem>
    <LockNetStructure>Y</LockNetStructure><SchemNetClasses>Y</SchemNetClasses><LayerDisplayMode>Contrast</LayerDisplayMode>
    <Routing><Router>Grid</Router><TraceWidth>10</TraceWidth><TraceClearance>4</TraceClearance></Routing>
  </Settings>
  <ConnectivityCheck Traces="Y" Shapes="N"/><ProjectLibs Sorted="Y"><Folders><Folder><Path>Parts</Path></Folder></Folders>
    <Libs><Lib><Path>Parts.eli</Path><Var>%projectdir%/Parts.eli</Var></Lib></Libs></ProjectLibs>
</Board></Source>)xml";

void board_xml_output() {
    auto document = read(output_control);
    auto board = document.root().child("Board"), layers = board.child("Layers");
    auto outer = layers.child("Layer"), inner = layers.child("Layer", 1);
    outer.move_to(layers, "Layer", 3);
    inner.set("Name", u"Inner renamed");
    auto classes = board.child("NetClasses"), pair = classes.child("NetClass", 1);
    pair.move_to(classes, "NetClass", 0);
    pair.child("LayProperties").child("LayProperty").set("DifClearance", -1.);
    auto nets = board.child("Nets"), plane = nets.child("Net", 1);
    plane.move_to(nets, "Net", 0);
    plane.update({{"Locked", false}, {"HideRatlines", true}, {"CustomColor", false}, {"TraceColor", std::int64_t{0}}});
    const auto routes = plane.child("Traces");
    auto trunk = routes.child("Trace", 1);
    trunk.move_to(routes, "Trace", 0);
    const auto trunk_points = trunk.child("Points");
    trunk_points.child("Point", 1).move_to(trunk_points, "Point", 0);
    trunk_points.child("Point").update({{"Jumper", std::int64_t{0}}, {"Arc", false}, {"Selected", false}});
    trunk_points.child("Point", 1).set("Jumper", std::int64_t{1});
    auto branch = routes.child("Trace", 1);
    branch.set("Selected", true);
    const auto polygons = plane.child("Teardrops");
    polygons.child("Teardrop", 1).move_to(polygons, "Teardrop", 0);
    const auto placements = board.child("Components");
    placements.child("Component", 1).move_to(placements, "Component", 0);
    auto pour = board.child("CopperPours").child("CopperPour");
    (void)pour.add("Fill", {"PcbPourFill", {}, {{"Lines", {"PcbFillLines", {}, {
        {"Line", {"PcbFillLine", {{"X1", 1.}, {"Y1", 2.}, {"X2", 3.}, {"Y2", 4.}}, {}}}
    }}}}});
    auto group = board.child("Groups").child("Group");
    group.set("X", 1.5);
    ConversionReport report;
    pcb::XmlOutputContext options{.units = LengthUnit::inch, .diagnostics = Diagnostics{&report}};
    const auto output = pcb::write_dipxml(document, options);
    require(output.find("Version=\"5.3.5.1\"") != output.npos && output.find("Units=\"inch\"") != output.npos, "current profile and unit context supplied");
    const auto restored = read(output).root(), current = restored.child("Board");
    const auto point = current.child("Points").child("pt"), original = board.child("Points").child("pt");
    require(near(point.number("X"), original.number("X")) && near(point.number("Y"), original.number("Y")) && point.boolean("Arc")
        && current.boolean("Selected") && current.integer("ShieldGroup") == 21, "outline geometry and settings survive a change of display units");
    const auto via = current.child("ViaStyles").child("ViaStyle"), stack = current.child("LayerStackItems").child("LayerStackItem");
    const auto selected = current.child("Layers").child("Layer");
    require(inner.ordinal() == 0 && selected.text("Name") == u"Inner renamed" && via.target("SpanFrom") == selected && stack.target("Layer") == selected
        && near(via.number("HoleSize"), 1.143), "export derives layer and via selectors from current identities");
    const auto saved_classes = current.child("NetClasses"), default_class = saved_classes.child("NetClass");
    const auto saved_pair = saved_classes.child("NetClass", 1), first_rule = default_class.child("LayProperties").child("LayProperty");
    require(current.target("DefaultClass") == default_class && default_class.text("Name") == u"Default"
        && first_rule.target("Layer") == selected && near(first_rule.number("Width"), .9144)
        && near(first_rule.child("ClearanceDetails").number("TraceToPad"), .4572)
        && default_class.child("AllowedVias").child("ViaStyle").target("Via") == via
        && !default_class.child("RouteLayers").child("Item").boolean("Enabled")
        && near(saved_pair.number("FixedLength"), 7.62) && saved_pair.child("LayProperties").child("LayProperty").number("DifClearance") == -1.
        && output.find("<TraceClearance>") != output.npos, "class rules, inherited pair clearance and routing selections survive projection");
    const auto catalogue = current.child("CacheLib"), pattern_category = catalogue.child("PatternCategories").child("Category");
    const auto subtype = pattern_category.child("Type").child("Subtype");
    require(catalogue.child("Categories").child("Category").integer("Index") == 18
        && catalogue.child("Subfolders").child("Folder").text("Name") == u"Board resources & notes"
        && pattern_category.integer("Index") == 22 && subtype.text("Name") == u"Long body" && subtype.integer("Index") == 14,
        "embedded catalogue keys, names and scopes reopen independently of library definitions");
    const auto main_rule = current.child("MainLengthRule"), results = saved_pair.child("LengthResults");
    const auto main_result = main_rule.child("Rules").child("Rule");
    const auto class_result = results.child("Rules").child("Rule"), user_rule = current.child("LengthRules").child("LengthRule");
    require(main_rule.target("Class") == saved_pair && main_rule.text("Name") == u"Working route check" && main_rule.boolean("AnyError")
        && near(main_rule.number("FixedLength"), 5.715) && near(main_rule.number("Delta"), 2.286)
        && main_result.target("Net") == current.child("Nets").child("Net", 2) && near(main_result.number("Length"), 3.81)
        && !results.boolean("AnyError") && class_result.target("Net") == main_result.target("Net")
        && user_rule.child("Rules").child("Rule").target("Net") == current.child("Nets").child("Net"),
        "working limits, user policies and class results survive changes to class and net order");
    const auto matrix = current.child("ClassClearances"), cell = matrix.child("Cell", 1);
    const auto clearances = cell.child("LayerClearances");
    require(current.boolean("ClassToClass") && cell.target("Class1") == saved_pair && cell.target("Class2") == default_class
        && std::holds_alternative<Null>(matrix.child("Cell").get("Clearance"))
        && clearances.child("LayerClearance").target("Layer") == selected
        && clearances.child("LayerClearance").number("Clearance") == 0.
        && std::holds_alternative<Null>(clearances.child("LayerClearance", 1).get("Clearance"))
        && near(matrix.child("Cell", 2).number("Clearance"), .8382), "uniform and layer-scoped class clearances keep their current identities");
    const auto drc = current.child("DRC"), previous = current.child("LastDRC"), same = drc.child("LayClearances").child("LayClearance");
    const auto prior_size = previous.child("LaySizes").child("LaySize");
    require(drc.boolean("CheckCopperPours") && drc.boolean("ShowList") && near(drc.number("SilkClearance"), .2286)
        && same.target("Layer") == selected && near(same.number("SameSmdToPad"), .1524)
        && near(same.child("ClearanceDetails").number("TraceToPad"), .3048)
        && previous.boolean("AllLayers") && !prior_size.target("Layer") && near(prior_size.number("MinTrace"), .4572),
        "current and previous DRC keep their own per-layer or uniform rules and display state");
    const auto custom = current.child("NonSignals"), settings = current.child("Settings"), layout = current.child("Panel");
    const auto drawings = current.child("Shapes"), saved_text = drawings.child("Shape"), picture = drawings.child("Shape", 1);
    const auto saved_plane = current.child("Nets").child("Net"), saved_pour = current.child("CopperPours").child("CopperPour");
    require(!saved_plane.has("Locked") && !saved_plane.has("CustomColor") && saved_plane.boolean("HideRatlines")
        && saved_plane.integer("TraceColor") == 0 && plane.has("Locked") && plane.has("CustomColor"),
        "DIPXML omits false net flags and preserves the separate authored trace color");
    const auto saved_vias = current.child("Components"), linked_via = saved_vias.child("Component", 1);
    const auto linked_pad = linked_via.child("Pattern").child("Pads").child("Pad");
    const auto direct_pad = saved_vias.child("Component").child("Pattern").child("Pads").child("Pad");
    const auto guide = current.child("Ratlines").child("Ratline");
    require(linked_via.text("RefDes") == u"V1" && linked_via.target("Via") == via
        && linked_pad.integer("DisableTopMask") == 1 && near(linked_pad.number("CustomSwell_New"), .3048)
        && linked_pad.number("SignalDelay") == 3.5 && linked_pad.child("PadMask_TopSegments").child_count("pt") == 1
        && linked_pad.child("CustomSpokes").child("CustomSpoke").target("Layer") == selected
        && linked_pad.child("CustomSpokes").child("CustomSpoke", 1).integer("Lay") == -1
        && near(linked_pad.child("CustomSpokes").child("CustomSpoke", 1).number("Width"), .381)
        && linked_pad.child("HideLayer").child("Item").target("Layer") == selected
        && linked_pad.child("TeardropParams").number("PadViaLength") == 57.
        && saved_plane.child("Pads").child("Item").target("Pad") == linked_pad && direct_pad.target("DirectNet") == saved_plane
        && guide.target("Pad1") == linked_pad && guide.target("Pad2") == direct_pad && guide.boolean("Hidden")
        && user_rule.child("Rules").child("Rule").target("Pad1") == linked_pad,
        "style-owned via geometry and overrides keep the same placed pad across net, guide and length projections");
    const auto saved_routes = saved_plane.child("Traces"), saved_branch = saved_routes.child("Trace", 1);
    const auto saved_trunk = saved_routes.child("Trace"), saved_points = saved_trunk.child("Points");
    const auto default_point = saved_points.child("Point");
    require(!saved_trunk.boolean("Selected") && saved_branch.boolean("Selected")
        && !default_point.has("Jumper") && !default_point.has("Arc") && !default_point.has("Selected")
        && saved_points.child("Point", 1).integer("Jumper") == 1 && !saved_trunk.child_count("ConnectedTeardrops")
        && trunk_points.child("Point").has("Jumper") && trunk_points.child("Point").has("Arc"),
        "DIPXML emits active route facts and omits defaults without editing the source");
    const auto branch_points = saved_branch.child("Points");
    const auto via_corner = branch_points.child("Point", 1), start = branch_points.child("Point");
    const auto saved_polygon = saved_plane.child("Teardrops").child("Teardrop");
    require(saved_branch.target("Target1") == linked_pad && saved_branch.target("Target2") == saved_routes.child("Trace").child("Points").child("Point")
        && saved_branch.target("Group") == current.child("Groups").child("Group") && near(start.number("Width"), .4572)
        && start.boolean("Selected") && start.number("PhaseFwd") == 0.
        && std::holds_alternative<Null>(start.get("PhaseBack", Null{}))
        && via_corner.target("Layer") == selected && via_corner.target("Via") == via && via_corner.boolean("Arc")
        && near(via_corner.number("PhaseFwd"), .381) && via_corner.number("MeanderAngle") == .5
        && saved_branch.child("ConnectedTeardrops").child("Item").target("Teardrop") == saved_polygon
        && saved_polygon.target("Layer") == selected && near(saved_polygon.number("DrawY"), -.5334)
        && saved_plane.child("TeardropParams").number("TraceLength") == 62.5,
        "ordinary trace and polygon selections follow moved identities, with phase absence distinct from zero");
    require(saved_plane.text("Name") == u"Plane" && selected.target("Net") == saved_plane
        && saved_text.target("Net") == saved_plane && saved_text.target("LayerTarget") == selected
        && saved_text.target("Group") == current.child("Groups").child("Group") && saved_text.number("FontSize") == 4.25
        && saved_text.boolean("FontMono") && near(saved_text.number("FontWidth"), .2286)
        && saved_text.child("TextLine").child("pt").text("Text") == u"Power & control",
        "drawing text keeps its anchor and style and shares the reordered net identity with the copper layer");
    const auto vector_points = picture.child("PictureVector").child("Polygons").child("Polygon").child("Points");
    require(picture.target("LayerTarget") == custom.child("NonSignal", 1)
        && picture.text("Picture_File_Variable") == u"%projectdir%/images/example.png" && picture.boolean("PictureFlipped")
        && vector_points.child_count("Item") == 3 && near(vector_points.child("Item", 2).number("Y"), -.4572),
        "picture geometry and path choices keep their own units and custom-layer identity");
    const auto box = drawings.child("Shape", 2).child("Points"), saved_first = box.child("pt"), saved_last = box.child("pt", 1);
    const auto original_box = board.child("Shapes").child("Shape", 2).child("Points");
    require(near(saved_first.number("X"), .0762) && near(saved_first.number("Y"), .0762)
        && near(saved_last.number("X"), .2286) && near(saved_last.number("Y"), .3048)
        && near(original_box.child("pt").number("X"), .2286),
        "DIPXML consistently orders box corners without changing the source shape");
    require(saved_pour.boolean("Poured") && saved_pour.child_count("Fill") == 1 && saved_pour.target("Net") == saved_plane
        && saved_pour.target("Layer") == selected && saved_pour.integer("TraceShieldGroup") == 22
        && near(saved_pour.number("MinimumArea"), .02322576) && saved_pour.child("Points").child_count("pt") == 3
        && pour.child("Fill").child("Lines").child_count("Line") == 1
        && saved_pour.child("Fill").child("Lines").child_count("Line") == 1
        && std::ranges::none_of(report.notices, [](const auto& note) {
            return note.rule == "pour-fill-recalculation" && note.severity == Severity::info;
        }), "current XML keeps the authored pour and its supplied fill without changing the source");
    require(!custom.child("NonSignal").boolean("Visible") && custom.child("NonSignal", 1).boolean("Visible")
        && current.child("AssemblyVariants").child("AssemblyVariant").text("Name") == u"Production"
        && current.child("HierarchySheets").child("HSheet").child("UpdateIds").child("UId").integer("Id") == 415,
        "custom layers, hierarchy and variant resources reopen with their authored facts");
    require(near(layout.number("LeftGap"), .381) && near(layout.child("VertTabsY").child("Item").number("Position"), -1.2954)
        && near(current.number("RailLeft"), .2286), "current panel lengths are projected from live records");
    const auto sheet = current.child("SheetSettings"), zones = sheet.child("BorderZones");
    require(near(restored.number("Ypos"), 1.524) && zones.number("FontLineWidth") == -2. && zones.number("FontSize") == 2.625
        && current.number("CompFontSize") == 4.25 && current.boolean("CompFontMono") && !settings.boolean("YGridIdentical")
        && current.text("RelSchem_Variable") == u"%projectdir%/Controller.dch"
        && current.child("ProjectLibs_Libs").child("Lib").text("VariablePath") == u"%projectdir%/Parts.eli",
        "display, marking and project settings retain fractional sizes, modes and literal paths");
    require(group.number("X") == 1.5 && document.root().text("Units") == u"mil"
        && std::ranges::any_of(report.notices, [](const auto& note) { return note.rule == "group-attributes" && note.operation == Operation::export_; }),
        "source is immutable and known group-anchor omission is reported");

    for (const auto [version, text] : {std::pair{54, "4.3.0.5"}, {58, "4.9.5.0"}, {60, "5.2.0.1"}}) {
        report.notices.clear();
        options.version = version;
        const auto older = pcb::write_dipxml(document, options);
        require(older.find(std::string("Version=\"") + text + '"') != older.npos && older.find("FontSizeFloat") == older.npos,
            "earlier profiles use their declared application and integral fonts");
        const auto imported = read(older).root().child("Board");
        require(near(imported.number("RailLeft"), .2286) && imported.number("CompFontSize") == 4.
            && (version == 54 ? !imported.child("Panel").has("LeftGap") : near(imported.child("Panel").number("LeftGap"), .381)),
            "legacy panel units and available side gaps retain their meaning");
        require(imported.child("DRC").boolean("CheckCopperPours") && !imported.child_count("LastDRC")
            && board.child("LastDRC").text("Name") == u"Previous", "legacy export omits only the previous profile and leaves it editable");
        const auto older_picture = imported.child("Shapes").child("Shape", 1);
        const auto older_pour = imported.child("CopperPours").child("CopperPour");
        require(!older_picture.boolean("PictureFlipped") && imported.child("Shapes").child("Shape").number("FontSize") == 4.
            && near(imported.child("Shapes").child("Shape").number("FontWidth"), .2286)
            && older_pour.boolean("Poured") && older_pour.integer("ShieldGroup") == (version == 54 ? -1 : 21)
            && older_pour.integer("TraceShieldGroup") == (version < 60 ? -1 : 22),
            "older XML revisions keep pour geometry and use their own text width and shield conventions");
        const auto older_points = imported.child("Nets").child("Net").child("Traces").child("Trace", 1).child("Points");
        require(near(older_points.child("Point").number("Width"), .4572)
            && std::holds_alternative<Null>(older_points.child("Point").get("PhaseBack", Null{}))
            && near(older_points.child("Point", 1).number("PhaseFwd"), .381)
            && older_points.child("Point", 1).get("ShieldGroup", std::int64_t{-1}) == Value{std::int64_t{version == 54 ? -1 : 27}},
            "earlier revisions use shared phase lengths and their shield convention");
        for (const auto rule : {"fractional-font-size", "monospaced-font", "schematic-net-classes", "previous-design-rules"})
            require(std::ranges::any_of(report.notices, [&](const auto& note) { return note.rule == rule; }), "legacy projection reports meaningful omissions");
    }
    options.version = 61;
    report.notices.clear();
    try {
        (void)pcb::write_dipxml(document, options);
        throw std::runtime_error("unsupported PCB XML output revision was accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.reason == "version" && error.format == "dipxml" && report.notices.size() == 1
            && report.notices.front().rule == "export-failed" && report.notices.front().severity == Severity::error,
            "public DIPXML output reports a rejected revision");
    }
    require(std::ranges::equal(pcb::xml_write_versions(), std::array{54, 58, 60, 62})
        && pcb::xml_default_write_version() == pcb::xml_write_versions().back()
        && std::ranges::equal(pcb::xml_read_families(), std::array{std::array{4, 3}, std::array{4, 9}, std::array{5, 2}, std::array{5, 3}}),
        "public PCB XML capabilities use the reader and writer revisions");

    options.version.reset();
    const auto binary = pcb::read_dip(pcb::write_dip(read(output)));
    const auto binary_pour = binary.root().child("Board").child("CopperPours").child("CopperPour");
    require(binary_pour.boolean("Poured") && binary_pour.child("Fill").child("Lines").child_count("Line") == 1,
        "binary output keeps the poured state with the geometry supplied by current XML");
    const auto binary_xml = read(pcb::write_dipxml(binary, options));
    const auto binary_net = binary_xml.root().child("Board").child("Nets").child("Net");
    const auto binary_routes = binary_net.child("Traces"), binary_branch = binary_routes.child("Trace", 1);
    require(binary_branch.target("Target2") == binary_routes.child("Trace").child("Points").child("Point")
        && binary_branch.child("ConnectedTeardrops").child("Item").target("Teardrop") == binary_net.child("Teardrops").child("Teardrop")
        && std::holds_alternative<Null>(binary_branch.child("Points").child("Point").get("PhaseBack", Null{})),
        "ordinary endpoint and polygon identity and missing phase survive binary-to-XML conversion");

    const auto short_trace = document.clone();
    auto short_branch = short_trace.root().child("Board").child("Nets").child("Net").child("Traces").child("Trace", 1);
    short_branch.set("Target1", Null{});
    const auto short_points = short_branch.child("Points");
    short_points.child("Point", 1).erase();
    auto short_end = short_points.child("Point", 1);
    short_end.set("X", short_points.child("Point").number("X"));
    short_end.set("Y", short_points.child("Point").number("Y"));
    try {
        (void)pcb::write_dipxml(short_trace, options);
        throw std::runtime_error("DIPXML save accepted a trace its reader would remove");
    } catch (const std::invalid_argument& error) {
        require(std::string_view(error.what()).find("short free-ended trace") != std::string_view::npos,
            "a newly edited short unused trace fails explicitly");
    }

    const auto graphics_source = document.clone();
    auto legacy_picture = graphics_source.root().child("Board").child("Shapes").child("Shape", 1);
    legacy_picture.set("Picture_File", u"");
    legacy_picture.set("Picture_File_Variable", u"");
    legacy_picture.set("BitmapIndex", std::int64_t{1});
    report.notices.clear();
    const auto unmapped_image = read(pcb::write_dipxml(graphics_source, options)).root().child("Board").child("Shapes").child("Shape", 1);
    require(unmapped_image.text("Picture_File").empty()
        && std::ranges::any_of(report.notices, [](const auto& note) { return note.rule == "unresolved-picture-reference"; }),
        "XML reports an unavailable companion picture");
    options.legacy_picture_files = {u"", u"explicit/graphic.png"};
    const auto mapped = read(pcb::write_dipxml(graphics_source, options)).root().child("Board").child("Shapes").child("Shape", 1);
    require(mapped.text("Picture_File") == u"explicit/graphic.png" && legacy_picture.integer("BitmapIndex") == 1,
        "an explicit filename context resolves the output without opening or changing any resource");

    try {
        constexpr std::string_view check_source = R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board>
          <DesignErrors><DesignError Id="2" X="1" Y="1"/></DesignErrors>
        </Board></Source>)xml";
        auto design = read(check_source);
        auto check = design.root().child("Board").child("DesignErrors").child("DesignError");
        check.set("RuleLayer", UnresolvedReference{{{"Index", std::int64_t{67}}}});
        (void)pcb::write_dipxml(design);
        throw std::runtime_error("an unavailable named check layer was accepted in XML output");
    } catch (const ReferenceError& error) {
        require(std::string_view(error.what()).find("current named check qualification") != std::string_view::npos,
            "an unavailable named check layer fails with a specific message");
    }
}

constexpr std::string_view placed_output_control = R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">
<Library Type="DipTrace-ComponentLibrary" Version="5.3.5.1" Units="mm"><Components/>
  <Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mm">
    <PadStyles><PadStyle Name="P" Type="Through" Hole=".4">
      <MainStack Shape="Rectangle" Width="1.6" Height="1" XOff=".2" YOff=".1"/>
      <MaskPaste TopPaste="Segments"><TopSegments><Item X1="-.2" Y1="-.1" X2=".3" Y2=".4"/></TopSegments></MaskPaste>
    </PadStyle></PadStyles>
    <Patterns><Pattern PatternStyle="Shape" Type="Free"><Name>Terminal block</Name><Category Index="42"/>
      <Origin X="1" Y="2"/><DefPad Style="P"/><Pads>
        <Pad Id="19" Style="P" X="2" Y="3" Angle=".25"><Number>1</Number></Pad>
        <Pad Id="58" Style="P" X="8" Y="7"><Number>2</Number></Pad>
      </Pads><Shapes><Shape Id="77" Type="Polyline" Layer="Top Silk" PadId="19"><Points>
        <Item X="0" Y="3"/><Item X="1" Y="5"/><Item X="6" Y="7"/>
      </Points></Shape></Shapes>
      <Holes><Hole Id="7" X="4" Y="6" Diam="1.3"/></Holes>
      <Dimensions><Dimension Id="44" Type="Free" X1="1" Y1="2" X2="5" Y2="3" Connected1="Pad" SubObject1="19"/></Dimensions>
    </Pattern></Patterns>
  </Library>
</Library><Board>
  <Components>
    <Component Id="9" PatternStyle="Shape" RefDes="J1" X="20" Y="8" Angle=".6" Side="Bottom" Flip="Y" UpdateId="184">
      <RefDesMarking><Silk Show="Show" Align="Position" X="5" Y="8"/></RefDesMarking>
      <Pads><Pad Id="19" NetId="61"/><Pad Id="58" NetId="61"/></Pads>
      <IntConRecords><Item X="19" Y="58"/></IntConRecords>
      <InternalConnections><IntCon ConnectAll="Y"><PadId><Item>19</Item><Item>58</Item></PadId></IntCon></InternalConnections>
    </Component>
  </Components>
  <Nets><Net Id="61"><Name>Signal</Name><Pads><Item Comp="9" Pad="19"/></Pads></Net></Nets>
</Board></Source>)xml";

void unnamed_main_pad_shape_output() {
    const auto footprint_of = [](const Document& document) {
        return document.root().child("Board").child("Components").child("Component").child("Pattern");
    };
    const auto check_shape = [&](const Document& document, int shape) {
        const auto footprint = footprint_of(document);
        const auto pad = footprint.child("Pads").child("Pad");
        require(footprint.integer("PadShape") == shape && pad.integer("PadShape_New") == shape,
            "DIPXML main stack uses the expected shape");
        require(pad.child("PadTerminal").integer("Type") == 10,
            "DIPXML retains explicit numeric terminal shapes");
        require(document.root().child("Board").child("Nets").child("Net").child("Pads").child("Item").target("Pad") == pad,
            "the projected pad remains attached to its net");
    };
    for (const auto shape : {6, 9, 10, 11, 21}) {
        std::string input(placed_output_control);
        constexpr std::string_view label = "Shape=\"Rectangle\"";
        const auto main = input.find(label);
        input.replace(main, label.size(), "Shape=\"" + std::to_string(shape) + "\"");
        input.insert(input.find("<MaskPaste", main),
            "<Terminals><Terminal Shape=\"10\" Width=\".3\" Height=\".4\"/></Terminals>");
        const auto source = read(input);
        const bool falls_back = shape == 10;
        const auto spelling = falls_back ? std::string("Ellipse") : std::to_string(shape);
        check_shape(source, shape);
        for (const auto version : {54, 58, 60, 62}) {
            ConversionReport report;
            const auto output = pcb::write_dipxml(source, {.version = version, .diagnostics = {&report}});
            require(output.find("<MainStack Shape=\"" + spelling + "\"") != output.npos,
                "DIPXML changes only the main pad shape code that the editor replaces");
            const auto warnings = std::ranges::count_if(report.notices, [](const auto& notice) {
                return notice.rule == "xml-unnamed-pad-shape" && notice.severity == Severity::warning && !notice.paths.empty();
            });
            require((warnings > 0) == falls_back, "DIPXML reports only a lost shape code");
            check_shape(read(output), falls_back ? 0 : shape);
            check_shape(source, shape);
        }
    }
}

void explicit_footprint_output() {
    auto source = read(placed_output_control);
    const auto board = source.root().child("Board");
    const auto component = board.child("Components").child("Component"), pattern = component.child("Pattern");
    const auto pads = pattern.child("Pads");
    auto target = pads.child("Pad");
    target.move_to(pads, "Pad", 1);
    require(target.ordinal() == 1 && target.integer("Id") == 19, "the pad moves while retaining its key");
    target.set("X", target.number("X") + 2.7);
    target.set("SignalDelay", -1.75);
    const auto board_point = [](const Record& owner, const Record& pad, std::string_view x, std::string_view y) {
        return geometry::transform({pad.number(x), pad.number(y)}, {owner.number("X"), owner.number("Y")}, owner.number("Angle"));
    };
    const auto anchor = board_point(component, target, "X", "Y");
    const auto marking = board_point(component, component, "RefDes_SilkX", "RefDes_SilkY");
    const auto hole = board_point(component, pattern.child("Holes").child("Hole"), "X", "Y");
    const auto origin = board_point(component, pattern, "OriginX", "OriginY");
    const auto native = std::get<Tuple>(target.get("EffectiveBlindLayers"));
    for (const auto revision : {54, 58, 60, 62}) {
        const auto result = pcb::write_dipxml(source, {.version = revision});
        const auto placement_offset = result.find("<Components>", result.find("<Board"));
        const auto tag = [&](std::string_view pad) {
            const auto offset = result.find(pad, placement_offset);
            return std::string_view{result}.substr(offset, result.find('>', offset) - offset);
        };
        const auto first = tag("<Pad Id=\"58\""), second = tag("<Pad Id=\"19\"");
        require(first.find("SignalDelay=") == first.npos && second.find("SignalDelay=\"-1.75\"") != second.npos
            && first.find("InternalConnection=\"0\"") != first.npos && second.find("InternalConnection=\"0\"") != second.npos,
            "DIPXML writes the derived group selector for each linked pad and retains signed delay");
        const auto restored = read(result).root().child("Board");
        const auto saved = restored.child("Components").child("Component"), footprint = saved.child("Pattern");
        const auto pad = footprint.child("Pads").child("Pad", 1);
        require(pad.number("SignalDelay") == -1.75 && footprint.child("Pads").child("Pad").number("SignalDelay") == 0.,
            "omitted zero and explicit signed pad delays reopen exactly");
        const auto saved_anchor = board_point(saved, pad, "X", "Y");
        const auto saved_marking = board_point(saved, saved, "RefDes_SilkX", "RefDes_SilkY");
        const auto saved_hole = board_point(saved, footprint.child("Holes").child("Hole"), "X", "Y");
        const auto saved_origin = board_point(saved, footprint, "OriginX", "OriginY");
        require(saved.boolean("BottomSide") && saved.boolean("Flipped"), "bottom-side choices survive export");
        require(pad.integer("Id") == 19, "declared pad key survives export at its new ordinal");
        require(near(anchor.x, saved_anchor.x) && near(anchor.y, saved_anchor.y), "edited world pad anchor survives export");
        require(near(marking.x, saved_marking.x) && near(marking.y, saved_marking.y), "fixed world marking position survives export");
        require(near(hole.x, saved_hole.x) && near(hole.y, saved_hole.y), "world hole position survives export");
        require(near(origin.x, saved_origin.x) && near(origin.y, saved_origin.y), "world pattern origin survives export");
        const auto paste = pad.child("PadMask_TopSegments").child("pt"), original = target.child("PadMask_TopSegments").child("pt");
        require(near(pad.number("PadAngle"), target.number("PadAngle")) && near(pad.number("PadShape_X"), target.number("PadShape_X"))
            && near(paste.number("X1"), original.number("X1")) && near(paste.number("X2"), original.number("X2"))
            && footprint.integer("Pattern_CategoryIndex") == 42, "mirrored physical style preserves angles, offsets, paste and categories");
        require(footprint.child("Dimensions").child("Dimension").target("Attachment1") == pad
            && restored.child("Nets").child("Net").child("Pads").child("Item").target("Pad") == pad
            && saved.child("IntConRecords").child("Item").target("Pad1") == pad
            && saved.child("InternalConnections").child("IntCon").boolean("ConnectAll")
            && (revision == 54 || footprint.child("Shapes").child("Shape").target("Pad") == pad),
            "physical keys follow current attachments and internal connections");
    }
    require(target.integer("Id") == 19 && std::get<Tuple>(target.get("EffectiveBlindLayers")) == native &&
        board_point(component, target, "X", "Y") == anchor, "explicit export leaves the current design untouched");

    auto vias = read(output_control);
    const auto placed = vias.root().child("Board").child("Components");
    const auto via = placed.child("Component").child("Pattern");
    auto attachment = vias.create(detail::pattern_import_prototype("Model3D"));
    attachment.set("Model3DFile", u"fixture.step");
    attachment.move_to(via, "Model3D");
    ConversionReport report;
    const auto restored = pcb::read_dip(pcb::write_dip(vias), {.diagnostics = Diagnostics{&report}});
    const auto reloaded_via = restored.root().child("Board").child("Components").child("Component").child("Pattern");
    require(!reloaded_via.child_count("Model3D") && reloaded_via.child("Pads").child_count("Pad") == 1
        && attachment.text("Model3DFile") == u"fixture.step"
        && std::ranges::any_of(report.notices, [](const auto& item) {
            return item.rule == "standalone-object-data" && item.operation == Operation::import_;
        }), "DIP import clears a via attachment while keeping its pad and reports the change");
}

void shared_placed_footprints() {
    auto design = pcb::new_document();
    const auto board = design.root().child("Board");
    auto placed = board.child("Components"), nets = board.child("Nets");
    const std::u16string references[]{u"J1", u"J2", u"J3", u"J4"};
    for (std::size_t i = 0; i < std::size(references); ++i) {
        auto component = placed.add("Component", pcb::new_component(u"Connector", references[i]));
        component.set("X", static_cast<double>(i)*10.);
        auto pattern = component.child("Pattern");
        pattern.update({{"Name", u"Shared footprint"}, {"VariableParameter1", true}});
        const auto net = nets.add("Net", pcb::new_net(references[i]));
        auto pads = pattern.child("Pads");
        auto first = pads.add("Pad", pcb::new_pad(u"1"));
        auto second = pads.add("Pad", pcb::new_pad(u"2"));
        first.update({{"X", -3.}, {"SurfacePad", true}, {"PadWidth_New", 3.}, {"PadHeight_New", 3.}, {"DirectNet", net}});
        second.update({{"X", 3.}, {"SurfacePad", true}, {"PadWidth_New", i == 1 ? 3.6 : 3.}, {"PadHeight_New", 3.},
            {"DirectNet", net}});
        if (i == 3) first.set("Id", std::int64_t{13});
    }
    for (const int version : {54, 58, 60, 62}) {
        ConversionReport report;
        const auto xml = pcb::write_dipxml(design, {.version = version, .diagnostics = Diagnostics{&report}});
        const auto first_style = xml.find("<Pattern PatternStyle=\"PatType0\"");
        const auto second_style = xml.find("<Pattern PatternStyle=\"PatType1\"");
        const auto third_style = xml.find("<Pattern PatternStyle=\"PatType2\"");
        require(first_style < second_style && second_style < third_style && third_style != xml.npos
            && xml.find("PatternStyle=\"PatType3\"") == xml.npos,
            "DIPXML numbers its three declarations in output order after sharing equivalent footprints");
        require(std::ranges::count_if(report.notices, [](const auto& notice) {
            return notice.rule == "pattern-parameter-options";
        }) == std::size(references), "shared definitions still report each owner's omitted settings");
        auto reopened = read(xml);
        const auto owners = reopened.root().child("Board").child("Components"),
                   saved_nets = reopened.root().child("Board").child("Nets");
        for (std::size_t i = 0; i < std::size(references); ++i) {
            const auto part = owners.child("Component", i), pads = part.child("Pattern").child("Pads"),
                       net = saved_nets.child("Net", i), input = pads.child("Pad"), output = pads.child("Pad", 1);
            require(part.text("RefDes") == references[i] && input.target("DirectNet") == net
                && output.target("DirectNet") == net && near(output.number("PadWidth_New"), i == 1 ? 3.6 : 3.)
                && input.integer("Id") == (i == 3 ? 13 : 1), "shared XML retains each owner, pad geometry and net target");
        }
        auto one = owners.child("Component").child("Pattern").child("Pads").child("Pad");
        const auto other = owners.child("Component", 2).child("Pattern").child("Pads").child("Pad");
        one.set("PadWidth_New", 4.);
        require(other.number("PadWidth_New") == 3., "editing a reopened footprint does not change another placement");
    }
}

void shared_top_and_bottom_pad_styles() {
    auto design = pcb::new_document();
    auto components = design.root().child("Board").child("Components");
    auto top = components.add("Component", pcb::new_component(u"Connector", u"J1"));
    auto bottom = components.add("Component", pcb::new_component(u"Connector", u"J2"));
    bottom.update({{"BottomSide", true}, {"X", 5.}});
    for (auto component : {top, bottom}) {
        auto footprint = component.child("Pattern");
        footprint.set("Name", u"Shared rectangle");
        auto pad = footprint.child("Pads").add("Pad", pcb::new_pad(u"1"));
        pad.update({{"PadShape_New", std::int64_t{2}}, {"PadWidth_New", 1.}, {"PadHeight_New", 2.},
                    {"SurfacePad", true}, {"Standard", false}});
        auto terminal = design.create(detail::pattern_import_prototype("PadTerminal"));
        terminal.update({{"Type", std::int64_t{2}}, {"ShapeWidth", .5}, {"ShapeHeight", .75}});
        terminal.move_to(pad, "PadTerminal");
    }
    const auto pad_of = [](const Record& component) { return component.child("Pattern").child("Pads").child("Pad"); };
    for (const int version : {54, 58, 60, 62}) {
        const auto output = pcb::write_dipxml(design, {.version = version});
        require(output.find("<Pattern PatternStyle=\"PatType1\"") == output.npos,
            "top and bottom placements share a footprint with identical pad styles");
        auto reopened = read(output);
        const auto placed = reopened.root().child("Board").child("Components");
        const auto a = placed.child("Component"), b = placed.child("Component", 1);
        require(!a.boolean("BottomSide") && b.boolean("BottomSide") && !pad_of(a).boolean("Standard")
            && !pad_of(b).boolean("Standard") && pad_of(a).number("PadWidth_New") == 1.
            && pad_of(b).number("PadHeight_New") == 2. && pad_of(a).child("PadTerminal").number("ShapeWidth") == .5
            && pad_of(b).child("PadTerminal").number("ShapeHeight") == .75,
            "sharing retains placement side, inheritance and copper dimensions");
        const auto repeated = pcb::write_dipxml(reopened, {.version = version});
        require(repeated.find("<Pattern PatternStyle=\"PatType1\"") == repeated.npos,
            "sharing the pad style keeps the footprint count stable on the next save");
    }

    pad_of(top).set("PadAngle", .25);
    pad_of(bottom).set("PadAngle", .25);
    const auto rotated = pcb::write_dipxml(design);
    const auto rotated_board = read(rotated).root().child("Board");
    const auto rotated_placements = rotated_board.child("Components");
    require(rotated.find("<Pattern PatternStyle=\"PatType1\"") != rotated.npos
        && rotated.find("<PadStyle Name=\"PadT2\"") == rotated.npos
        && near(pad_of(rotated_placements.child("Component")).number("PadAngle"), .25)
        && near(pad_of(rotated_placements.child("Component", 1)).number("PadAngle"), .25),
        "sharing identical style data does not merge different saved pad angles");

    pad_of(top).child("PadTerminal").set("X", .125);
    pad_of(bottom).child("PadTerminal").set("X", .125);
    const auto output = pcb::write_dipxml(design);
    const auto reopened = read(output);
    const auto placed = reopened.root().child("Board").child("Components");
    require(output.find("<Pattern PatternStyle=\"PatType1\"") != output.npos
        && pad_of(placed.child("Component")).child("PadTerminal").number("X") == .125
        && pad_of(placed.child("Component", 1)).child("PadTerminal").number("X") == .125,
        "asymmetric pad styles keep their mirrored wire geometry");

    pad_of(top).set("PadAngle", 0.);
    pad_of(bottom).set("PadAngle", 0.);
    pad_of(bottom).child("PadTerminal").set("X", -.125);
    const auto mirrored = pcb::write_dipxml(design);
    const auto mirrored_board = read(mirrored).root().child("Board");
    const auto mirrored_placements = mirrored_board.child("Components");
    require(mirrored.find("<Pattern PatternStyle=\"PatType1\"") == mirrored.npos
        && pad_of(mirrored_placements.child("Component")).child("PadTerminal").number("X") == .125
        && pad_of(mirrored_placements.child("Component", 1)).child("PadTerminal").number("X") == -.125,
        "mirrored local pad styles share their exact saved geometry");
}

void shared_cached_and_placed_footprints() {
    constexpr auto source = R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">
<Library Type="DipTrace-ComponentLibrary" Version="5.3.5.1" Units="mm">
  <Components>
    <Component ComponentStyle="A"><Part PartType="Normal"><Name>First</Name><Pattern Style="P"/>
      <Pins><Pin Id="4" X="0" Y="0" PadId="17"><Name>Positive</Name></Pin></Pins>
      <InternalConnections><IntCon X="17" Y="41"/></InternalConnections>
    </Part></Component>
    <Component ComponentStyle="B"><Part PartType="Normal"><Name>Second</Name><Pattern Style="P"/>
      <Pins><Pin Id="8" X="0" Y="0" PadId="41"><Name>Negative</Name></Pin></Pins>
    </Part></Component>
  </Components>
  <Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mm">
    <PadStyles><PadStyle Name="S" Type="Surface" Side="Top"><MainStack Shape="Polygon" Width="1" Height="2">
      <Points><Item X="-.5" Y="-1"/><Item X=".5" Y="-1"/><Item X=".5" Y="0"/>
        <Item X="0" Y="1"/><Item X="-.5" Y="1"/></Points>
    </MainStack></PadStyle></PadStyles>
    <Patterns><Pattern PatternStyle="P" Type="Free" Width="5" Height="2"><Name>Shared package</Name><DefPad Style="S"/>
      <Pads><Pad Id="17" Style="S" X="-2" Y="0"><Number>1</Number></Pad>
        <Pad Id="41" Style="S" X="2" Y="0"><Number>2</Number></Pad></Pads>
    </Pattern></Patterns>
  </Library>
</Library><Board>
  <Components><Component Id="3" PatternStyle="P" RefDes="U1" X="20" Y="5">
    <Pads><Pad Id="17" NetId="61"/></Pads>
  </Component></Components>
  <Nets><Net Id="61"><Name>Signal</Name><Pads><Item Comp="3" Pad="17"/></Pads></Net></Nets>
</Board></Source>)xml";
    std::string input(source);
    const auto pattern_start = input.find("<Pattern PatternStyle=\"P\"");
    const auto pattern_end = input.find("</Pattern>", pattern_start) + std::string_view("</Pattern>").size();
    auto independent = input.substr(pattern_start, pattern_end - pattern_start);
    independent.replace(independent.find("\"P\""), 3, "\"Independent\"");
    input.insert(pattern_end, independent);
    const auto design = read(input);
    std::string off_center(source);
    off_center.replace(off_center.find("X=\"-2\""), 6, "X=\"0\"");
    off_center.replace(off_center.find("X=\"2\""), 5, "X=\"4\"");
    const auto offset_design = read(off_center);
    for (const int version : {54, 58, 60, 62}) {
        const auto offset_output = pcb::write_dipxml(offset_design, {.version = version});
        const auto offset_saved = read(offset_output);
        const auto offset_resaved = pcb::write_dipxml(offset_saved, {.version = version});
        require(offset_output.find("<Pattern PatternStyle=\"PatType1\"") == offset_output.npos
            && offset_resaved.find("<Pattern PatternStyle=\"PatType1\"") == offset_resaved.npos,
            "a cache template and its recentered placement share one stable XML declaration");
        const auto offset_board = offset_saved.root().child("Board");
        const auto offset_definition = offset_board.child("CacheLib").child("Slots").child("Slot").child("Definition");
        const auto offset_cached_pad = offset_definition.child("Pattern").child("Pads").child("Pad");
        const auto offset_component = offset_board.child("Components").child("Component");
        const auto offset_placed_pad = offset_component.child("Pattern").child("Pads").child("Pad");
        require(offset_cached_pad.number("X") == 0. && offset_placed_pad.number("X") == -6.
            && offset_component.number("X") == 60.
            && offset_definition.child("Part").child("Pins").child("Pin").target("Pad") == offset_cached_pad
            && offset_board.child("Nets").child("Net").child("Pads").child("Item").target("Pad") == offset_placed_pad,
            "reopening a shared off-center template keeps both frames, the cached pin and the placed net");

        auto edited_offset = offset_saved.clone();
        auto edited_pad = edited_offset.root().child("Board").child("Components").child("Component")
            .child("Pattern").child("Pads").child("Pad");
        edited_pad.set("X", -5.875);
        require(pcb::write_dipxml(edited_offset, {.version = version}).find("<Pattern PatternStyle=\"PatType1\"")
                    != std::string::npos,
            "an independent pad move requires a separate placed template");

        const auto output = pcb::write_dipxml(design, {.version = version});
        const auto independent_style = output.find("<Pattern PatternStyle=\"PatType0\"");
        const auto shared_style = output.find("<Pattern PatternStyle=\"PatType1\"");
        require(independent_style < shared_style && shared_style != output.npos
            && output.find("PatternStyle=\"PatType2\"") == output.npos,
            "identical cached and placed footprint projections share one declaration independently of unused resources");
        const auto saved = read(output);
        const auto board = saved.root().child("Board"), cache = board.child("CacheLib"), slots = cache.child("Slots");
        const auto a = slots.child("Slot").child("Definition"), b = slots.child("Slot", 1).child("Definition");
        const auto first = a.child("Pattern"), second = b.child("Pattern");
        const auto placement = board.child("Components").child("Component").child("Pattern");
        const auto net_member = board.child("Nets").child("Net").child("Pads").child("Item");
        const auto first_pad = first.child("Pads").child("Pad"), second_pad = second.child("Pads").child("Pad", 1);
        auto placed_pad = placement.child("Pads").child("Pad");
        require(a.child("Part").child("Pins").child("Pin").target("Pad") == first_pad
            && b.child("Part").child("Pins").child("Pin").target("Pad") == second_pad
            && first.child("InternalConnections").child("IntCon").target("Pad1") == first_pad
            && second.child("InternalConnections").child_count("IntCon") == 0
            && net_member.target("Pad") == placed_pad,
            "each cached pin and connection and each placed net still targets its own pad");
        require(cache.child("Patterns").child_count("Pattern") == 1 && !first.has("Value")
            && pcb::write_dipxml(saved, {.version = version}).find("PatternStyle=\"PatType2\"") == output.npos,
            "the unused template and an absent Value survive another XML save without splitting the declaration");

        auto different_sizes = saved.clone();
        const auto resized_board = different_sizes.root().child("Board");
        const auto resized_slots = resized_board.child("CacheLib").child("Slots");
        resized_slots.child("Slot").child("Definition").child("Pattern").set("Width", 21.);
        resized_slots.child("Slot", 1).child("Definition").child("Pattern").set("Width", 27.);
        const auto resized_wire = pcb::write_dipxml(different_sizes, {.version = version});
        require(resized_wire.find("<Pattern PatternStyle=\"PatType2\"") != resized_wire.npos
            && resized_wire.find("<Pattern PatternStyle=\"PatType3\"") == resized_wire.npos,
            "each authored cached width has its own declaration and the placed body reuses one");
        const auto resized_result = read(resized_wire).root().child("Board");
        const auto resized_cache = resized_result.child("CacheLib").child("Slots");
        const auto placed_body = resized_result.child("Components").child("Component").child("Pattern");
        const auto placed_member = resized_result.child("Nets").child("Net").child("Pads").child("Item");
        require(resized_cache.child("Slot").child("Definition").child("Pattern").number("Width") == 21.
            && resized_cache.child("Slot", 1).child("Definition").child("Pattern").number("Width") == 27.
            && placed_body.number("Width") == placement.number("Width")
            && placed_member.target("Pad") == placed_body.child("Pads").child("Pad"),
            "both cached widths, the measured placement width and its net target survive reopening");

        auto turned = saved.clone();
        const auto turned_component = turned.root().child("Board").child("Components").child("Component");
        const auto turned_pad = turned_component.child("Pattern").child("Pads").child("Pad");
        for (auto vertex : turned_pad.child("PadPoints_New").children("pt"))
            vertex.update({{"X", -vertex.number("X")}, {"Y", -vertex.number("Y")}});
        const auto separate_output = pcb::write_dipxml(turned, {.version = version});
        require(separate_output.find("<Pattern PatternStyle=\"PatType2\"") != separate_output.npos,
            "different copper contours use distinct footprint declarations even when their extents agree");
        const auto separate = read(separate_output).root().child("Board");
        const auto separate_cache = separate.child("CacheLib").child("Slots").child("Slot").child("Definition");
        const auto cached_contour = separate_cache.child("Pattern").child("Pads").child("Pad").child("PadPoints_New");
        const auto separate_placement = separate.child("Components").child("Component").child("Pattern").child("Pads").child("Pad");
        const auto placed_contour = separate_placement.child("PadPoints_New");
        const auto original_vertices = first_pad.child("PadPoints_New").children("pt");
        require(original_vertices.size() == 5 && cached_contour.child_count("pt") == original_vertices.size()
            && placed_contour.child_count("pt") == original_vertices.size()
            && separate.child("Nets").child("Net").child("Pads").child("Item").target("Pad") == separate_placement,
            "separate contour declarations retain every cached and placed vertex and the placed net target");
        for (std::size_t i = 0; i < original_vertices.size(); ++i) {
            const auto cached_point = cached_contour.child("pt", i), placed_point = placed_contour.child("pt", i);
            const auto x = original_vertices[i].number("X"), y = original_vertices[i].number("Y");
            require(near(cached_point.number("X"), x) && near(cached_point.number("Y"), y)
                && near(placed_point.number("X"), -x) && near(placed_point.number("Y"), -y),
                "an asymmetric outline rotated by half a turn keeps its independent physical geometry");
        }
        placed_pad.set("PadWidth_New", placed_pad.number("PadWidth_New") + 1.);
        const auto changed = pcb::write_dipxml(saved, {.version = version});
        require(changed.find("<Pattern PatternStyle=\"PatType2\"") != changed.npos
            && !near(placed_pad.number("PadWidth_New"), first_pad.number("PadWidth_New")),
            "editing a placed pad leaves the cached footprints independent and gives the placement its own style");
        auto editable = a.child("Pattern");
        editable.set("Value", u"");
        const auto explicit_value = read(pcb::write_dipxml(saved, {.version = version}));
        require(explicit_value.root().child("Board").child("CacheLib").child("Slots").child("Slot")
                .child("Definition").child("Pattern").has("Value"), "an explicit empty footprint value stays present");
    }
}

void placed_footprint_groups() {
    const auto source = read(placed_output_control);
    const auto placement = [](const Document& doc) {
        return doc.root().child("Board").child("Components").child("Component").child("Pattern");
    };
    const auto pattern = placement(source);
    auto selected = pattern.child("Pads").child("Pad"), single = pattern.child("Pads").child("Pad", 1);
    auto drawing = pattern.child("Shapes").child("Shape"), hole = pattern.child("Holes").child("Hole");
    auto dimension = pattern.child("Dimensions").child("Dimension");
    selected.set("Group", std::int64_t{1'000'000'000});
    dimension.set("Group", std::int64_t{1'000'000'000});
    drawing.set("Group", std::int64_t{17});
    hole.set("Group", std::int64_t{17});
    single.set("Group", std::int64_t{900});

    const auto check_members = [](const Record& current) {
        return !current.child_count("Pattern_Groups") && current.child("Pads").child("Pad").integer("Group") == 1
            && current.child("Pads").child("Pad", 1).integer("Group") == -1
            && current.child("Shapes").child("Shape").integer("Group") == 0
            && current.child("Holes").child("Hole").integer("Group") == 0
            && current.child("Dimensions").child("Dimension").integer("Group") == 1;
    };
    for (const auto revision : {54, 58, 60, 62}) {
        ConversionReport report;
        const auto xml = pcb::write_dipxml(source, {.version = revision, .diagnostics = Diagnostics{&report}});
        const auto loaded = read(xml);
        require(check_members(placement(loaded)),
            "a placed footprint carries membership in all four physical object types");
        const auto repeat = read(pcb::write_dipxml(loaded, {.version = revision}));
        require(check_members(placement(repeat)) && !repeat.root().child("Board").child("CacheLib").child_count("Patterns"),
            "repeated XML conversion regenerates transport groups from the current placement");

        auto independent_xml = xml;
        const auto group_tag = independent_xml.find("<Item Number=\"0\"");
        require(group_tag != std::string::npos, "placed group has the first consecutive public key");
        const auto x_attribute = independent_xml.find(" X=\"", group_tag);
        require(x_attribute != std::string::npos, "placed group declares its local X coordinate");
        const auto x = x_attribute + 4;
        independent_xml.replace(x, independent_xml.find('"', x) - x, "1");
        const auto independent = read(independent_xml);
        const auto definition = independent.root().child("Board").child("CacheLib").child("Patterns").child("Pattern");
        const auto groups = definition.child("Pattern_Groups");
        require(groups.child_count("pt") == 2 && groups.child("pt").number("X") != 0 && groups.child("pt", 1).number("Y") == 0
            && definition.child("Pads").child("Pad").target("Group") == groups.child("pt", 1) && check_members(placement(independent)),
            "a template with an independent group coordinate keeps its geometry and identities");
        const auto saved = read(pcb::write_dipxml(independent, {.version = revision}));
        const auto templates = saved.root().child("Board").child("CacheLib").child("Patterns");
        const auto saved_pattern = templates.child("Pattern"), saved_groups = saved_pattern.child("Pattern_Groups");
        require(templates.child_count("Pattern") == 1 && check_members(placement(saved))
            && saved_groups.child("pt").number("X") == groups.child("pt").number("X")
            && saved_pattern.child("Pads").child("Pad").target("Group") == saved_groups.child("pt", 1),
            "saving an independent group does not accumulate template copies");
        require(selected.integer("Group") == 1'000'000'000 && single.integer("Group") == 900
            && std::ranges::any_of(report.notices, [](const auto& notice) {
                return notice.rule == "placement-group-normalization" && notice.severity == Severity::info;
            }), "group projection is reported and leaves the placement unchanged");
        loaded.validate();
    }
}

void named_pad_style_output() {
    std::string input(placed_output_control);
    const auto first = input.find("<PadStyle Name=\"P\"");
    const auto after = input.find("</PadStyle>", first) + std::string_view("</PadStyle>").size();
    auto spare = input.substr(first, after - first), collision = spare;
    spare.replace(spare.find("Name=\"P\""), 8, "Name=\"Spare &amp; &#937;\"");
    collision.replace(collision.find("Name=\"P\""), 8, "Name=\"PadT0\"");
    input.insert(after, collision + spare);
    const auto source = read(input);
    const auto styles_of = [](const Document& document) {
        return document.root().child("Board").child("CacheLib").child("PadStyles");
    };
    const auto styles = styles_of(source);
    auto second = styles.child("PadStyle", 1);
    second.move_to(styles, "PadStyle", 0);
    for (const auto revision : {54, 58, 60, 62}) {
        const auto output = pcb::write_dipxml(source, {.version = revision});
        require(output.find("Style=\"PadT0_\"") != std::string::npos,
            "generated pad keys avoid declared cache names");
        const auto saved = read(output);
        const auto independent = styles_of(saved);
        require(independent.child_count("PadStyle") == 2 && independent.child("PadStyle").text("Name") == u"Spare & \u03a9"
            && independent.child("PadStyle", 1).text("Name") == u"PadT0"
            && near(independent.child("PadStyle").number("PadWidth"), independent.child("PadStyle", 1).number("PadWidth")),
            "the cache retains named styles in order even when their geometry is shared by other styles");
        auto editable = independent.child("PadStyle");
        editable.set("PadWidth", editable.number("PadWidth") + 1.);
        const auto repeat = styles_of(read(pcb::write_dipxml(saved, {.version = revision})));
        require(near(repeat.child("PadStyle").number("PadWidth"), editable.number("PadWidth"))
            && near(repeat.child("PadStyle", 1).number("PadWidth"), second.number("PadWidth")),
            "editing a named style leaves other styles independent across another save");
    }
}

void placed_field_bound_marking_text() {
    constexpr std::string_view xml = R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">
    <Library Type="DipTrace-ComponentLibrary" Version="5.3.5.1" Units="mm"><Components/>
      <Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mm">
        <PadStyles><PadStyle Name="Main" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="2"/></PadStyle></PadStyles>
        <Patterns><Pattern PatternStyle="Shared" Type="Free">
          <Name>Package</Name><DefPad Style="Main"/>
          <Pads><Pad Id="1" Style="Main" X="-2" Y="0"/><Pad Id="2" Style="Main" X="2" Y="0"/></Pads>
          <Shapes>
            <Shape Id="1" Type="Text" Layer="Top Silk" TextShow="Any Text"><Lines><Item>Literal</Item><Item>Extra line</Item></Lines><Points><Point X="0" Y="2"/></Points></Shape>
            <Shape Id="2" Type="Text" Layer="Top Silk" TextShow="Name"><Lines><Item>Template name</Item></Lines><Points><Point X="0" Y="3"/></Points></Shape>
            <Shape Id="3" Type="Text" Layer="Top Silk" TextShow="RefDes"><Points><Point X="0" Y="4"/></Points></Shape>
            <Shape Id="4" Type="Text" Layer="Top Silk" TextShow="Value"><Lines><Item>Template value</Item><Item>Stale line</Item></Lines><Points><Point X="0" Y="5"/></Points></Shape>
          </Shapes>
        </Pattern></Patterns>
      </Library>
    </Library><Board><Components>
      <Component Id="1" PatternStyle="Shared"><Name>First name</Name><RefDes>U1</RefDes><Value>First value</Value></Component>
      <Component Id="2" PatternStyle="Shared"><Name>Second name</Name><RefDes>U2</RefDes><Value>Second value</Value></Component>
    </Components></Board></Source>)xml";
    ConversionReport report;
    const auto source = read(xml, {&report});
    const auto component = [](const Document& doc, std::size_t n) {
        return doc.root().child("Board").child("Components").child("Component", n);
    };
    const auto contents = [](const Record& part, std::int64_t mode) {
        for (const auto& drawing : part.child("Pattern").child("Shapes").children("Shape"))
            if (drawing.integer("Type") == 7 && drawing.integer("TextShow") == mode)
                return drawing.child("TextLine").children("pt");
        throw std::runtime_error("expected a placed text drawing");
    };
    const auto check = [&](const Document& doc, std::u16string_view name, std::u16string_view refdes, std::u16string_view value) {
        const auto first = component(doc, 0), second = component(doc, 1);
        const auto literal = contents(second, 0), name_lines = contents(second, 1);
        const auto ref_lines = contents(second, 2), value_lines = contents(second, 3);
        require(literal.size() == 2 && literal[0].text("Text") == u"Literal" && literal[1].text("Text") == u"Extra line",
            "literal template text remains independent");
        require(name_lines.size() == 1 && name_lines[0].text("Text") == name
            && ref_lines.size() == 1 && ref_lines[0].text("Text") == refdes
            && value_lines.size() == 1 && value_lines[0].text("Text") == value
            && contents(first, 3).front().text("Text") == u"First value",
            "each placed drawing uses its own component's current field");
    };
    require(std::ranges::any_of(report.notices, [](const auto& notice) {
        return notice.rule == "pcb-bound-marking-text" && notice.severity == Severity::info;
    }), "refreshing stale text is informational");
    check(source, u"Second name", u"U2", u"Second value");
    auto second = component(source, 1);
    second.set("Name", u"Renamed");
    second.set("RefDes", u"U9");
    second.set("Value", u"New value");
    check(source, u"Renamed", u"U9", u"New value");
    const auto output = pcb::write_dipxml(source);
    check(read(output), u"Renamed", u"U9", u"New value");
    require(output.find("Template value") == output.npos && output.find("Stale line") == output.npos,
        "placed templates do not keep stale field text");
    check(pcb::read_asc(pcb::write_asc(source)), u"Renamed", u"U9", u"New value");
    check(pcb::read_dip(pcb::write_dip(source)), u"Renamed", u"U9", u"New value");
}

void extended_placed_field_bindings() {
    auto source = pcb::new_document();
    auto part = source.root().child("Board").child("Components").add("Component", pcb::new_component(u"Connector", u"J1"));
    part.update({{"Manufacturer", u"Placed maker"}, {"Datasheet", u"Placed datasheet"}});
    auto pattern = part.child("Pattern");
    pattern.update({{"Name", u"Footprint"}, {"Name_Unique", u"Footprint alias"},
        {"Pattern_Manufacturer", u"Footprint maker"}, {"Datasheet", u"Footprint datasheet"}});
    auto pads = pattern.child("Pads");
    (void)pads.add("Pad", pcb::new_pad(u"1", u"", 0., 0.));
    (void)pads.add("Pad", pcb::new_pad(u"2", u"", 2., 0.));
    auto fields = part.child("UserFields");
    auto first = fields.add("UserField", pcb::new_user_field(u"First", u"First value"));
    auto second = fields.add("UserField", pcb::new_user_field(u"Second", u"Second value"));
    auto shapes = pattern.child("Shapes");
    const auto make_drawing = [&](std::int64_t mode, std::u16string_view text = u"") {
        auto shape = shapes.add("Shape", pcb::new_pattern_drawing(7));
        shape.set("TextShow", mode);
        auto lines = shape.child("TextLine");
        (void)lines.add("pt", {"TextLine", {{"Text", text}}, {}});
        return shape;
    };
    (void)make_drawing(4);
    (void)make_drawing(5);
    (void)make_drawing(6);
    (void)make_drawing(7);
    (void)make_drawing(9, u"Reserved mode");
    const auto first_drawing = make_drawing(20);
    const auto second_drawing = make_drawing(21);
    const auto unavailable = make_drawing(24, u"Unavailable field");
    const auto content = [](const Record& shape) { return shape.child("TextLine").child("pt").text("Text"); };
    require(first_drawing.target("UserField") == first && second_drawing.target("UserField") == second
        && content(first_drawing) == u"First value" && content(second_drawing) == u"Second value",
        "placed custom text resolves to the current field identity");
    require(std::holds_alternative<UnresolvedReference>(unavailable.get("UserField"))
        && content(unavailable) == u"Unavailable field", "an unavailable custom field retains its saved text");
    second.move_to(fields, "UserField", 0);
    first.set("Value", u"Updated value");
    require(first_drawing.integer("TextShow") == 21 && second_drawing.integer("TextShow") == 20
        && content(first_drawing) == u"Updated value" && content(second_drawing) == u"Second value",
        "reordering the fields changes stored selectors while retaining their targets");

    const auto check = [&](const Document& doc) {
        const auto component = doc.root().child("Board").child("Components").child("Component");
        const auto body = component.child("Pattern");
        const std::array expected{
            std::pair{4, u"Placed maker"}, std::pair{5, u"Footprint alias"}, std::pair{6, u"Placed datasheet"},
            std::pair{7, u"Footprint"}, std::pair{9, u"Reserved mode"}, std::pair{20, u"Second value"},
            std::pair{21, u"Updated value"}, std::pair{24, u"Unavailable field"},
        };
        const auto rows = body.child("Shapes").children("Shape");
        for (const auto& [mode, text] : expected) {
            const auto shape = std::ranges::find_if(rows, [&](const auto& q) {
                return q.integer("Type") == 7 && q.integer("TextShow") == mode;
            });
            require(shape != rows.end() && content(*shape) == text, "the current named or custom text survives conversion");
            if (mode == 20 || mode == 21)
                require(shape->target("UserField") == component.child("UserFields").child("UserField", mode - 20),
                    "the destination reopens the intended field relationship");
        }
    };
    check(source);
    check(pcb::read_dip(pcb::write_dip(source)));
    check(pcb::read_asc(pcb::write_asc(source)));
    ConversionReport report;
    const auto reopened = read(pcb::write_dipxml(source, {.diagnostics = {&report}}));
    check(reopened);
    const auto body = reopened.root().child("Board").child("Components").child("Component").child("Pattern");
    require(body.text("Pattern_Manufacturer") == u"Placed maker" && body.text("Datasheet") == u"Placed datasheet"
        && pattern.text("Pattern_Manufacturer") == u"Footprint maker" && pattern.text("Datasheet") == u"Footprint datasheet",
        "DIPXML puts the placement values in its selected template");
    require(std::ranges::any_of(report.notices, [&](const auto& notice) {
        return notice.rule == "placed-pattern-metadata" && notice.severity == Severity::warning
            && notice.paths == std::vector<std::string>{pattern.path()};
    }), "DIPXML reports the independent footprint values it cannot write");
}

void cached_user_field_label_projection() {
    const auto source = read(std::string(R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">)xml")
        + std::string(library) + "<Board/></Source>");
    const auto part_of = [](const Document& document) {
        return document.root().child("Board").child("CacheLib").child("Slots").child("Slot").child("Definition").child("Part");
    };
    auto part = part_of(source);
    auto fields = part.child("UserFields");
    const auto add_field = [&](std::u16string name, double x) {
        return fields.add("UserField", {"ComponentUserField", {
            {"Name", std::move(name)}, {"Value", u"Field value"}, {"Type", 0}, {"Show", 0}, {"Align", 0},
            {"Horz", 0}, {"Vert", 0}, {"X", x}, {"Y", 0.}, {"Angle", 0.}}, {}});
    };
    const auto positioned = add_field(u"Positioned", 2.75);
    (void)add_field(u"Neutral", 0.);

    ConversionReport report;
    const auto expect = [&](bool omits_layout) {
        const auto count = std::ranges::count_if(report.notices, [](const auto& notice) {
            return notice.rule == "cached-label-options";
        });
        require(count == (omits_layout ? 1 : 0), "only omitted nondefault cached label settings warrant a notice");
        if (omits_layout)
            require(std::ranges::any_of(report.notices, [&](const auto& notice) {
                return notice.rule == "cached-label-options" && notice.severity == Severity::warning
                    && notice.paths == std::vector<std::string>{positioned.path()};
            }), "the warning identifies the positioned cached field");
        report.notices.clear();
    };
    const auto check_fields = [&](const Document& reopened, double expected_x) {
        const auto saved = part_of(reopened).child("UserFields");
        const auto field = saved.child("UserField"), neutral = saved.child("UserField", 1);
        require(saved.child_count("UserField") == 2 && field.text("Name") == u"Positioned"
            && field.text("Value") == u"Field value" && near(field.number("X"), expected_x)
            && neutral.text("Name") == u"Neutral" && near(neutral.number("X"), 0.),
            "cached field identity and text survive with the destination's layout options");
    };
    const auto ascii = pcb::write_asc(source, {.version = 53, .diagnostics = {&report}});
    expect(false);
    check_fields(pcb::read_asc(ascii), 2.75);
    const auto binary = pcb::write_dip(source, {.version = 62, .diagnostics = {&report}});
    expect(true);
    check_fields(pcb::read_dip(binary), 0.);
    for (const auto version : {54, 58, 60, 62}) {
        const auto xml = pcb::write_dipxml(source, {.version = version, .diagnostics = {&report}});
        expect(true);
        check_fields(read(xml), 0.);
    }
    require(near(positioned.number("X"), 2.75), "export leaves the authored label setting intact");
}

void cached_symbol_output() {
    const auto input = std::string(R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">)xml")
        + std::string(library) + "<Board/></Source>";
    const auto source = read(input);
    const auto cache_of = [](const Document& document) { return document.root().child("Board").child("CacheLib"); };
    const auto slot = cache_of(source).child("Slots").child("Slot");
    const auto definition = slot.child("Definition"), pattern = definition.child("Pattern");
    const auto pads = pattern.child("Pads");
    auto second_pad = pads.child("Pad", 1);
    second_pad.move_to(pads, "Pad", 0);
    auto secondary = slot.child("Definition", 1);
    secondary.move_to(slot, "Definition", 0);
    auto part = definition.child("Part");
    part.set("PartName", u"Port A");
    part.set("Origin_X", 3.75);
    auto pin = part.child("Pins").child("Pin");
    pin.set("Name", u"Input");
    pin.set("SignalDelay", 2.5);
    auto drawing = part.child("Shapes").child("Shape");
    drawing.set("Locked", true);
    const auto group_y = part.child("Groups").child("pt").number("Y");

    for (const auto revision : {54, 58, 60, 62}) {
        const auto check = [&](const Document& loaded) {
            const auto cache = cache_of(loaded), saved_slot = cache.child("Slots").child("Slot");
            const auto first = saved_slot.child("Definition"), second = saved_slot.child("Definition", 1);
            const auto physical = first.child("Pattern"), pins = first.child("Part").child("Pins");
            const auto restored = pins.child("Pin"), restored_part = first.child("Part");
            const auto group = restored_part.child("Groups").child("pt");
            const auto saved_pads = physical.child("Pads");
            require(saved_slot.text("LibPath") == u"connectors.eli" && saved_slot.text("VariablePath") == u"%projectdir%/connectors.eli"
                && saved_slot.target("PinDefinition") == first && cache.child("Patterns").child_count("Pattern") == 1
                && cache.child("PadStyles").child("PadStyle").text("Name") == u"Spare", "cached resources retain their ownership and paths");
            require(restored.text("Name") == u"Input" && restored_part.text("PartName") == u"Port A"
                && near(restored_part.number("Origin_X"), 3.75) && near(group.number("Y"), group_y)
                && restored.target("Group") == group && restored_part.child("Shapes").child("Shape").target("Group") == group,
                "symbol edits and its group coordinates survive the projection");
            require(restored.number("SignalDelay") == 2.5, "cached pin delay survives every supported XML output");
            require(restored.target("Pad") == saved_pads.child("Pad", 1)
                && second.child("Part").child("Pins").child("Pin").target("Pad") == saved_pads.child("Pad")
                && physical.child("InternalConnections").child("IntCon").target("Pad1") == saved_pads.child("Pad", 1),
                "all variants and internal pairs resolve to the current footprint pad identities");
        };
        const auto xml = pcb::write_dipxml(source, {.version = revision});
        require((xml.find("<Pin Id=\"0\"") != xml.npos) == (revision == 62)
            && xml.find("<Pin Id=\"18\"") == xml.npos && xml.find("<Pin Id=\"5\"") == xml.npos,
            "the current XML profile generates fresh pin positions in each part");
        require((xml.find("<Shape Id=\"0\" Type=\"Line\" Locked=\"Y\"") != xml.npos) == (revision == 62),
            "the current XML profile numbers cached drawings and preserves explicit locks");
        require((xml.find("<Part Id=\"0\"") != xml.npos) == (revision == 62)
            && (xml.find("<Part Id=\"1\"") != xml.npos) == (revision == 62),
            "the current XML profile numbers the cached variants in each component");
        require((xml.find("SignalDelay=\"0\"") == xml.npos) == (revision == 54 || revision == 58),
            "the two legacy PCB XML profiles omit a default cached pin delay");
        require(xml.find("Connected1=\"Pad\" Object1=\"0\"") != std::string::npos,
            "a local pad dimension uses the enclosing footprint's own selector");
        const auto loaded = read(xml);
        check(loaded);
        check(read(pcb::write_dipxml(loaded, {.version = revision})));
    }
    require(slot.child("Definition") == secondary && slot.target("PinDefinition") == definition,
        "save-time ordering leaves the source library and its primary definition unchanged");

    pin.set("Pad", UnresolvedReference{{{"Index", std::int64_t{2}}}});
    ConversionReport report;
    const auto text = pcb::write_dipxml(source, {.diagnostics = {&report}});
    ConversionReport imported;
    const auto restored = cache_of(read(text, Diagnostics{&imported})).child("Slots").child("Slot");
    const auto first = restored.child("Definition"), second = restored.child("Definition", 1);
    const auto saved = first.child("Part").child("Pins").child("Pin");
    require(text.find("PadId=\"2\"") != text.npos
        && !saved.target("Pad") && pin.integer("Number") == 2
        && second.child("Part").child("Pins").child("Pin").target("Pad") == first.child("Pattern").child("Pads").child("Pad")
        && std::ranges::any_of(report.notices, [](const auto& note) { return note.rule == "unresolved-cached-pin"; }),
        "the XML selector does not bind to a different pad after compaction");
    require(std::ranges::any_of(imported.notices, [&](const auto& note) {
        return note.rule == "unavailable-symbol-pin-pad" && note.operation == Operation::import_
            && note.severity == Severity::warning && note.paths == std::vector{saved.path()};
    }), "the import warning identifies the reopened unassigned pin");
}

void cached_classification_output() {
    auto source = read(std::string(R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">)xml")
        + std::string(library) + "<Board/></Source>");
    const auto cache_of = [](const Document& doc) { return doc.root().child("Board").child("CacheLib"); };
    const auto cache = cache_of(source), slot = cache.child("Slots").child("Slot");
    const auto definition = slot.child("Definition");
    auto part = definition.child("Part"), missing_part = slot.child("Definition", 1).child("Part");
    auto pattern = definition.child("Pattern"), missing_pattern = cache.child("Patterns").child("Pattern");
    part.update({{"Component_CategoryName", u"Named symbol"}, {"Component_CategoryIndex", std::int64_t{12}}});
    missing_part.set("Component_CategoryIndex", std::int64_t{0});
    pattern.update({{"Pattern_CategoryName", u"Named footprint"}, {"Pattern_CategoryIndex", std::int64_t{23}}});
    missing_pattern.set("Pattern_CategoryIndex", std::int64_t{0});
    const auto types = pattern.child("Pattern_CategoryTypes");
    auto classified = source.create({"CategoryType", {{"Type", u"Right angle"}, {"TypeIndex", std::int64_t{12}},
        {"SubType", u"Shielded"}, {"SubTypeIndex", std::int64_t{4}}}, {}});
    classified.move_to(types, "CategoryType");
    auto missing_type = source.create({"CategoryType", {{"Type", u""}, {"TypeIndex", std::int64_t{0}},
        {"SubType", u""}, {"SubTypeIndex", std::int64_t{-1}}}, {}});
    missing_type.move_to(types, "CategoryType");
    const auto add_type = [&](std::u16string name, std::int64_t key) {
        return source.create({"CategoryType", {{"Type", std::move(name)}, {"TypeIndex", key},
            {"SubType", u""}, {"SubTypeIndex", std::int64_t{-1}}}, {}}).move_to(types, "CategoryType");
    };
    add_type(u"Without a key", -1);
    add_type(u"Straight", 1);
    add_type(u"Terminal", 8);
    add_type(u"Network", 8);

    for (const auto revision : {54, 58, 60, 62}) {
        const auto verify = [&](const Document& reopened) {
            const auto reopened_cache = cache_of(reopened), selected = reopened_cache.child("Slots").child("Slot");
            const auto reopened_part = selected.child("Definition").child("Part");
            const auto reopened_pattern = selected.child("Definition").child("Pattern");
            const auto reopened_types = reopened_pattern.child("Pattern_CategoryTypes");
            const auto symbols = reopened_cache.child("Categories"), footprints = reopened_cache.child("PatternCategories");
            const auto category = footprints.child("Category", 1), type = category.child("Type");
            require(symbols.child("Category").integer("Index") == 12 && footprints.child("Category").integer("Index") == 23
                && symbols.child("Category", 1).text("Name") == u"Named symbol" && reopened_part.integer("Component_CategoryIndex") == 1
                && category.text("Name") == u"Named footprint" && reopened_pattern.integer("Pattern_CategoryIndex") == 1,
                "new named classifications allocate separately from declared resources and reserved missing keys");
            require(type.text("Name") == u"Right angle" && type.integer("Index") == 12 && type.child("Subtype").text("Name") == u"Shielded"
                && type.child("Subtype").integer("Index") == 4
                && reopened_types.child("CategoryType").integer("TypeIndex") == type.integer("Index")
                && reopened_types.child("CategoryType", 1).integer("TypeIndex") == 0
                && reopened_types.child("CategoryType", 1).text("Type").empty(),
                "nested type keys preserve the named and unavailable selections independently");
            const auto implicit = reopened_types.child("CategoryType", 2).integer("TypeIndex");
            const auto terminal = reopened_types.child("CategoryType", 4).integer("TypeIndex");
            const auto network = reopened_types.child("CategoryType", 5).integer("TypeIndex");
            require(reopened_types.child("CategoryType", 3).integer("TypeIndex") == 1 && implicit > 1
                && terminal != 8 && network != 8 && terminal != network,
                "an earlier unkeyed selection leaves a later explicit key available, and conflicting labels receive distinct keys");
            const auto unavailable = selected.child("Definition", 1).child("Part");
            require(unavailable.integer("Component_CategoryIndex") == 0 && unavailable.text("Component_CategoryName").empty()
                && reopened_cache.child("Patterns").child("Pattern").integer("Pattern_CategoryIndex") == 0
                && reopened_cache.child("Patterns").child("Pattern").text("Pattern_CategoryName").empty(),
                "unavailable keys stay unavailable in the symbol and footprint catalogues");
        };
        const auto reopened = read(pcb::write_dipxml(source, {.version = revision}));
        verify(reopened);
        verify(read(pcb::write_dipxml(reopened, {.version = revision})));
    }
    require(part.integer("Component_CategoryIndex") == 12 && pattern.integer("Pattern_CategoryIndex") == 23
        && cache.child("Categories").child_count("Category") == 1 && cache.child("PatternCategories").child_count("Category") == 1,
        "the destination catalogue leaves current keys and declarations unchanged");
}

void current_cache_selection_order() {
    auto library_source = std::string(library);
    library_source.insert(library_source.find("</Components>"), R"xml(
      <Component Id="9"><Part PartType="Normal"><Name>Independent symbol</Name>
        <Pins><Pin X="0" Y="0" PadId="41"><Name>Supply</Name></Pin></Pins>
        <Pattern Style="P"/>
      </Part></Component>)xml");
    auto source = read(change("<Board>", library_source + "<Board>"));
    auto board = source.root().child("Board");
    const auto slots = board.child("CacheLib").child("Slots");
    auto links = board.child("DesignCache_Links");
    links.child("Link").set("Slot", slots.child("Slot", 1));
    links.child("Link", 1).set("Slot", slots.child("Slot"));

    ConversionReport report;
    const auto save = [&](int version) {
        report.notices.clear();
        return read(pcb::write_dipxml(source, {.version = version, .diagnostics = {&report}}));
    };
    const auto rebuilt_selection = [&] {
        return std::ranges::any_of(report.notices, [](const auto& n) { return n.rule == "library-cache-selection"; });
    };
    const auto first_part = [](const Document& document) {
        return document.root().child("Board").child("CacheLib").child("Slots").child("Slot").child("Definition").child("Part");
    };
    const auto current_xml = pcb::write_dipxml(source, {.version = 62, .diagnostics = {&report}});
    require(current_xml.find("<Component Id=\"0\">") != current_xml.npos
        && current_xml.find("<Component Id=\"1\">") != current_xml.npos
        && current_xml.find("ComponentStyle=") == current_xml.npos,
        "current PCB cache components have ordered IDs and no style names");
    const auto current = read(current_xml);
    const auto part = first_part(current);
    const auto target = part.child("Pins").child("Pin").target("Pad");
    require(part.text("Name") == u"Independent symbol" && !rebuilt_selection()
        && target && target->text("StringNumber") == u"2",
        "current PCB XML keeps the active order and the original pin target");
    require(first_part(read(pcb::write_dipxml(current))).text("Name") == u"Independent symbol",
        "current PCB XML keeps that order on a repeated save");
    require(first_part(save(54)).text("Name") == u"Primary symbol" && rebuilt_selection(),
        "older PCB XML keeps the saved slot order");
    for (const int revision : {54, 58, 60})
        require(pcb::write_dipxml(source, {.version = revision}).find("ComponentStyle=") == std::string::npos,
            "older PCB XML also omits cache component style names");
    require(first_part(source).text("Name") == u"Primary symbol"
        && links.child("Link").target("Slot") == slots.child("Slot", 1),
        "the reorder leaves the source slots and selected links intact");

    links.child("Link", 1).set("Slot", slots.child("Slot", 1));
    require(first_part(save(62)).text("Name") == u"Primary symbol" && rebuilt_selection(),
        "a repeated slot does not displace another owned definition");
    links.child("Link", 1).erase();
    require(first_part(save(62)).text("Name") == u"Primary symbol" && rebuilt_selection(),
        "an incomplete cache selection keeps every definition and reports regeneration");
}

void inline_pattern_classifications() {
    std::string source(library);
    const std::string_view catalogue = "<Categories><Category Number=\"23\"><Name>Packages</Name></Category></Categories>";
    source.erase(source.find(catalogue), catalogue.size());
    const std::string_view category = "<Category Index=\"23\"><Name>Packages</Name></Category>";
    source.replace(source.find(category), category.size(), R"xml(<Category Index="23"><Name>Packages</Name>
      <CategoryTypes><CategoryType><Type Index="11">Terminals</Type><SubType Index="5">Wide</SubType></CategoryType>
        <CategoryType><Type Index="29"/></CategoryType></CategoryTypes></Category>)xml");
    const auto design = read(change("<Board>", source + "<Board>"));
    const auto verify = [](const Document& saved) {
        const auto cache = saved.root().child("Board").child("CacheLib");
        const auto pattern = cache.child("Slots").child("Slot").child("Definition").child("Pattern");
        const auto types = pattern.child("Pattern_CategoryTypes");
        const auto first = types.child("CategoryType"), unresolved = types.child("CategoryType", 1);
        require(pattern.text("Pattern_CategoryName") == u"Packages" && pattern.integer("Pattern_CategoryIndex") == 23
            && first.text("Type") == u"Terminals" && first.integer("TypeIndex") == 11
            && first.text("SubType") == u"Wide" && first.integer("SubTypeIndex") == 5
            && unresolved.text("Type").empty() && unresolved.integer("TypeIndex") == 29,
            "current inline choices retain category, type and subtype keys and names, including unresolved keys");
    };
    verify(design);
    const auto latest = pcb::write_dipxml(design, {.version = 62});
    require(latest.find("<Category Number=\"23\"") == latest.npos
        && latest.find("<Category Index=\"23\"") != latest.npos
        && latest.find("<Category Index=\"12\"") != latest.npos,
        "current DIPXML omits an absent physical catalogue and retains the symbol catalogue");
    const auto reopened = read(latest);
    verify(reopened);
    const auto repeat = pcb::write_dipxml(reopened, {.version = 62});
    require(repeat.find("<Category Number=\"23\"") == repeat.npos,
        "a repeated current save keeps the footprint classifications inline");
    verify(read(repeat));

    const auto earlier = pcb::write_dipxml(design, {.version = 58});
    require(earlier.find("<Category Number=\"23\"") != earlier.npos,
        "the older physical catalogue projection remains available");
    verify(read(earlier));

    const auto classification = [](const Document& doc) {
        return doc.root().child("Board").child("CacheLib").child("Slots").child("Slot").child("Definition")
            .child("Pattern").child("Pattern_CategoryTypes").child("CategoryType");
    };
    auto editable = classification(reopened);
    editable.set("SubTypeIndex", std::int64_t{-1});
    const auto with_allocated_keys = pcb::write_dipxml(reopened, {.version = 62});
    const auto assigned = classification(read(with_allocated_keys));
    require(with_allocated_keys.find("<Category Number=\"23\"") != with_allocated_keys.npos
        && assigned.text("SubType") == u"Wide" && assigned.integer("SubTypeIndex") >= 0,
        "a named unassigned selection is given a usable subtype key");
}

void unnamed_footprint_classification_labels() {
    constexpr std::string_view input = R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">
    <Library Type="DipTrace-ComponentLibrary" Version="5.3.5.1" Units="mm">
      <Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mm">
        <Categories><Category Number="0"><Name>Packages</Name><Types>
          <Type Number="0"><Name>Connector</Name><SubTypes>
            <SubType Number="0"><Name>Wide</Name></SubType>
          </SubTypes></Type>
        </Types></Category></Categories>
        <PadStyles><PadStyle Name="Main" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle></PadStyles>
        <Patterns>
          <Pattern PatternStyle="Blank category" Type="Free">
            <Name>Blank category</Name><DefPad Style="Main"/><Category Index="0"/>
            <Pads><Pad Id="1" Style="Main" X="0" Y="0"><Number>1</Number></Pad></Pads>
          </Pattern>
          <Pattern PatternStyle="Named category" Type="Free">
            <Name>Named category</Name><DefPad Style="Main"/>
            <Category Index="0"><Name>Packages</Name><CategoryTypes>
              <CategoryType><Type Index="0"/><SubType Index="0">Wide</SubType></CategoryType>
              <CategoryType><Type Index="0">Connector</Type><SubType Index="0"/></CategoryType>
            </CategoryTypes></Category>
            <Pads><Pad Id="1" Style="Main" X="0" Y="0"><Number>1</Number></Pad></Pads>
          </Pattern>
        </Patterns>
      </Library>
      <Components>
        <Component><Part><Name>First</Name><Pattern Style="Blank category"/></Part></Component>
        <Component><Part><Name>Second</Name><Pattern Style="Named category"/></Part></Component>
      </Components>
    </Library>
    <Board><Components>
      <Component Id="1" PatternStyle="Blank category"><RefDes>U1</RefDes></Component>
      <Component Id="2" PatternStyle="Named category"><RefDes>U2</RefDes></Component>
    </Components></Board></Source>)xml";

    const auto verify = [](const Document& design) {
        const auto board = design.root().child("Board");
        const auto slots = board.child("CacheLib").child("Slots");
        const auto placed = board.child("Components");
        const auto check = [](const Record& blank, const Record& named) {
            require(blank.text("Pattern_CategoryName").empty() && blank.integer("Pattern_CategoryIndex") == 0,
                "a numeric category alone never supplies a footprint label");
            require(named.text("Pattern_CategoryName") == u"Packages" && named.integer("Pattern_CategoryIndex") == 0,
                "an explicit category label survives");
            const auto children = named.child("Pattern_CategoryTypes");
            const auto type = children.child("CategoryType"), sub = children.child("CategoryType", 1);
            require(type.text("Type").empty() && type.integer("TypeIndex") == 0
                && type.text("SubType") == u"Wide" && type.integer("SubTypeIndex") == 0
                && sub.text("Type") == u"Connector" && sub.integer("TypeIndex") == 0
                && sub.text("SubType").empty() && sub.integer("SubTypeIndex") == 0,
                "a key-only type or subtype stays unnamed while explicit sibling labels survive");
        };
        check(slots.child("Slot").child("Definition").child("Pattern"),
            slots.child("Slot", 1).child("Definition").child("Pattern"));
        check(placed.child("Component").child("Pattern"), placed.child("Component", 1).child("Pattern"));
    };
    const auto source = read(input);
    verify(source);
    for (const int profile : {54, 58, 62}) {
        const auto saved = read(pcb::write_dipxml(source, {.version = profile}));
        verify(saved);
        verify(read(pcb::write_dipxml(saved, {.version = profile})));
    }
}

void rejects_invalid_input() {
    for (const auto& input : {change("<Lay Id=\"91\"", "<Lay Id=\"30\""), change("<LayerStackItem Lay=\"8\"", "<LayerStackItem Lay=\"999\""),
            change("<NonSignal>N", "<NonSignal>False"), change("LayerName=\"Bottom\"", "LayerName=\"Top\""),
            change("NetClass1=\"58\" NetClass2=\"58\"", "NetClass1=\"79\" NetClass2=\"58\""),
            change("NetClass1=\"58\" NetClass2=\"79\"", "NetClass1=\"58\" NetClass2=\"79\" Clearance=\"4\""),
            change("<LayerClearance Id=\"30\"", "<LayerClearance Id=\"91\""),
            change("<LaySize Lay=\"30\"/>", ""), change("Lay=\"0\" SameTraceToTrace", "Lay=\"8\" SameTraceToTrace"),
            change("<DRC AllLayers=\"N\"", "<DRC"), change("CheckCopperPours", "CheckCoperPours"),
            change("Shape Id=\"51\"", "Shape Id=\"23\""), change("LayId=\"8\"", "LayId=\"99\""),
            change("LayId=\"Notes\"", "LayId=\"Other\""), change("Group=\"9\"", "Group=\"12\""),
            change("CopperPour Id=\"38\"", "CopperPour Id=\"37\""), change("CopperPour Id=\"37\" Lay=\"8\"", "CopperPour Id=\"37\" Lay=\"99\""),
            change("<Components/>", "<Components><Component Id=\"1\"/></Components>")}) {
        ConversionReport report;
        try {
            (void)read(input, Diagnostics{&report});
            throw std::runtime_error("invalid PCB XML was accepted");
        } catch (const xml::Error&) {}
        require(!report.notices.empty() && report.notices.back().rule == "import-failed"
            && std::ranges::count_if(report.notices, [](const auto& entry) { return entry.severity == Severity::error; }) == 1,
            "invalid PCB XML reports its failed import");
    }
    try {
        (void)read(change("5.3.5.1", "6.1.0.0"));
        throw std::runtime_error("unsupported PCB XML revision was accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.reason == "version" && error.format == "dipxml", "PCB XML capability error retains its context");
    }
}
} // namespace

int main() {
    try {
        drawing_vertex_elements();
        board_drawing_default_attributes();
        board_settings();
        omitted_class_layer_rules();
        differential_class_routing_fallback();
        board_outline_selection_presence();
        empty_board_collections();
        xml_via_spans();
        xml_class_clearance_presence();
        layer_references();
        xml_copper_layer_defaults();
        design_rules();
        board_drawings();
        board_xml_monospace_style_scope();
        compressed_pour_fills();
        embedded_library();
        cached_supplier_presence();
        empty_pad_contours();
        secondary_footprint_presence();
        cached_literal_pin_pad_keys();
        cached_conversion_diagnostics();
        library_rejects_invalid_input();
        placed_components();
        legacy_placement_default_attributes();
        placed_pad_options();
        implicit_teardrop_defaults();
        static_via_output_with_independent_pad_data();
        static_via_placements();
        static_via_legacy_pad_style_reuse();
        ordinary_legacy_pad_inheritance_notice();
        xml_unset_pad_drills_keep_their_exact_value();
        standalone_object_conversion();
        net_members_and_teardrops();
        net_link_ids_on_output();
        ordinary_traces();
        differential_routes();
        differential_route_output();
        length_rules_and_ratlines();
        design_check_results();
        board_dimensions();
        sheet_grids_and_documentation_tables();
        title_grid_output();
        documentation_table_output();
        placement_hierarchy_and_connections();
        board_xml_output();
        unnamed_main_pad_shape_output();
        explicit_footprint_output();
        shared_placed_footprints();
        shared_top_and_bottom_pad_styles();
        shared_cached_and_placed_footprints();
        placed_footprint_groups();
        named_pad_style_output();
        placed_field_bound_marking_text();
        extended_placed_field_bindings();
        cached_user_field_label_projection();
        cached_symbol_output();
        cached_classification_output();
        inline_pattern_classifications();
        unnamed_footprint_classification_labels();
        current_cache_selection_order();
        rejects_invalid_input();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
