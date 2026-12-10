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
      <Name>Package</Name><Value>Default</Value><DefPad Style="S"/><Category Index="23"/>
      <Groups><Item Id="78" X="5" Y="-6"/></Groups>
      <Pads><Pad Id="17" Style="S" X="10" Y="-20" Group="78"><Number>1</Number></Pad>
        <Pad Id="41" Style="S" X="-10" Y="20"><Number>2</Number></Pad></Pads>
      <Shapes><Shape Id="9" Type="Polyline" Layer="Top Silk" Group="78" PadId="17"><Points>
        <Item X="0" Y="1"/><Item X="2" Y="-1"/></Points></Shape></Shapes>
      <Dimensions><Dimension Id="3" Type="Free" X1="1" Y1="2" X2="3" Y2="4" Connected1="Pad" SubObject1="17"/></Dimensions>
    </Pattern><Pattern PatternStyle="unused" Type="Fiducial"><Name>Independent package</Name><DefPad Style="S"/></Pattern></Patterns>
  </Library>
</Library>)xml";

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

void layer_references() {
    const auto design = read(fixture);
    const auto board = design.root().child("Board"), layers = board.child("Layers"), nets = board.child("Nets");
    const auto plane = layers.child("Layer", 1);
    auto ground = nets.child("Net", 1);
    require(plane.integer("Type") == 1 && near(plane.number("HoleRing"), .762) && plane.target("Net") == ground
        && plane.integer("Number") == 1 && near(ground.number("Width"), 1.143), "XML layer and net keys resolve without numeric truncation");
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
        && top_rule != per_layer.end() && near(top_rule->number("Width"), .762) && near(routing.number("TraceWidth"), .762)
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

void design_rules() {
    const auto design = read(fixture);
    const auto board = design.root().child("Board"), layers = board.child("Layers"), classes = board.child("NetClasses");
    const auto drc = board.child("DRC"), last = board.child("LastDRC");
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
    require(current.find("<CopperPourFillsZ>") != current.npos, "current PCB XML writes compressed fill");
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
        && saved.child("Definition", 1).child("Part").child("Pins").child("Pin").target("Pad") == saved_primary.child("Pattern").child("Pads").child("Pad", 1),
        "DIP projection stores primary first and keeps cross-variant pad links");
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
    const auto category = cache.child("PatternCategories").child("Category");
    require(has("reconstructed-pattern-catalogue", Severity::info)
        && category.integer("Index") == 0 && category.text("Name") == u"Packages",
        "the classified footprint regenerates the same pattern category");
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
    const auto saved = reopened.child("Components").child("Component").child("Pattern");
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
    require(saved_pad.target("Net") == reopened.child("Nets").child("Net") && near(saved_pad.number("X"), 1.25)
        && saved.child("Dimensions").child("Dimension").target("Attachment1") == saved_pad && near(bottom_pad.number("X"), -1.143),
        "DIP output projects the edited pad and its live attachment without affecting other placements");

    source.insert(source.find("</PadStyles>"), R"xml(<PadStyle Name="Mark" Type="Surface"><MainStack Shape="Fiducial" Width="12" Height="24"/></PadStyle>)xml");
    source.insert(source.find("</Pads>"),
        R"xml(<Pad Id="90" Style="Mark" X="100" Y="0"><Number>3</Number></Pad>)xml");
    source.insert(source.find("PatternStyle=\"P\" RefDes=\"J1\""), "ShowFiducials=\"Hide\" ");
    const auto hidden = read(source).root().child("Board").child("Components").child("Component");
    require(near(hidden.number("X"), 7.62) && near(hidden.number("Y"), 6.096)
        && near(hidden.number("RefDes_SilkX"), 3.6576) && near(hidden.child("Pattern").number("Width"), 3.2004),
        "individual fiducial visibility shifts a rotated placement and its fixed markings with the body frame");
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
          <MaskPaste TopMask="By Paste" Segment_Percent="35"><TopSegments/></MaskPaste>
          <CustomSpokes><CustomSpoke Lay="8" Type="1" Spoke="2" Width="3"/><CustomSpoke Type="2" Width="5"/></CustomSpokes>
          <TeardropParams PadVia="2" PadViaWidth="42" SmdLength="12.5"/>
        </Pad>
        <Pad Id="41"><MaskPaste TopMask="Tented"/>
          <TeardropParams PadViaWidth="17" SmdLength="9" TraceLength="6"/>
        </Pad>
      </Pads></Component>
      <Component Id="82" PatternStyle="P" RefDes="J2" Side="Bottom"><Pads>
        <Pad Id="17" DefStyle="Y"><MaskPaste CustomSwell=".5"><BotSegments><Item X1="2" Y1="-1" X2="7" Y2="3"/></BotSegments></MaskPaste></Pad>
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
        && first.number("CustomSwell_New") == -1000. && first.number("CustomShrink_New") == -1000.
        && first.child("PadMask_TopSegments").child_count("pt") == 0 && implicit.child("PadMask_TopSegments").child_count("pt") == 1
        && !first.boolean("Standard") && !implicit.boolean("Standard") && !reflected.boolean("Standard")
        && std::ranges::any_of(report.notices, [](const auto& n) { return n.rule == "pad-default-status" && n.severity == Severity::info; }),
        "partial mask overrides keep unrelated settings and normalize contradictory inheritance");
    const auto segment = reflected.child("PadMask_BotSegments").child("pt");
    require(near(reflected.number("CustomSwell_New"), .0381) && near(segment.number("X1"), -.5334) && near(segment.number("X2"), -.1524)
        && near(segment.number("Y1"), .0762) && near(segment.number("Y2"), -.2286), "bottom-side paste rectangles keep their reflected horizontal intervals");
    require(first.child("TeardropParams").number("PadViaWidth") == 42. && first.child("TeardropParams").number("SmdLength") == 12.5
        && board.child("Nets").child("Net").child("TeardropParams").number("TraceLength") == 80.,
        "pad and net teardrop percentages are independent of display units");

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
    require(generated.find("PatternStyle=\"BoardFootprint0\"") == generated.npos
        && std::ranges::none_of(generated_report.notices, [](const auto& item) { return item.rule == "xml-via-pad-data"; }),
        "equivalent generated via terminal label uses the implicit XML representation");
    require(generated.find("<RefDesMarking>") == generated.npos && generated.find("<NameMarking>") == generated.npos
        && component.integer("RefDes_SilkShow") == 2, "implicit via omits its reconstructed default markings without changing the source");
    component.set("RefDes_SilkAngle", .125);
    const auto authored = pcb::write_dipxml(document);
    const auto authored_via = read(authored).root().child("Board").child("Components").child("Component");
    require(authored.find("<RefDesMarking>") != authored.npos && authored.find("<NameMarking>") == authored.npos
        && authored_via.number("RefDes_SilkAngle") == .125 && authored_via.integer("RefDes_SilkShow") == 2,
        "an independently supplied hidden via marking still round trips");
    pad.update({{"Name", u"Local via label"}, {"StringNumber", u"1"}});
    ConversionReport report;
    const auto text = pcb::write_dipxml(document, {.diagnostics = {&report}});
    require(text.find("PatternStyle=\"BoardFootprint0\"") == text.npos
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
    hole_pattern.set("OriginX", 3.);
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
    require(xml.find("<Component Id=\"0\" Type=\"14\"") != std::string::npos
        && xml.find("<Component Id=\"1\" Type=\"15\"") != std::string::npos,
        "DIPXML writes the projected standalone types before import.");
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
            && near(mount_pattern.child("Holes").child("Hole").number("HoleDiam"), 1.)
            && mount.integer("RefDes_SilkShow") == 2 && mount.child("UserFields").child("UserField").integer("AssyShow") == 2,
            "A lone mounting hole keeps its physical geometry and initializes standalone marking choices.");
        require(placements.child("Component", 2).child("Pattern").integer("Type") == 0,
            "Two physical terminals release an incompatible standalone pad kind.");
        reopened.validate();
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
            return read(pcb::write_dipxml(current, {.version = revision, .units = LengthUnit::inch,
                .diagnostics = Diagnostics{report}}));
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

    const auto malformed = [&](std::string_view old, std::string_view corrected) {
        auto changed = input;
        changed.replace(changed.find(old), old.size(), corrected);
        try {
            (void)read(changed);
            throw std::runtime_error("contradictory XML placement links were accepted");
        } catch (const xml::Error&) {}
    };
    malformed("<Item>901</Item>", "<Item>900</Item>");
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
        && output.find("<TraceClearance>") == output.npos, "class rules, inherited pair clearance and routing selections survive projection");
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

void explicit_footprint_output() {
    auto source = read(placed_output_control);
    const auto board = source.root().child("Board");
    const auto component = board.child("Components").child("Component"), pattern = component.child("Pattern");
    const auto pads = pattern.child("Pads");
    auto target = pads.child("Pad");
    target.move_to(pads, "Pad", 1);
    require(target.ordinal() == 1 && target.integer("Id") == 19, "the pad moves while retaining its key");
    target.set("X", target.number("X") + 2.7);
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
        const auto restored = read(result).root().child("Board");
        const auto saved = restored.child("Components").child("Component"), footprint = saved.child("Pattern");
        const auto pad = footprint.child("Pads").child("Pad", 1);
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
    collision.replace(collision.find("Name=\"P\""), 8, "Name=\"Pad0\"");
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
        require(output.find("Style=\"Pad0_\"") != std::string::npos,
            "generated pad keys avoid declared cache names");
        const auto saved = read(output);
        const auto independent = styles_of(saved);
        require(independent.child_count("PadStyle") == 2 && independent.child("PadStyle").text("Name") == u"Spare & \u03a9"
            && independent.child("PadStyle", 1).text("Name") == u"Pad0"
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
            require(restored.target("Pad") == saved_pads.child("Pad", 1)
                && second.child("Part").child("Pins").child("Pin").target("Pad") == saved_pads.child("Pad")
                && physical.child("InternalConnections").child("IntCon").target("Pad1") == saved_pads.child("Pad", 1),
                "all variants and internal pairs resolve to the current footprint pad identities");
        };
        const auto xml = pcb::write_dipxml(source, {.version = revision});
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
    const auto restored = cache_of(read(text)).child("Slots").child("Slot");
    const auto first = restored.child("Definition"), second = restored.child("Definition", 1);
    const auto saved = first.child("Part").child("Pins").child("Pin");
    require(text.find("PadId=\"2\"") != text.npos
        && !saved.target("Pad") && pin.integer("Number") == 2
        && second.child("Part").child("Pins").child("Pin").target("Pad") == first.child("Pattern").child("Pads").child("Pad")
        && std::ranges::any_of(report.notices, [](const auto& note) { return note.rule == "unresolved-cached-pin"; }),
        "the XML selector does not bind to a different pad after compaction");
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
            require(type.text("Name") == u"Right angle" && type.integer("Index") == 1 && type.child("Subtype").text("Name") == u"Shielded"
                && reopened_types.child("CategoryType").integer("TypeIndex") == type.integer("Index")
                && reopened_types.child("CategoryType", 1).integer("TypeIndex") == 0
                && reopened_types.child("CategoryType", 1).text("Type").empty(),
                "nested type keys preserve the named and unavailable selections independently");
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
        board_settings();
        layer_references();
        design_rules();
        board_drawings();
        compressed_pour_fills();
        embedded_library();
        cached_conversion_diagnostics();
        library_rejects_invalid_input();
        placed_components();
        placed_pad_options();
        static_via_output_with_independent_pad_data();
        static_via_placements();
        standalone_object_conversion();
        net_members_and_teardrops();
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
        explicit_footprint_output();
        placed_footprint_groups();
        named_pad_style_output();
        cached_symbol_output();
        cached_classification_output();
        rejects_invalid_input();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
