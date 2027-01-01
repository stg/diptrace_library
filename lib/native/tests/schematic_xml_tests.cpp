#include <diptrace/design_geometry.hpp>
#include <diptrace/schematic.hpp>
#include <diptrace/wire.hpp>

#include "../src/schematic_schema.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <sstream>

namespace {
using namespace diptrace;

constexpr std::string_view input = R"xml(<?xml version="1.0" encoding="utf-8"?>
<Source Type="DipTrace-Schematic" Version="5.3.5.1" Units="mm">
 <Schematic>
  <Shapes>
   <Shape Id="792" Sheet="3" Group="71" Type="Text" NetId="19" FontSize="8" FontSizeFloat="8.125" FontColor="11"
          FontWidth="0.75" FontMono="Y" HorzAlign="Right" VertAlign="Top" TextAlign="Left" Angle="1.5707963267948966">
    <Points><Point X="7" Y="-8"/><Point X="19" Y="-16"/></Points><FontName>Vector labels</FontName>
    <TextLines><TextLine>Clock &amp; phase</TextLine><TextLine/><TextLine>Shield</TextLine></TextLines>
   </Shape>
   <Shape Sheet="3" Type="Text" BusId="83"><Points><Point X="3" Y="0"/></Points></Shape>
   <Shape Sheet="12" Type="Picture" PictureWidth="12.5" PictureHeight="6" PictureTransparent="0.25"
          PictureProportions="Y" PictureFlipped="Y" Locked="Y">
    <PictureFile><Path>Images/Board plan.bmp</Path><Var>%projectdir%/Images/Board plan.bmp</Var></PictureFile>
    <Points><Point X="0" Y="0"/></Points>
   </Shape>
   <Shape Sheet="3" Type="Polyline" Color="42" LineWidth="0.125" Selected="Y">
    <Points><Point X="0" Y="0"/><Point X="4" Y="-2"/><Point X="4" Y="-3"/></Points>
   </Shape>
  </Shapes>
  <Buses><Bus Id="82"><Name>Control bus</Name><Nets><Net NetId="19" ConnectionNumber="4"/>
   <Net NetId="21" ConnectionNumber="8"/></Nets><Wires>
   <Wire Id="10" Sheet="3" Connected1="Bus Connector" Object1="4"><Points>
    <Point X="6" Y="-6" Dir="-1"/><Point X="6" Y="0" Dir="1"/>
   </Points></Wire>
   <Wire Id="20" Sheet="3" Connected1="Bus Wire" Object1="10" SubObject1="1" Bus1="82"><Points>
    <Point X="6" Y="-4" Dir="-1"/><Point X="12" Y="-4" Dir="0"/>
   </Points></Wire>
  </Wires></Bus>
   <Bus Id="83"><Name>Labelled</Name><Wires><Wire Sheet="3"><Points><Point X="3" Y="0"/></Points></Wire></Wires></Bus>
   <Bus Id="84"><Name>Cancelled</Name><Wires><Wire Sheet="3"><Points><Point X="3" Y="0"/></Points></Wire></Wires></Bus>
  </Buses>
  <BusConnectors><BusConnector Id="4" Sheet="3" X="6" Y="-6" Connected="Y"><Name>Port</Name></BusConnector></BusConnectors>
  <DifferentialPairs><DifferentialPair Id="9" PosNet="19" NegNet="21" NetClass="9007199254740993">
   <Name>Signals</Name></DifferentialPair></DifferentialPairs>
  <ProjectLibs Sorted="Y"><Folders><Folder><Path>Components/Local</Path><Var>%projectdir%/Components/Local</Var></Folder></Folders>
   <Libs><Lib><Path>Libraries/Connectors.eli</Path></Lib></Libs></ProjectLibs>
  <Tables><Table Id="33" Sheet="3" Group="71" X1="5" Y1="-2" X2="9" Y2="-7" Orientation="90" CellWidth="4" CellHeight="5"
    FontSize="7" FontSizeFloat="7.5" FontWidth="0.5" TextAlign="Center" Selected="Y" Locked="Y">
   <Name>Pin list</Name><ColWidths><Item>4</Item></ColWidths><RowHeights><Item>5</Item></RowHeights>
   <Cells><Cell><Cell X2="4" Y2="-5" FontWidth="0.75" FontMono="Y" TextAlign="Right"><TextLines>
     <TextLine>Input</TextLine><TextLine/><TextLine>Clock</TextLine><TextLine>   </TextLine>
   </TextLines></Cell></Cell></Cells>
  </Table></Tables>
  <SheetSettings>
   <DisplayTitles>Y</DisplayTitles><DisplaySheet>N</DisplaySheet><ActiveSheet>1</ActiveSheet>
   <Sheets>
    <Sheet><Id>12</Id><Name>Controls</Name><Type>Normal</Type></Sheet>
    <Sheet><Id>3</Id><Name>Block &#937;</Name><Type>Hierarchy Block</Type><BlockId>429496</BlockId>
     <XPos>2</XPos><YPos>-3</YPos><Scale>1.25</Scale><SheetWidth>210</SheetWidth><SheetHeight>297</SheetHeight>
     <LeftMargin>1</LeftMargin><TopMargin>2</TopMargin><RightMargin>3</RightMargin><BottomMargin>4</BottomMargin>
     <BorderZones><Visible>Y</Visible><Border>Y</Border><HorzZones>8</HorzZones><VertZones>9</VertZones>
      <Standard>0</Standard><FontName>Vector labels</FontName><FontSize>6</FontSize><FontSizeFloat>6.5</FontSizeFloat>
      <FontLineWidth>-2</FontLineWidth><HorzBorderSize>3</HorzBorderSize><VertBorderSize>5</VertBorderSize></BorderZones>
     <TopLeftBlock Width="25" Height="4"><Name>Project title</Name>
       <Cells><Item><Item FieldId="9007199254740993" TopLine="Y" RightLine="Y"/></Item>
              <Item><Item FieldId="-1" BottomLine="Y"/></Item></Cells>
       <Fields><Field Id="9007199254740992" TextShow="Sheet"/><Field Id="9007199254740993" TextShow="File" TextAlign="Center"
                     FontSize="8" FontSizeFloat="8.25" FontWidth="0.25" FontColor="4" X2="25" Y2="-4">
         <FontName>Vector labels</FontName><TextLines><TextLine>Product</TextLine><TextLine>  </TextLine></TextLines>
       </Field></Fields>
       <ColumnWidths><Item>10</Item><Item>15</Item></ColumnWidths><RowHeights><Item>4</Item></RowHeights>
     </TopLeftBlock>
    </Sheet>
   </Sheets>
  </SheetSettings>
  <Settings>
   <Markings><FontVector>Y</FontVector><FontSize>2</FontSize><FontSizeFloat>2.5</FontSizeFloat><FontWidth>0.25</FontWidth>
    <FontScale>1</FontScale><FontMono>Y</FontMono><UsePartFontColor>Y</UsePartFontColor><FontColor>11</FontColor>
    <RefDesGlobal Show="Show" ShowPart="Common" Align="Left"/><NameGlobal Show="Hide" ShowPart="Hide" Align="Auto"/>
    <ValueGlobal Show="Show" Align="Auto"/><ManufacturerGlobal/><DatasheetGlobal/>
    <AddFieldsGlobal><AddField Show="Show" Align="Right"><Name>Test ID</Name><Value>testid</Value></AddField></AddFieldsGlobal>
   </Markings>
   <Grid><Visible>N</Visible><Snap>Y</Snap><Size>0.5</Size></Grid>
   <Origin><Visible>Y</Visible><AxisColor>42</AxisColor><X>2</X><Y>3</Y></Origin>
   <LineWidth><Wire>0.125</Wire><NodeSize>0.25</NodeSize><Bus>0.5</Bus><Table>0.25</Table><Titles>0.125</Titles></LineWidth>
   <BusConnections><Show>Number</Show><Position>Below</Position><FontSize>6</FontSize><FontSizeFloat>6.25</FontSizeFloat></BusConnections>
   <PinNumbers Visible="N" Font="6" FontSizeFloat="6.5"/><NetName FontSize="4" FontSizeFloat="4.5"/>
   <HidePower>Y</HidePower><ProjectDir>Design root</ProjectDir>
  </Settings>
  <ERC CheckSinglePin="N"><VCCTemplate>VDD</VCCTemplate><GNDTemplate>VSS</GNDTemplate></ERC>
  <NetClasses>
   <NetClass Id="1"><Name>Default</Name></NetClass>
   <NetClass Id="9007199254740993" UpdateId="42" Type="Differential Pair" Width="0.25" DifClearance="0.5" Phase="0"><Name>Pair</Name></NetClass>
  </NetClasses>
  <Nets>
   <Net Id="19" NetClass="9007199254740993" HiddenId="751" WireColor="45" CustomColor="Y" Global="Y">
    <Name>Clock</Name><Wires>
     <Wire Id="80" Sheet="3" Group="71" HiddenPower="Y" CanUnhide="Y" Arrows="Forward"><Points>
      <Point X="0" Y="0" Dir="-1"/><Point X="12" Y="0" Dir="0"/>
     </Points></Wire>
     <Wire Id="2" Sheet="3" Group="71" Connected1="Wire" Object1="80" SubObject1="1" Bus1="19"
       Connected2="Bus" Object2="10" SubObject2="1" Bus2="82"><Points>
      <Point X="6" Y="0" Dir="-1"/><Point X="6" Y="-3" Dir="1"/>
     </Points></Wire>
    </Wires>
   </Net>
   <Net Id="21" NetClass="1"><Name>Return</Name><Wires><Wire Id="80" Sheet="-1"><Points>
    <Point X="0" Y="1" Dir="-1"/><Point X="4" Y="1" Dir="0"/>
   </Points></Wire></Wires></Net>
  </Nets>
  <Components/>
  <Groups><Group Id="31" Enabled="N"/><Group Id="71" Selected="Y"/></Groups>
  <Simulator Type="Small-Signal AC" GndNetId="21"><Signals><Signal Id="19" Type="Voltage" Visible="Y">
   <DisplayName>Clock voltage</DisplayName></Signal></Signals><SmallSignalAC><Variation>dec</Variation><NumberOfPoints>10</NumberOfPoints>
   <Item>1k</Item><Item>10k</Item><Item>extra</Item></SmallSignalAC><OptionsDC Iteration="15"><MinConductance>2p</MinConductance></OptionsDC>
  </Simulator>
 </Schematic>
 <Library Type="DipTrace-ComponentLibrary" Version="5.3.5.1" Units="mm">
  <Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mm"><PadStyles/><Patterns/></Library><Components/>
 </Library>
</Source>)xml";

Document read(std::string_view text, const Diagnostics& diagnostics = {}) {
    return schematic::read_dchxml(text, {diagnostics});
}

void check(bool value, const char* description) {
    if (!value) throw std::runtime_error(description);
}

void check_layout_and_settings() {
    ConversionReport report;
    auto doc = read(input, {&report});
    auto design = doc.root().child("Schematic");
    const auto settings = design.child("Settings");
    const auto pages = design.child("Pages");
    auto block = pages.child("Page", 1);
    check(design.target("ActivePage") == block && doc.root().number("Scale") == 125.
        && doc.root().number("Xpos") == 6. && doc.root().number("Ypos") == 9., "active sheet uses order and supplies the viewport");
    check(block.text("Name") == u"Block \u03a9" && block.integer("PageType") == 1 && block.integer("PageHiddenId") == 429496
        && block.number("PageWidth") == 630. && block.number("FBottom") == 12. && block.number("ZoneFontSize") == 6.5
        && block.number("FontLineWidth") == -2. && block.number("HorzZoneBorder") == 9., "sheet geometry, font and hierarchy settings");
    check(settings.boolean("DisplayTitles") && !settings.boolean("DisplaySheet") && !settings.boolean("ERC_SinglePin")
        && settings.text("ERC_VCCTemplate") == u"VDD" && settings.number("GridSize") == 1.5
        && settings.number("PartFontSize") == 2.5 && settings.boolean("PartFontMono") && design.number("PartFontWidth") == .75
        && design.number("OriginY") == -9. && settings.number("WireLineWidth") == .375 && settings.boolean("BusConBelow")
        && settings.number("BusConnectionFont") == 6.25 && settings.number("PinNumberFont") == 6.5
        && settings.number("NetNameFontSize") == 4.5, "display, ERC, marking and font settings");
    const auto labels = design.child("ShowUserfield_Global").child("pt");
    check(labels.text("Name") == u"Test ID" && labels.integer("Align") == 5 && std::get<Tuple>(design.get("ShowRefDes_Global"))
        == Tuple{std::int64_t{1}, std::int64_t{0}, std::int64_t{4}}, "global markings and user-field choices");
    const auto classes = design.child("NetClasses");
    const auto normal = classes.child("NetClass");
    const auto pair = classes.child("NetClass", 1);
    check(pair.text("Name") == u"Pair" && pair.integer("UpdateId") == 42 && pair.number("Clearance") == -1.
        && pair.number("Width") == .75, "net-class order, persistent update ID and inherited dimensions");
    check(normal.number("Phase") == 6. && normal.number("Tolerance") == 6.
        && pair.number("Phase") == 0. && pair.number("Tolerance") == 6.
        && pair.number("MaxUncoupledLength") == 30. && pair.number("Phase_ErrorLength") == 30.,
        "omitted net-class limits use shared-unit defaults and explicit zero wins");
    check(design.child("ProjectLibs_Folders").child("Folder").text("VariablePath") == u"%projectdir%/Components/Local"
        && design.child("ProjectLibs_Libs").child("Lib").text("VariablePath") == u"Libraries/Connectors.eli", "project paths follow explicit and literal aliases");
    check(design.text("ProjectLibs_Name") == u"Project Libraries" && design.integer("ProjectLibs_Type") == 2
        && design.integer("ProjectLibs_Content") == 0 && design.boolean("ProjectLibs_Sorted"),
        "XML project search paths use the project-specific catalogue");
    const auto sim = design.child("ssimulator");
    check(sim.integer("tp") == 1 && sim.child("sim_ac").text("StartFrequency") == u"1k"
        && sim.child("sim_ac").child("Item").text("Value") == u"extra"
        && sim.child("OptionsDC").integer("Iteration") == 15 && sim.child("OptionsDC").text("MinConductance") == u"2p",
        "simulator expressions and option types");

    const auto title = block.child("TitleBlocks").child("TitleBlock", 3);
    const auto title_cells = title.child("Cells");
    const auto title_cell = title_cells.child("Cell");
    const auto contents = title.child("Contents");
    auto field = contents.child("Content", 1);
    check(title.text("Name") == u"Project title" && title.number("Width") == 75.
        && title.child("ColWidths").child("pt", 1).number("Width") == 45.
        && title_cell.target("TitleFieldRef") == field && title_cell.integer("FieldId") == 1
        && title_cells.child("Cell", 1).integer("Column") == 1 && !title_cells.child("Cell", 1).target("TitleFieldRef")
        && std::get<Tuple>(title_cell.get("Edges")) == Tuple{true, false, false, true}, "title axes, edges and field references");
    check(field.text("Text") == u"Product" && field.integer("FontType") == 2 && field.number("FontSize") == 8.25
        && field.number("FontWidth") == .75 && std::get<Tuple>(field.get("Placement")) == Tuple{0., 0., 75., 12.},
        "title placement, current font size and normalized multiline text");
    field.move_to(contents, "Content", 0);
    field.set("Text", u"Revised product");
    check(title_cell.integer("FieldId") == 0 && title_cell.target("TitleFieldRef") == field,
        "reordering title fields follows identity");

    const auto table = design.child("Tables").child("Table");
    const auto table_cell = table.child("Cells").child("Cell");
    auto groups = design.child("Groups");
    auto group = groups.child("Group", 1);
    check(table.target("Sheet") == block && table.target("GroupRef") == group && table.integer("Group") == 1
        && table.integer("Orientation") == 1 && table.boolean("Locked") && table.number("DefFontSize") == 7.5
        && table.number("DefFontWidth") == .5 && table.number("DefCellWidth") == 12. && table.number("Y2") == 21.,
        "table references, geometry and base font");
    check(table_cell.text("Text") == u"Input\n\nClock" && table_cell.number("FontWidth") == .75
        && table_cell.boolean("FontMono") && table_cell.integer("Align") == 2 && table_cell.number("Y2") == 15.,
        "table normalizes trailing blanks while preserving empty interior lines");
    group.move_to(groups, "Group", 0);
    check(table.integer("Group") == 0 && table.target("GroupRef") == group, "table follows group reordering");

    const auto nets = design.child("Nets");
    const auto clock = nets.child("Net");
    auto ground = nets.child("Net", 1);
    const auto routes = clock.child("Lines");
    const auto trunk = routes.child("Line");
    const auto branch = routes.child("Line", 1);
    const auto bus = design.child("Buses").child("Bus");
    const auto bus_routes = bus.child("Lines");
    const auto spine = bus_routes.child("Line");
    const auto connector = design.child("PageConnectors").child("PageConnector");
    const auto diff = design.child("DifferentialPairs").child("DifferentialPair");
    check(trunk.integer("Region") == -1 && spine.integer("Region") == -1
        && bus.integer("Region") == -1 && connector.integer("Region") == -1,
        "DCHXML initializes all routing and connector regions as unassigned");
    check(clock.target("Class") == pair && clock.integer("HiddenId") == 751 && trunk.target("Sheet") == block
        && trunk.target("GroupRef") == group && trunk.integer("Arrows") == 1 && trunk.boolean("Hidden")
        && trunk.boolean("CanUnhide") && !ground.child("Lines").child("Line").target("Sheet"), "net flags and sheet/group selections");
    check(branch.target("Endpoint1") == trunk.child("Points").child("pt", 1)
        && branch.target("SegmentStart1") == trunk.child("Points").child("pt")
        && branch.target("Endpoint2") == spine.child("Points").child("pt", 1)
        && bus_routes.child("Line", 1).target("Endpoint1") == spine.child("Points").child("pt", 1)
        && spine.target("Endpoint1") == connector && connector.target("Bus") == bus, "local and cross-bus route selectors");
    check(diff.target("PositiveNet") == clock && diff.target("NegativeNet") == ground && diff.target("Class") == pair
        && bus.child("Nets").child("pt").target("Net") == clock && bus.child("Numbers").child("pt").integer("Number") == 4
        && sim.target("GroundNet") == ground && sim.child("signals").child("signal").target("SignalTarget") == clock,
        "differential pair, bus member and simulator identities");
    ground.move_to(nets, "Net", 0);
    check(diff.integer("PosNet") == 1 && sim.integer("gndnum") == 0
        && bus.child("Nets").child("pt").integer("NetIndex") == 1, "electrical references follow net reorder");

    const auto drawings = design.child("Shapes");
    const auto label = drawings.child("Shape");
    const auto anchor = label.child("Points_New");
    const auto lines = label.child("TextLine");
    check(label.target("NetLabelTarget") == clock && label.integer("RelatedNet") == 1
        && label.target("Sheet") == block && label.target("GroupRef") == group && anchor.child_count("pt") == 1
        && anchor.child("pt").number("X") == 21. && anchor.child("pt").number("Y") == 24.
        && label.number("FontSize") == 8.125 && label.boolean("FontMono") && label.number("FontWidth") == .75
        && label.integer("TextVert") == -1 && label.integer("TextAlign") == -1
        && lines.child_count("pt") == 3 && lines.child("pt").text("Text") == u"Clock & phase"
        && lines.child("pt", 1).text("Text").empty(), "sheet text anchor, font and resolved label");
    const auto buses = design.child("Buses");
    const auto kept = buses.child("Bus", 1);
    check(buses.child_count("Bus") == 2 && kept.text("Name") == u"Labelled"
        && drawings.child("Shape", 1).target("BusLabelTarget") == kept,
        "a bus label keeps its target before cancelled one-point routes are removed");
    const auto picture = drawings.child("Shape", 2);
    check(picture.target("Sheet") == pages.child("Page") && picture.boolean("PictureFlipped")
        && picture.boolean("Picture_Proportions") && picture.number("Picture_Width") == 37.5
        && picture.number("Picture_Height") == 18. && picture.number("Picture_Transparent") == .25
        && picture.text("Picture_File") == u"Images/Board plan.bmp"
        && picture.text("Picture_File_Variable") == u"%projectdir%/Images/Board plan.bmp", "sheet picture facts");
    const auto polyline = drawings.child("Shape", 3);
    check(polyline.integer("Type") == 8 && polyline.boolean("Selected") && polyline.integer("Color") == 42
        && polyline.number("PenWidth") == .375 && polyline.child("Points_New").child_count("pt") == 3,
        "physical shape retains every vertex and converted stroke");
    bool anchor_notice = false;
    for (const auto& notice : report.notices)
        if (notice.rule == "sheet-text-anchor" && notice.severity == Severity::info) anchor_notice = true;
    check(anchor_notice, "text anchor normalization is reported");

    block.move_to(pages, "Page", 0);
    block.set("Name", u"Power section");
    const auto saved = schematic::read_dch(schematic::write_dch(doc, {52, {}})).root().child("Schematic");
    const auto saved_page = saved.child("Pages").child("Page");
    check(saved.target("ActivePage") == saved_page && saved_page.text("Name") == u"Power section"
        && saved_page.integer("PageHiddenId") == 429496 && saved.child("ssimulator").child("sim_ac").text("StopFrequency") == u"10k",
        "data imported from XML can be edited and saved through the DCH adapter");
    const auto saved_title = saved_page.child("TitleBlocks").child("TitleBlock", 3);
    const auto saved_field = saved_title.child("Contents").child("Content");
    const auto saved_table = saved.child("Tables").child("Table");
    check(saved_title.child("Cells").child("Cell").target("TitleFieldRef") == saved_field
        && saved_field.text("Text") == u"Revised product" && saved_table.target("Sheet") == saved_page
        && saved_table.target("GroupRef") == saved.child("Groups").child("Group")
        && saved_table.child("Cells").child("Cell").text("Text") == u"Input\n\nClock",
        "title edits and table locations survive saving and reopening");
    const auto saved_clock = saved.child("Nets").child("Net", 1);
    const auto saved_bus = saved.child("Buses").child("Bus");
    check(saved_clock.text("Name") == u"Clock" && saved.child("DifferentialPairs").child("DifferentialPair").target("PositiveNet") == saved_clock
        && saved_bus.child("Nets").child("pt").target("Net") == saved_clock
        && saved_clock.child("Lines").child("Line", 1).target("Endpoint2") == saved_bus.child("Lines").child("Line").child("Points").child("pt", 1),
        "electrical links survive saving and reopening");
    check(saved_clock.child("Lines").child("Line").integer("Region") == -1
        && saved_bus.child("Lines").child("Line").integer("Region") == -1 && saved_bus.integer("Region") == -1
        && saved.child("PageConnectors").child("PageConnector").integer("Region") == -1,
        "DCH saves the initialized region values");
    const auto saved_shapes = saved.child("Shapes");
    check(saved_shapes.child("Shape").target("NetLabelTarget") == saved_clock
        && saved_shapes.child("Shape").target("Sheet") == saved_page
        && saved_shapes.child("Shape", 1).target("BusLabelTarget") == saved.child("Buses").child("Bus", 1)
        && saved_shapes.child("Shape", 2).boolean("PictureFlipped"), "sheet drawings preserve labels and picture orientation on reopen");
}

std::string embedded_pattern_source() {
    std::string source(input);
    constexpr std::string_view empty = "<PadStyles/><Patterns/>";
    source.replace(source.find(empty), empty.size(), R"xml(
    <Categories><Category Number="41"><Name>Connectors</Name></Category></Categories>
    <Patterns>
      <Pattern PatternStyle="Footprint A" Width="12" Height="7" Mounting="SMD">
        <Name>Sensor package</Name><DefPad Style="Main"/><Origin X="2" Y="-1"/>
        <Pads><Pad Id="0" Style="Main" X="5" Y="-2" Group="17"><Number>A1</Number></Pad>
          <Pad Id="9007199254740993" Style="Main" X="7" Y="-2" Side="Bottom"><Number>B1</Number></Pad></Pads>
        <Groups><Item Id="17" X="1" Y="-2"/></Groups>
        <Shapes><Shape Id="29" Type="Line" PadId="0"><Points><Point X="2" Y="-2"/><Point X="5" Y="-2"/></Points></Shape></Shapes>
        <Holes><Hole Id="13" X="3" Y="-4" Diam="1.25" HoleDiam="1"/></Holes>
        <Dimensions><Dimension Id="71" Connected1="Pad" SubObject1="9007199254740993" Point1="0"
          Connected2="Hole" SubObject2="13" Point2="0" FontWidth="0.25"/></Dimensions>
        <Category Index="41"/>
      </Pattern>
    </Patterns>
    <PadStyles>
      <PadStyle Name="Main" Type="Surface"><MainStack Shape="rectangle" Width="1.5" Height="2"/></PadStyle>
      <PadStyle Name="Spare" Type="Through" Hole=".5"><MainStack Shape="Ellipse" Width="1.75" Height="1.75"/></PadStyle>
      <PadStyle Name="Another"><MainStack Shape="Ellipse" Width="2" Height="2"/></PadStyle>
    </PadStyles>)xml");
    const auto body = source.find("</Library><Components/>");
    source.insert(body + std::string_view("</Library>").size(),
        "<Categories><Category Index=\"24\"><Name>Symbols</Name></Category></Categories>"
        "<SubFolders><Item>Control parts</Item></SubFolders>");
    return source;
}

void check_embedded_pattern_library() {
    const auto document = read(embedded_pattern_source());
    const auto cache = document.root().child("Schematic").child("CacheLib");
    const auto pattern = cache.child("Patterns").child("Pattern");
    const auto pads = pattern.child("Pads");
    auto pad = pads.child("Pad", 1);
    const auto other = pads.child("Pad", 2);
    const auto group = pattern.child("Pattern_Groups").child("pt");
    const auto drawing = pattern.child("Shapes").child("Shape", 1);
    const auto holes = pattern.child("Holes");
    const auto dim = pattern.child("Dimensions").child("Dimension");
    check(cache.child("Categories").child("Category").text("Name") == u"Symbols"
        && cache.child("Subfolders").child("Folder").text("Name") == u"Control parts"
        && cache.child("PatternCategories").child("Category").text("Name") == u"Connectors"
        && pattern.text("Pattern_CategoryName") == u"Connectors", "embedded catalogue and subfolder ownership");
    check(pattern.text("Name") == u"Sensor package" && pattern.number("Width") == 17.25
        && pattern.number("Height") == 10.875 && pattern.number("OriginX") == 6.
        && pads.child_count("Pad") == 4 && pad.number("X") == 15. && pad.number("Y") == 6.
        && pad.follows_ordinal("Number_New") && pad.number("PadWidth_New") == 4.5 && pad.boolean("Standard")
        && pad.target("GroupRef") == group && group.number("X") == 3. && group.number("Y") == 6.
        && other.boolean("Sided") && other.integer("Id") == 9007199254740993,
        "DCHXML measures the saved pads, outline and hole without changing their positions");
    for (const auto i : {0, 3}) {
        const auto boundary = pads.child("Pad", i);
        check(boundary.integer("Number_New") == -1 && boundary.boolean("Standard")
            && boundary.number("PadWidth_New") == -1. && boundary.number("PadHeight_New") == -1.
            && boundary.number("PadHole") == -1. && boundary.number("PadHoleH") == -1.,
            "DCHXML initializes both reserved pad rows with cleared values");
    }
    check(pattern.number("PadHole") == -1. && pattern.number("PadHoleH") == -1.
        && pad.number("PadHole") == -1. && pad.number("PadHoleH") == -1.
        && cache.child("PadStyles").child("PadStyle").number("PadHoleH") == 1.5,
        "omitted surface drills use the shared-unit sentinel and round through heights inherit the diameter");
    auto explicit_drill = embedded_pattern_source();
    explicit_drill.insert(explicit_drill.find(R"(Type="Surface")") + std::string_view{R"(Type="Surface")"}.size(), R"( Hole="0")");
    const auto explicit_pattern = read(explicit_drill).root().child("Schematic").child("CacheLib")
        .child("Patterns").child("Pattern");
    check(explicit_pattern.number("PadHole") == 0. && explicit_pattern.number("PadHoleH") == 0.,
        "explicit zero stays distinct from a missing surface drill");
    auto fiducial = embedded_pattern_source();
    fiducial.replace(fiducial.find("rectangle"), std::string_view{"rectangle"}.size(), "Fiducial");
    const auto fiducial_pattern = read(fiducial).root().child("Schematic").child("CacheLib")
        .child("Patterns").child("Pattern");
    check(fiducial_pattern.integer("PadShape") == 20
        && fiducial_pattern.number("PadHole") == 0. && fiducial_pattern.number("PadHoleH") == 0.,
        "an omitted fiducial diameter keeps its nonnegative geometric default");
    check(drawing.target("Pad") == pad && holes.child_count("Hole") == 3
        && dim.target("Attachment1") == other && dim.target("Attachment2") == holes.child("Hole", 1)
        && dim.number("FontWidth") == .75 && cache.child("PadStyles").child("PadStyle").text("Name") == u"Spare"
        && cache.child("PadStyles").child("PadStyle", 1).text("Name") == u"Another",
        "locations use exact pad keys and unused styles stay editable");
    pad.move_to(pads, "Pad", 2);
    check(drawing.target("Pad") == pad && dim.target("Attachment1") == other && pad.integer("Number_New") == 2,
        "embedded geometry selections follow pad reordering");
}

void check_named_pad_style_output() {
    auto source = embedded_pattern_source();
    source.insert(source.find("</PadStyles>"), R"xml(
      <PadStyle Name="PadT0" Type="Surface"><MainStack Shape="rectangle" Width="1.5" Height="2"/></PadStyle>
      <PadStyle Name="Same geometry" Type="Surface"><MainStack Shape="rectangle" Width="1.5" Height="2"/></PadStyle>
    )xml");
    const auto cache_of = [](const Document& doc) { return doc.root().child("Schematic").child("CacheLib"); };
    const auto model = read(source);
    auto original = cache_of(model).child("PadStyles");
    original.child("PadStyle", 3).move_to(original, "PadStyle", 0);

    for (const int version : {46, 48, 51, 52}) {
        const auto output = schematic::write_dchxml(model, {.version = version});
        check(output.find("Style=\"PadT0_\"") != output.npos, "generated pad keys avoid named style keys");
        const auto saved = read(output);
        const auto cache = cache_of(saved);
        const auto styles = cache.child("PadStyles");
        auto first = styles.child("PadStyle");
        const auto other = styles.child("PadStyle", 3);
        check(styles.child_count("PadStyle") == 4 && first.text("Name") == u"Same geometry"
            && styles.child("PadStyle", 1).text("Name") == u"Spare"
            && styles.child("PadStyle", 2).text("Name") == u"Another" && other.text("Name") == u"PadT0"
            && first.number("PadWidth") == other.number("PadWidth"),
            "independent pad styles keep their names and order even when their geometry matches");
        first.set("PadWidth", first.number("PadWidth") + 3.);
        const auto repeated = read(schematic::write_dchxml(saved, {.version = version}));
        const auto repeated_cache = cache_of(repeated);
        const auto repeat_styles = repeated_cache.child("PadStyles");
        check(repeat_styles.child("PadStyle").number("PadWidth") == first.number("PadWidth")
            && repeat_styles.child("PadStyle", 3).number("PadWidth") == other.number("PadWidth")
            && repeated_cache.child("Patterns").child("Pattern").number("PadWidth") == other.number("PadWidth"),
            "editing an independent style keeps the other style and footprint geometry intact");
    }
}

std::string embedded_symbol_source(unsigned cache_count = 1) {
    auto source = embedded_pattern_source();
    const auto components = source.rfind("<Components/>");
    source.replace(components, std::string_view("<Components/>").size(), R"xml(
    <Components>
      <Component Id="7"><ComponentStyle>Sensor style</ComponentStyle>
        <Part Width="10" Height="12" ShowNumbers="Hide" SubFolderIndex="0">
          <Name>Sensor</Name><RefDes>U</RefDes><PartName>A</PartName><Manufacturer>Control vendor</Manufacturer>
          <Category Index="24"/>
          <Origin X="2" Y="-3"/>
          <Pins>
            <Pin Id="33" X="1" Y="-2" PadId="0" Length="2.5" Orientation="90" Group="9" ElectricType="Input">
              <Name>Sense</Name><PadNumber>A1</PadNumber><NameFont Size="6" FontSizeFloat="6.5" Width="0.2" FontMono="Y"/>
            </Pin>
            <Pin X="2" Y="-2" PadId="9007199254740993" Group="11"/>
            <Pin X="3" Y="-2" PadId="97"/>
          </Pins>
          <Groups><Item Id="11" Enabled="N"/><Group Number="9" X="4" Y="-5"/></Groups>
          <Shapes><Shape Type="Text" LineWidth="0.25" FontSize="7" FontWidth="0.125" HorzAlign="Left" Group="9">
            <Points><Item X="5" Y="-6"/></Points><Lines><Item>Signal</Item></Lines>
          </Shape></Shapes>
          <SpiceModel Type="Diode"><Model>D</Model><Details><Item>Is=1E-14</Item></Details></SpiceModel>
          <Suppliers><PartNumber>S-1</PartNumber></Suppliers>
          <AddFields><AddField Type="Link"><Name>Docs</Name><Text>doc/sensor</Text></AddField></AddFields>
          <Pattern Style="Footprint A"/><InternalConnections><IntCon X="0" Y="9007199254740993"/></InternalConnections>
        </Part>
        <Part><Name>Sensor</Name><PartName>B</PartName><Pins><Pin X="1" Y="2" PadId="0"/></Pins>
          <Pattern Style="Footprint A"/></Part>
      </Component>
      <Component><ComponentStyle>Other style</ComponentStyle><Part><Name>Other</Name></Part></Component>
    </Components>)xml");
    source.insert(source.find("<SheetSettings>"), "<DesignCache Count=\"" + std::to_string(cache_count) + "\"/>");
    return source;
}

void check_embedded_symbol_library() {
    auto source = embedded_symbol_source(2);
    ConversionReport report;
    const auto document = read(source, {&report});
    const auto design = document.root().child("Schematic");
    const auto cache = design.child("CacheLib");
    const auto slots = cache.child("Slots");
    const auto slot = slots.child("Slot");
    const auto second_slot = slots.child("Slot", 1);
    const auto link = design.child("DesignCache_Links").child("Link");
    const auto first = slot.child("Definition"), second = slot.child("Definition", 1);
    const auto part = first.child("Part"), pattern = first.child("Pattern");
    const auto second_pattern = second.child("Pattern");
    const auto pads = pattern.child("Pads");
    auto pad = pads.child("Pad", 1);
    const auto second_pad = pads.child("Pad", 2);
    const auto pins = part.child("Pins");
    const auto pin = pins.child("Pin");
    const auto group = part.child("Groups").child("pt");
    const auto shape = part.child("Shapes").child("Shape");
    const auto connection = pattern.child("InternalConnections").child("IntCon");
    check(link.target("Slot") == slot && design.integer("DesignCache_Count") == 1
        && cache.child_count("Patterns") == 0 && second_slot.child("Definition").child("Pattern").child("Pads").child_count("Pad") == 2,
        "the active cache prefix and owned definitions are linked");
    check(part.text("Name") == u"Sensor" && part.text("PartName") == u"A"
        && part.integer("ShowNumbers") == 2 && part.number("Width") == 6. && part.number("Height") == 0.
        && part.number("Origin_Y") == 9. && part.text("Component_CategoryName") == u"Symbols"
        && part.child("ModelBody").child("Line").text("Text") == u"Is=1E-14"
        && part.child("Suppliers").text("PartNumber") == u"S-1"
        && part.child("UserFields").child("UserField").integer("Type") == 1,
        "cached symbol properties, category, model, supplier and user-field data");
    check(pin.target("Pad") == pad && pin.target("GroupRef") == group && pin.integer("Orientation") == 1
        && pin.number("NameFontSize") == 6.5 && std::abs(pin.number("NameFontWidth") - .6) < 1e-12
        && pin.boolean("NameFontMono") && pins.child("Pin", 1).target("Pad") == second_pad
        && !pins.child("Pin", 1).target("GroupRef") && std::holds_alternative<UnresolvedReference>(pins.child("Pin", 2).get("Pad")),
        "cached pin font, exact public pad keys, and inactive group handling");
    check(shape.child("TextLine").child("pt").text("Text") == u"Signal" && shape.number("PenWidth") == .75
        && shape.target("GroupRef") == group && shape.integer("TextHorz") == -1
        && connection.target("Pad1") == pad && connection.target("Pad2") == second_pad
        && pattern.child("Shapes").child("Shape", 1).target("Pad") == pad,
        "symbol drawings and physical connections use owned local identities");
    const auto other_pin = second.child("Part").child("Pins").child("Pin");
    auto moved_slot = slot;
    moved_slot.move_to(slots, "Slot", 1);
    pad.move_to(pads, "Pad", 2);
    check(link.target("Slot") == slot && link.integer("SlotIndex") == 1
        && pin.target("Pad") == pad && pin.integer("Number") == 2
        && connection.target("Pad1") == pad && other_pin.target("Pad") == second_pattern.child("Pads").child("Pad", 1),
        "cache and pad links survive reordering without changing a sibling variant");
    auto skipped = pins.child("Pin", 1);
    skipped.set("Pad", Null{});
    skipped.set("Enabled", false);
    const auto current = schematic::write_dchxml(document, {.version = 52});
    check(current.find("<Pin Id=\"0\"") != current.npos && current.find("<Pin Id=\"1\"") != current.npos
        && current.find("<Pin Id=\"2\"") == current.npos && current.find("<Pin Id=\"33\"") == current.npos,
        "modern DCHXML numbers emitted cached pins in each part after omitting disabled entries");
    check(current.find("<Part Id=\"0\"") != current.npos && current.find("<Part Id=\"1\"") != current.npos,
        "modern DCHXML numbers the variants within each cached component");
    for (const int version : {46, 48}) {
        const auto legacy = schematic::write_dchxml(document, {.version = version});
        check(legacy.find("<Pin Id=") == legacy.npos && legacy.find("<Part Id=") == legacy.npos,
            "legacy DCHXML omits positional cached part and pin keys");
    }
}

void check_secondary_placement_uses_primary_pattern() {
    auto source = embedded_symbol_source(2);
    constexpr std::string_view attachment = R"(<Pattern Style="Footprint A"/></Part>)";
    source.replace(source.find(attachment), attachment.size(), "</Part>");
    constexpr std::string_view selection = R"(X="1" Y="2" PadId="0")";
    source.replace(source.find(selection), selection.size(), R"(X="1" Y="2" PadId="9007199254740993")");
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
    <Components>
      <Part Id="71" ComponentStyle="Sensor style" ComponentPart="1" Sheet="3">
        <RefDes>U1</RefDes><PartName>B</PartName><Pins><Pin/></Pins>
      </Part>
    </Components>)xml");
    const auto document = read(source);
    const auto model = document.root().child("Schematic");
    const auto secondary = model.child("CacheLib").child("Slots").child("Slot").child("Definition", 1);
    check(secondary.child("Pattern").child("Pads").child_count("Pad") == 0,
        "an unattached secondary cache definition has an empty pad table");
    const auto placed = model.child("Components").child("Part");
    const auto pads = placed.child("Pattern").child("Pads");
    check(pads.child_count("Pad") == 4 && placed.child("Pins").child("Pin").target("Pad") == pads.child("Pad", 2),
        "a selected secondary unit uses the primary footprint and resolves exact XML pad IDs");
    for (const int version : {schematic::xml_default_write_version(), 52}) {
        const auto reopened = read(schematic::write_dchxml(document, {.version = version})).root().child("Schematic");
        const auto cache = reopened.child("CacheLib").child("Slots");
        const auto secondary_pattern = cache.child("Slot").child("Definition", 1).child("Pattern");
        const auto saved = reopened.child("Components").child("Part");
        check(cache.child_count("Slot") == 2 && secondary_pattern.child("Pads").child_count("Pad") == 0,
            "a primary footprint serves the secondary unit without creating a new cached style");
        check(saved.child("Pins").child("Pin").target("Pad") == saved.child("Pattern").child("Pads").child("Pad", 2),
            "reusing the secondary style retains its placed pad target");
    }

    ConversionReport asc_report;
    auto ascii = schematic::write_asc(document, {.diagnostics = {&asc_report}});
    const auto secondary_name = ascii.find(u"(cl_PartName \"B\")");
    constexpr std::u16string_view number_tag = u"(cl_Number ";
    const auto number = ascii.find(number_tag, secondary_name);
    check(number != std::u16string::npos, "ASC stores a number for the unattached cached pin");
    const auto value_start = number + number_tag.size();
    ascii.replace(value_start, ascii.find(u')', value_start) - value_start, u"2");
    const auto asc_document = schematic::read_asc(ascii);
    const auto asc = asc_document.root().child("Schematic");
    const auto asc_slot = asc.child("CacheLib").child("Slots").child("Slot");
    const auto primary = asc_slot.child("Definition", 0);
    const auto cached = asc_slot.child("Definition", 1);
    const auto asc_placed = asc.child("Components").child("Part");
    check(primary.child("Part").child("Pins").child("Pin").target("Pad")
            == primary.child("Pattern").child("Pads").child("Pad", 1)
        && cached.child("Pattern").child("Pads").child_count("Pad") == 0
        && std::holds_alternative<Null>(cached.child("Part").child("Pins").child("Pin").get("Pad"))
        && cached.child("Part").child("Pins").child("Pin").integer("Number") == 2
        && asc_placed.child("Pins").child("Pin").target("Pad")
            == asc_placed.child("Pattern").child("Pads").child("Pad", 2),
        "ASC keeps literal secondary cache numbers and preserves primary and placed connections");
    check(std::ranges::none_of(asc_report.notices, [](const auto& note) {
            return note.rule == "cached-footprint-variants";
        }), "an unattached cached symbol needs no footprint-loss notice");
    ConversionReport reopened_report;
    (void)schematic::write_asc(asc_document, {.diagnostics = {&reopened_report}});
    check(std::ranges::none_of(reopened_report.notices, [](const auto& note) {
            return note.rule == "cached-footprint-variants" || note.rule == "cached-secondary-pad-assignment";
        }), "an ASC secondary symbol re-exports without an independent attachment warning");

    const auto independent = read(embedded_symbol_source(2));
    ConversionReport loss;
    (void)schematic::write_asc(independent, {.diagnostics = {&loss}});
    for (const auto rule : {"cached-footprint-variants", "cached-secondary-pad-assignment"})
        check(std::ranges::any_of(loss.notices, [rule](const auto& note) {
            return note.rule == rule && note.severity == Severity::warning;
        }), "ASC reports the omitted independent secondary footprint and its pin assignment");

    auto with_missing = source;
    with_missing.insert(with_missing.find("</Pins>", with_missing.find(R"(X="1" Y="2" PadId="9007199254740993")")),
        R"(<Pin X="3" Y="2" PadId="2"/>)");
    with_missing.insert(with_missing.find("</Pins>", with_missing.find("<RefDes>U1</RefDes>")), "<Pin/>");
    const auto with_missing_saved = read(schematic::write_dchxml(read(with_missing))).root().child("Schematic");
    const auto reused = with_missing_saved.child("CacheLib").child("Slots");
    const auto inherited_part = with_missing_saved.child("Components").child("Part");
    check(reused.child_count("Slot") == 2, "an unavailable inherited key does not split the cached style");
    const auto inherited_pins = inherited_part.child("Pins");
    check(inherited_pins.child("Pin", 0).target("Pad") == inherited_part.child("Pattern").child("Pads").child("Pad", 2)
        && inherited_pins.child("Pin", 1).get("Pad") == Value{UnresolvedReference{{{"Index", std::int64_t{3}}}}},
        "the shared footprint keeps one inherited selector bound and relocates its unavailable selector");

    auto physical = secondary.child("Pattern");
    physical.update({{"OriginCross", true}, {"OriginCircle", true}, {"OriginCommon", std::int64_t{1}},
        {"RecoveryCode_Generator", true}, {"RecoveryCode_Model", true}, {"CustomSwell_New", -1000.},
        {"CustomShrink_New", -1000.}, {"PadMask_Percent", 50.}, {"PadMask_EdgeGap", .9},
        {"PadMask_SegmentGap", .6}, {"PadMask_SegmentSide", 3.}});
    physical.child("Model3D").set("AutoColor", std::int64_t{4934475});
    for (const int version : {schematic::xml_default_write_version(), 52}) {
        const auto reopened = read(schematic::write_dchxml(document, {.version = version})).root().child("Schematic");
        const auto saved = reopened.child("Components").child("Part");
        check(reopened.child("CacheLib").child("Slots").child_count("Slot") == 2,
            "a saved secondary placeholder reuses the active cache style");
        check(saved.child("Pins").child("Pin").target("Pad") == saved.child("Pattern").child("Pads").child("Pad", 2)
            && physical.boolean("OriginCross"), "writing preserves the inherited pad target and leaves the source editable");
    }

    physical.update({{"Mounting", std::int64_t{-1}}, {"Pattern_CategoryIndex", std::int64_t{-1}}});
    auto blank_model = physical.child("Model3D");
    blank_model.set("Units", std::int64_t{-1});
    blank_model.child("Zoom").update({{"X", 1.}, {"Y", 1.}, {"Z", 1.}});
    auto from_binary = schematic::read_dch(schematic::write_dch(document));
    const auto inherited_blank = read(schematic::write_dchxml(from_binary)).root().child("Schematic");
    const auto legacy_placement = inherited_blank.child("Components").child("Part");
    const auto legacy_second = inherited_blank.child("CacheLib").child("Slots").child("Slot").child("Definition", 1);
    check(legacy_second.child("Pattern").child("Pads").child_count("Pad") == 0
        && legacy_placement.child("Pins").child("Pin").target("Pad")
            == legacy_placement.child("Pattern").child("Pads").child("Pad", 2),
        "legacy empty secondary settings still inherit the primary pad assignments");

    physical.set("OriginX", 12.);
    const auto edited = read(schematic::write_dchxml(document)).root().child("Schematic");
    const auto slots = edited.child("CacheLib").child("Slots");
    check(slots.child_count("Slot") == 2 && slots.child("Slot").child("Definition", 1).child("Pattern").number("OriginX") == 12.
        && edited.child("Components").child("Part").child("Pattern").number("OriginX") != 12.,
        "an independently edited secondary footprint is retained and cannot substitute for the placed footprint");

    constexpr std::string_view normal = "<Part><Name>Sensor</Name><PartName>B</PartName>";
    source.replace(source.find(normal), normal.size(), R"(<Part PartType="Power"><Name>Sensor</Name><PartName>B</PartName>)");
    const auto power = read(schematic::write_dchxml(read(source))).root().child("Schematic");
    const auto power_part = power.child("Components").child("Part");
    const auto power_pin = power_part.child("Pins").child("Pin");
    check(power.child("CacheLib").child("Slots").child_count("Slot") == 2
        && power_part.integer("PartType") == 1 && power_part.child("Pattern").child("Pads").child_count("Pad") == 4,
        "a power unit can also reuse the primary footprint");
    check(!power_pin.target("Pad") && power_pin.integer("Number") == 9007199254740993LL,
        "a power pin retains its numeric selector");

    constexpr std::string_view primary_attachment =
        R"(<Pattern Style="Footprint A"/><InternalConnections><IntCon X="0" Y="9007199254740993"/></InternalConnections>)";
    source.erase(source.find(primary_attachment), primary_attachment.size());
    const auto without_primary = read(source).root().child("Schematic");
    const auto unbound = without_primary.child("Components").child("Part");
    const auto empty_cache = without_primary.child("CacheLib").child("Slots").child("Slot").child("Definition", 1);
    check(empty_cache.child("Pattern").child("Pads").child_count("Pad") == 0
        && unbound.child("Pattern").child("Pads").child_count("Pad") == 2 && !unbound.child("Pins").child("Pin").target("Pad"),
        "an unattached secondary placement has its boundary slots and no physical pad target");
    check(!empty_cache.child("Pattern").boolean("RecoveryCode_Generator")
        && !empty_cache.child("Pattern").boolean("RecoveryCode_Model")
        && unbound.child("Pattern").boolean("RecoveryCode_Generator")
        && unbound.child("Pattern").boolean("RecoveryCode_Model"),
        "modern XML initializes recovery for an unattached placement while its secondary cache remains empty");
}

void check_identical_cached_secondary_footprint_binding() {
    auto source = embedded_symbol_source(2);
    constexpr std::string_view attachment = R"(<Pattern Style="Footprint A"/></Part>)";
    constexpr std::string_view internal = R"(<InternalConnections><IntCon X="0" Y="9007199254740993"/></InternalConnections>)";
    source.insert(source.find(attachment) + attachment.find("</Part>"), internal);
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
        <Components><Part Id="71" ComponentStyle="Sensor style" ComponentPart="1" Sheet="3">
          <RefDes>U1</RefDes><PartName>B</PartName><Pins><Pin/></Pins>
        </Part></Components>)xml");
    const auto source_document = read(source);
    const auto cached_pattern = [](const Document& doc) {
        return doc.root().child("Schematic").child("CacheLib").child("Slots").child("Slot")
            .child("Definition", 1).child("Pattern");
    };
    const auto placed_part = [](const Document& doc) {
        return doc.root().child("Schematic").child("Components").child("Part");
    };
    for (const int version : {46, 48, 52}) {
        auto reopened = read(schematic::write_dchxml(source_document, {.version = version}));
        check(cached_pattern(reopened).child("Pads").child_count("Pad") == 0
            && cached_pattern(source_document).child("Pads").child_count("Pad") == 4,
            "identical cached footprint attachments share the primary XML definition");
        const auto verify_placement = [&](const Document& doc) {
            auto placed = placed_part(doc);
            auto pattern = placed.child("Pattern");
            const auto pads = pattern.child("Pads");
            const auto connections = pattern.child("InternalConnections");
            check(placed.child("Pins").child("Pin").target("Pad") == pads.child("Pad", 1)
                && connections.child_count("IntCon") == 1
                && connections.child("IntCon").target("Pad1") == pads.child("Pad", 1)
                && connections.child("IntCon").target("Pad2") == pads.child("Pad", 2),
                "the secondary placement keeps its pin selection and both internal endpoints");
        };
        verify_placement(reopened);
        reopened = read(schematic::write_dchxml(reopened, {.version = version}));
        verify_placement(reopened);

        auto independent = source_document.clone();
        auto pattern = cached_pattern(independent);
        auto link = pattern.child("InternalConnections").child("IntCon");
        link.set("Pad1", pattern.child("Pads").child("Pad", 2));
        const auto separate = read(schematic::write_dchxml(independent, {.version = version}));
        const auto attachment = cached_pattern(separate);
        check(attachment.child("Pads").child_count("Pad") == 4
            && attachment.child("InternalConnections").child("IntCon").target("Pad1") == attachment.child("Pads").child("Pad", 2),
            "the same footprint shape with different internal endpoints retains its attachment");
    }
}

void check_unattached_footprint_stability() {
    auto source = embedded_symbol_source(3);
    constexpr std::string_view footprint_name = "<Name>Sensor package</Name>";
    source.replace(source.find(footprint_name), footprint_name.size(),
        R"(<Name/><RecoveryCode Generator="N" Model="Y">Example</RecoveryCode>)");
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
        <Components>
          <Part Id="71" ComponentStyle="Other style" Sheet="3"><RefDes>U1</RefDes></Part>
          <Part Id="72" ComponentStyle="Hier style" Sheet="3"><RefDes>H1</RefDes></Part>
        </Components>)xml");
    source.insert(source.rfind("</Components>"), R"xml(
        <Component ComponentStyle="Hier style"><Part PartType="Hierarchy Connector"><Name>Hier</Name></Part></Component>
        )xml");
    const auto document = read(source);
    const auto check_patterns = [](const Document& model, bool recovery) {
        const auto design = model.root().child("Schematic");
        const auto cache = design.child("CacheLib").child("Slots");
        const auto assigned = cache.child("Slot").child("Definition").child("Pattern");
        check(assigned.text("Name").empty() && assigned.child("Pads").child_count("Pad") == 4
            && assigned.text("RecoveryCode") == u"Example"
            && !assigned.boolean("RecoveryCode_Generator") && assigned.boolean("RecoveryCode_Model"),
            "an unnamed physical footprint retains its geometry and explicit recovery settings");
        for (const auto& pattern : {cache.child("Slot", 1).child("Definition").child("Pattern"),
                                    design.child("Components").child("Part").child("Pattern")}) {
            const auto pads = pattern.child("Pads");
            check(pattern.number("Width") == .0001 && pattern.number("Height") == .0001
                && pattern.number("CustomSwell_New") == 0. && pattern.child("Model3D").child("Zoom").number("X") == 0.
                && pattern.boolean("RecoveryCode_Generator") == recovery && pattern.boolean("RecoveryCode_Model") == recovery
                && !pattern.child("Shapes").child_count("Shape") && !pattern.child("Holes").child_count("Hole")
                && pads.child_count("Pad") == 2 && pads.child("Pad").integer("Number_New") == -1
                && !pads.child("Pad").child_count("PadPoints_New") && !pads.child("Pad", 1).child_count("PadPoints_New"),
                "an unattached symbol has a cleared footprint and two nonphysical pad slots");
        }
        const auto connector = design.child("Components").child("Part", 1).child("Pattern");
        check(connector.number("Width") == .0001 && connector.number("PadWidth") == -1.
            && connector.number("CustomSwell_New") == -1000. && connector.child("Shapes").child_count("Shape") == 2
            && connector.child("Holes").child_count("Hole") == 2 && connector.boolean("RecoveryCode_Generator")
            && connector.boolean("RecoveryCode_Model"),
            "an unattached hierarchy connector retains its diagram-only footprint defaults");
    };
    check_patterns(document, true);
    auto from_binary = schematic::read_dch(schematic::write_dch(document));
    check_patterns(from_binary, true);
    const auto placed_footprint = [](const Document& doc) {
        return doc.root().child("Schematic").child("Components").child("Part", 1).child("Pattern");
    };
    const auto cached_footprint = [](const Document& doc) {
        return doc.root().child("Schematic").child("CacheLib").child("Slots").child("Slot", 2).child("Definition").child("Pattern");
    };
    auto legacy = placed_footprint(from_binary);
    auto cached_legacy = cached_footprint(from_binary);
    for (const auto& pattern : {legacy, cached_legacy})
        for (auto pad : pattern.child("Pads").children("Pad"))
            pad.update({{"CustomSwell_New", 0.}, {"CustomShrink_New", 0.}, {"PadMask_Percent", 0.},
                {"PadMask_EdgeGap", 0.}, {"PadMask_SegmentGap", 0.}, {"PadMask_SegmentSide", 0.},
                {"PadWidth_New", 0.}, {"PadHeight_New", 0.}, {"PadHole", 0.}, {"PadHoleH", 0.}, {"Standard", false}});
    legacy.child("Pads").child("Pad").set("Number_New", std::int64_t{0});
    for (auto pad : cached_legacy.child("Pads").children("Pad"))
        pad.update({{"Number_New", std::int64_t{0}}, {"GroupRef", UnresolvedReference{{{"Index", std::int64_t{0}}}}}});
    from_binary = schematic::read_dch(schematic::write_dch(from_binary));
    legacy = placed_footprint(from_binary);
    const auto boundary = cached_footprint(from_binary).child("Pads").child("Pad");
    check(boundary.integer("Group") == 0 && !boundary.target("GroupRef"), "the cached boundary retains its unused legacy group marker");
    for (auto version : {46, 52}) {
        const auto xml = schematic::write_dchxml(from_binary, {.version = version});
        for (auto name : {"<Name>Other</Name>", "<Name>Hier</Name>"}) {
            const auto symbol = xml.find(name);
            check(symbol != xml.npos && xml.find("<Pattern ", symbol) >= xml.find("</Part>", symbol),
                "DCHXML omits an attachment and style for the cleared footprint");
        }
        const auto reopened = read(xml);
        check_patterns(reopened, version == 52);
        check(reopened.root().child("Schematic").child("CacheLib").child("Slots").child_count("Slot") == 3,
            "the placements reuse their unattached cached symbols");
        auto mixed = reopened.clone();
        const auto mixed_slots = [](const Document& doc) { return doc.root().child("Schematic").child("CacheLib").child("Slots"); };
        mixed_slots(mixed).child("Slot").child("Definition").child("Pattern").set("Datasheet", u"Footprint notes");
        for (int pass = 0; pass < 2; ++pass) {
            mixed = schematic::read_asc(schematic::write_asc(mixed));
            const auto cache = mixed_slots(mixed);
            check(cache.child("Slot").child("Definition").child("Pattern").text("Datasheet") == u"Footprint notes"
                && !cache.child("Slot", 2).child("Definition").child("Pattern").has("Datasheet"),
                "an ASC footprint keeps a datasheet link and normalizes its empty placeholder");
            mixed = read(schematic::write_dchxml(mixed, {.version = version}));
            check(mixed_slots(mixed).child_count("Slot") == 3,
                "unattached styles remain shared when returning from ASC to DCHXML");
        }
    }
    legacy.set("OriginX", 3.);
    const auto edited = read(schematic::write_dchxml(from_binary)).root().child("Schematic");
    check(edited.child("Components").child("Part", 1).child("Pattern").number("OriginX") == 3.,
        "an edited footprint with cleared boundary slots retains its attachment");
}

void check_legacy_footprint_boundary_placeholders() {
    auto source = schematic::new_schematic();
    const auto design = source.root().child("Schematic");
    auto placed = design.child("Components").add("Part",
        schematic::new_part(design.child("Pages").child("Page"), u"Blank physical data", u"U1"));
    placed.child("Pattern").update({{"Width", .0001}, {"Height", .0001}, {"OriginX", 3.}});
    auto staged = read(schematic::write_dchxml(source, {.version = 52}));
    const auto placed_footprint = [](const Document& document) {
        return document.root().child("Schematic").child("Components").child("Part").child("Pattern");
    };
    auto footprint = placed_footprint(staged);
    footprint.set("OriginX", 0.);
    const auto clear_legacy_slots = [](Record pattern) {
        auto shapes = pattern.child("Shapes"), holes = pattern.child("Holes");
        for (int index = 0; index < 2; ++index) {
            (void)shapes.add("Shape", detail::default_schematic_footprint_drawing());
            (void)holes.add("Hole", RecordInit{"Hole", {{"Enabled", false}, {"Locked", false},
                {"X", 0.}, {"Y", 0.}, {"Diam", 0.}, {"HoleDiam", 0.}}, {}});
        }
        pattern.child("Model3D").child("Zoom").update({{"X", 0.}, {"Y", 0.}, {"Z", 0.}});
        for (auto pad : pattern.child("Pads").children("Pad"))
            pad.update({{"Number_New", std::int64_t{0}}, {"Standard", false}, {"PadWidth_New", 0.},
                {"PadHeight_New", 0.}, {"PadHole", 0.}, {"PadHoleH", 0.}, {"CustomSwell_New", 0.}, {"CustomShrink_New", 0.}});
        for (auto drawing : pattern.child("Shapes").children("Shape"))
            drawing.update({{"VectorFont", false}, {"FontSize", 0.}, {"FontScale", 0.},
                {"FontWidth", 0.}, {"Width", 0.}, {"TextAlign", std::int64_t{-1}}});
    };
    clear_legacy_slots(footprint);

    auto binary = schematic::read_dch(schematic::write_dch(staged));
    auto saved = placed_footprint(binary);
    check(saved.child("Pads").child_count("Pad") == 2 && saved.child("Shapes").child_count("Shape") == 2
        && saved.child("Holes").child_count("Hole") == 2, "DCH stores all six boundary records");
    for (int version : {46, 48, 52}) {
        const auto text = schematic::write_dchxml(binary, {.version = version});
        check(text.find("<Pattern PatternStyle=") == text.npos && text.find("<Pattern Style=") == text.npos,
            "blank binary boundary slots do not create an XML footprint attachment");
    }

    auto multipart = embedded_symbol_source(2);
    constexpr std::string_view unavailable = R"(<Pin X="3" Y="-2" PadId="97"/>)";
    multipart.erase(multipart.find(unavailable), unavailable.size());
    multipart.insert(multipart.find("<Pads><Pad Id=\"0\"") + std::string_view("<Pads>").size(),
        R"(<Pad Id="11" Style="Main" X="3" Y="-2"/>)");
    multipart.insert(multipart.find("</PadStyles>"), R"xml(
        <PadStyle Name="Cleared default" Type="Through" Side="Top" HoleType="Round" Hole="0" HoleH="0">
          <MainStack Shape="Ellipse" Width="0" Height="0"/>
        </PadStyle>)xml");
    multipart.insert(multipart.find("</Patterns>"), R"xml(
        <Pattern PatternStyle="Cleared" Type="Free">
          <Origin X="0" Y="0" Cross="Y" Circle="Y" Common="Hide" Courtyard="Show"/>
          <DefPad Style="Cleared default"/>
          <Model3D Units="mm" AutoColor="4934475" Type="File"/>
        </Pattern>)xml");
    constexpr std::string_view attachment = R"(<Pattern Style="Footprint A"/></Part>)";
    multipart.replace(multipart.find(attachment), attachment.size(), R"(<Pattern Style="Cleared"/></Part>)");
    const auto prepared = read(multipart);
    const auto cache_slot = [](const Document& d) {
        return d.root().child("Schematic").child("CacheLib").child("Slots").child("Slot");
    };
    auto blank_secondary = cache_slot(prepared).child("Definition", 1).child("Pattern");
    blank_secondary.update({{"Width", .0001}, {"Height", .0001},
        {"Mounting", std::int64_t{0}}, {"Pattern_CategoryIndex", std::int64_t{0}}});
    clear_legacy_slots(blank_secondary);
    auto prepared_pin = cache_slot(prepared).child("Definition", 1).child("Part").child("Pins").child("Pin");
    prepared_pin.set("Pad", Null{});
    prepared_pin.set("Number", std::int64_t{2});
    auto cached = schematic::read_dch(schematic::write_dch(prepared));
    const auto slot = cache_slot(cached);
    const auto primary_pads = slot.child("Definition").child("Pattern").child("Pads");
    auto skipped = primary_pads.child("Pad", 1);
    skipped.set("Number_New", std::int64_t{-1});
    const auto secondary = slot.child("Definition", 1);
    auto cleared = secondary.child("Pattern");
    auto selector = secondary.child("Part").child("Pins").child("Pin");
    selector.set("Number", std::int64_t{3});
    for (const int version : {46, 48, 52}) {
        const auto output = read(schematic::write_dchxml(cached, {.version = version}));
        const auto reopened = cache_slot(output);
        const auto inherited = reopened.child("Definition", 1);
        const auto pad = reopened.child("Definition").child("Pattern").child("Pads").child("Pad", 2);
        check(inherited.child("Pattern").child("Pads").child_count("Pad") == 0
            && pad.text("StringNumber") == u"B1"
            && inherited.child("Part").child("Pins").child("Pin").integer("Number") == pad.integer("Id")
            && selector.integer("Number") == 3, "a cleared secondary follows its primary pad through XML key compaction");
    }
    cleared.set("OriginX", 2.);
    const auto independent = cache_slot(read(schematic::write_dchxml(cached))).child("Definition", 1);
    check(independent.child("Pattern").number("OriginX") == 2.,
        "an edited secondary with the same boundary rows keeps its independent footprint");

    saved.set("OriginX", 3.);
    const auto edited = placed_footprint(read(schematic::write_dchxml(binary)));
    check(edited.number("OriginX") == 3., "an authored origin still requires the footprint attachment");

    auto inactive = saved.child("Shapes").child("Shape", 1);
    (void)inactive.child("Points_New").add("pt", RecordInit{"Point", {{"X", 2.}, {"Y", -1.}}, {}});
    for (const int version : {46, 52}) {
        ConversionReport report;
        const auto text = schematic::write_dchxml(binary, {.version = version, .diagnostics = {&report}});
        const auto reopened = placed_footprint(read(text));
        check(!reopened.child_count("Shapes") || std::ranges::all_of(reopened.child("Shapes").children("Shape"),
            [](const Record& shape) { return !shape.child("Points_New").child_count("pt"); }),
            "XML omits the inactive drawing vertices");
        std::vector<std::string> omitted;
        for (const auto& notice : report.notices) if (notice.rule == "inactive-library-records") {
            check(notice.severity == Severity::warning && notice.operation == Operation::export_,
                  "inactive footprint vertices lost on export are a warning");
            omitted.insert(omitted.end(), notice.paths.begin(), notice.paths.end());
        }
        check(omitted == std::vector{inactive.path()}, "only the populated boundary reports the drawing loss");
    }
    check(inactive.child("Points_New").child("pt").number("X") == 2., "export retains the source drawing coordinates");

    auto leading = saved.child("Shapes").child("Shape");
    (void)leading.child("TextLine").add("pt", RecordInit{"TextLine", {{"Text", std::u16string{u"Inactive note"}}}, {}});
    ConversionReport report;
    const auto text_only = read(schematic::write_dchxml(binary, {.version = 46, .diagnostics = {&report}}));
    const auto reopened = placed_footprint(text_only);
    check(!reopened.child_count("Shapes") || std::ranges::all_of(reopened.child("Shapes").children("Shape"),
        [](const Record& row) { return !row.child("TextLine").child_count("pt"); }),
        "XML also omits stored text on an inactive drawing without vertices");
    check(std::ranges::any_of(report.notices, [&](const auto& notice) {
        return notice.rule == "inactive-library-records" && notice.severity == Severity::warning
            && std::ranges::find(notice.paths, leading.path()) != notice.paths.end();
    }), "a boundary with text alone reports the drawing loss");
}

void check_legacy_symbol_without_footprint() {
    auto source = schematic::new_schematic();
    const auto design = source.root().child("Schematic");
    auto part = design.child("Components").add("Part",
        schematic::new_part(design.child("Pages").child("Page"), u"Schematic symbol", u"U1"));
    auto pattern = part.child("Pattern");
    pattern.update({{"Width", .0001}, {"Height", .0001}});
    pattern.child("Model3D").set("Units", std::int64_t{-1});

    auto saved = schematic::read_dch(schematic::write_dch(source));
    for (const int version : {46, 48, 52}) {
        const auto output = schematic::write_dchxml(saved, {.version = version});
        check(output.find("<Pattern Style=") == output.npos && output.find("<Pattern PatternStyle=") == output.npos,
            "a normal schematic symbol with a blank minimum-size block has no XML footprint");
        const auto reopened = read(output).root().child("Schematic").child("Components").child("Part").child("Pattern");
        check(!reopened.child("Shapes").child_count("Shape") && !reopened.child("Holes").child_count("Hole"),
            "reopened symbols without footprints have no drawing or hole rows");
    }

    auto edited = saved.root().child("Schematic").child("Components").child("Part").child("Pattern");
    edited.set("OriginX", 2.);
    const auto reopened = read(schematic::write_dchxml(saved)).root().child("Schematic")
        .child("Components").child("Part").child("Pattern");
    check(reopened.number("OriginX") == 2., "a separately authored origin keeps the unnamed footprint attached");
}

void check_legacy_net_port_without_footprint() {
    auto source = schematic::new_schematic();
    const auto design = source.root().child("Schematic");
    auto port = design.child("Components").add("Part",
        schematic::new_part(design.child("Pages").child("Page"), u"Legacy port", u"N1"));
    port.set("PartType", std::int64_t{2});
    auto pattern = port.child("Pattern");
    pattern.update({{"Width", .0001}, {"Height", .0001}});
    auto model = pattern.child("Model3D");
    model.set("Units", std::int64_t{-1});
    model.child("Zoom").update({{"X", 0.}, {"Y", 0.}, {"Z", 0.}});

    auto reopened = schematic::read_dch(schematic::write_dch(source));
    const auto text = schematic::write_dchxml(reopened);
    check(text.find("<Pattern Style=") == text.npos && text.find("<Pattern PatternStyle=") == text.npos,
        "a legacy net port's empty footprint has no XML attachment or style");

    auto attached_document = reopened.clone();
    auto attached = attached_document.root().child("Schematic").child("Components").child("Part").child("Pattern");
    attached.child("Model3D").set("Model3DFile_Variable", u"models/fixture.step");
    for (const int version : {46, 48, 52}) {
        const auto xml = read(schematic::write_dchxml(attached_document, {.version = version}));
        const auto binary = schematic::read_dch(schematic::write_dch(xml, {.version = version}));
        for (const auto* saved : {&xml, &binary}) {
            const auto part = saved->root().child("Schematic").child("Components").child("Part");
            const auto physical = part.child("Pattern");
            check(physical.child("Model3D").text("Model3DFile_Variable") == u"models/fixture.step"
                && !physical.child("Shapes").child_count("Shape") && !physical.child("Holes").child_count("Hole"),
                "an attached model path has no synthetic drawing or hole rows");
        }
    }

    auto from_asc = schematic::read_asc(schematic::write_asc(reopened));
    auto from_binary = schematic::read_dch(schematic::write_dch(from_asc));
    for (const auto* model : {&from_asc, &from_binary}) {
        const auto footprint = model->root().child("Schematic").child("Components").child("Part").child("Pattern");
        check(footprint.child("Pads").child_count("Pad") == 2,
            "ASC reopen reconstructs the two pad boundary records");
        for (const auto version : {46, 52}) {
            const auto xml = schematic::write_dchxml(*model, {.version = version});
            check(xml.find("<Pattern Style=") == xml.npos && xml.find("<Pattern PatternStyle=") == xml.npos,
                "reconstructed boundaries do not create an XML net port footprint");
        }
    }

    auto saved_pattern = from_binary.root().child("Schematic").child("Components").child("Part").child("Pattern");
    saved_pattern.set("OriginX", 3.);
    const auto edited = read(schematic::write_dchxml(from_binary)).root().child("Schematic");
    const auto edited_pattern = edited.child("Components").child("Part").child("Pattern");
    check(edited_pattern.text("Name").empty() && edited_pattern.number("OriginX") == 3.,
        "an independent footprint setting survives on the unnamed net port footprint");

    model.child("Zoom").update({{"X", 1.}, {"Y", 1.}, {"Z", 1.}});
    const auto legacy_with_unit_zoom = schematic::read_dch(schematic::write_dch(source));
    const auto legacy_via_asc = schematic::read_asc(schematic::write_asc(legacy_with_unit_zoom));
    for (const auto* input : {&legacy_with_unit_zoom, &legacy_via_asc}) {
        for (const auto version : {46, 52}) {
            const auto xml = schematic::write_dchxml(*input, {.version = version});
            check(xml.find("<Pattern Style=") == xml.npos && xml.find("<Pattern PatternStyle=") == xml.npos,
                "an unset net-port model with default zoom has no physical attachment");
        }
    }
    model.child("Zoom").set("X", 1.5);
    const auto with_authored_zoom = read(schematic::write_dchxml(source)).root().child("Schematic");
    check(with_authored_zoom.child("Components").child("Part").child("Pattern").child("Model3D").child("Zoom").number("X") == 1.5,
        "an independent zoom edit on an unnamed net-port footprint remains editable");
}

void check_pin_label_conflicts() {
    const auto primary = [](const Document& document) {
        return document.root().child("Schematic").child("CacheLib").child("Slots").child("Slot").child("Definition");
    };
    const auto placed_pin = [](const Document& document) {
        return document.root().child("Schematic").child("Components").child("Part").child("Pins").child("Pin");
    };
    auto source = embedded_symbol_source();
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
    <Components><Part Id="71" ComponentStyle="Sensor style" Sheet="3"><RefDes>U1</RefDes>
      <Pins><Pin/><Pin/><Pin/></Pins>
    </Part></Components>)xml");
    auto model = read(source);
    const auto pins = primary(model).child("Part").child("Pins");
    auto pin = pins.child("Pin", 0);
    auto unrelated = pins.child("Pin", 1);
    auto placed = placed_pin(model);
    const auto pad = *pin.target("Pad");
    pin.set("StringNumber", u"b1");
    placed.set("StringNumber", u"b1");
    unrelated.set("StringNumber", u"unmatched");

    const auto verify = [&](const Document& saved, const ConversionReport& report, std::u16string_view expected_label) {
        const auto definition = primary(saved);
        const auto written_pins = definition.child("Part").child("Pins");
        const auto written = written_pins.child("Pin", 0);
        check(written.target("Pad") == definition.child("Pattern").child("Pads").child("Pad", 1) &&
              written.text("StringNumber") == expected_label,
              "cached pin export gives the physical selection precedence over a conflicting pin label");
        const auto written_placement = placed_pin(saved);
        const auto placed_target = written_placement.target("Pad");
        check(placed_target && placed_target->ordinal() == 1 && written_placement.text("StringNumber") == expected_label,
              "placed pin export gives the physical selection precedence over a conflicting pin label");
        check(written_pins.child("Pin", 1).text("StringNumber") == u"unmatched",
              "a nonselecting label remains independent from the physical selection");
        check(std::ranges::count_if(report.notices, [&](const ConversionNotice& notice) {
            return notice.rule == "schematic-pin-label-conflict" && notice.severity == Severity::warning &&
                   (notice.paths == std::vector{pin.path()} || notice.paths == std::vector{placed.path()});
        }) == 2, "the exporter reports both conflicting pin labels");
        check(pin.target("Pad") == pad && pin.text("StringNumber") == u"b1" && placed.text("StringNumber") == u"b1",
              "export preserves both source pins");
    };
    for (const int version : {46, 52}) {
        ConversionReport binary, xml;
        const auto dch = schematic::write_dch(model, {.version = version, .diagnostics = {&binary}});
        const auto dchxml = schematic::write_dchxml(model, {.version = version, .diagnostics = {&xml}});
        verify(schematic::read_dch(dch), binary, u"A1");
        verify(read(dchxml), xml, u"A1");
    }

    auto selected = pad;
    selected.set("StringNumber", u"");
    placed.target("Pad")->set("StringNumber", u"");
    ConversionReport binary, xml;
    verify(schematic::read_dch(schematic::write_dch(model, {.diagnostics = {&binary}})), binary, u"");
    verify(read(schematic::write_dchxml(model, {.diagnostics = {&xml}})), xml, u"");
}

void check_positional_unavailable_pad_output() {
    auto source = embedded_symbol_source();
    constexpr std::string_view missing = R"(<Pin X="3" Y="-2" PadId="97"/>)";
    source.insert(source.find(missing), R"(<Pin X="4" Y="-2" PadId="2"/>)");
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
    <Components><Part Id="71" ComponentStyle="Sensor style" Sheet="3"><RefDes>U1</RefDes>
      <Pins><Pin/><Pin/><Pin/><Pin/></Pins>
    </Part></Components>)xml");
    const auto document = read(source);
    const auto pin_sets = [](const Document& model) {
        const auto design = model.root().child("Schematic");
        const auto cached = design.child("CacheLib").child("Slots").child("Slot").child("Definition").child("Part");
        return std::array{cached.child("Pins"), design.child("Components").child("Part").child("Pins")};
    };
    const auto original = pin_sets(document);
    const auto missing_pad = original.front().child("Pin", 2).get("Pad");
    check(std::holds_alternative<UnresolvedReference>(missing_pad), "XML key 2 is unavailable");

    const auto verify = [&](const Document& saved, const ConversionReport& report) {
        for (const auto& reopened : pin_sets(saved)) {
            check(reopened.child("Pin", 0).target("Pad") && reopened.child("Pin", 1).target("Pad"),
                "positional output keeps both resolved selections");
            check(reopened.child("Pin", 2).integer("Number") == -1 && !reopened.child("Pin", 2).target("Pad")
                && reopened.child("Pin", 3).integer("Number") == 97
                && std::holds_alternative<UnresolvedReference>(reopened.child("Pin", 3).get("Pad")),
                "positional output clears only the unavailable key that selects an interior pad");
        }
        for (const auto& pins : original)
            check(pins.child("Pin", 2).get("Pad") == missing_pad, "the source selector remains unchanged");
        check(std::count_if(report.notices.begin(), report.notices.end(), [](const ConversionNotice& notice) {
            return notice.rule == "unresolved-pad-assignment" && notice.severity == Severity::warning;
        }) == 2, "reports the cached and placed omissions");
    };
    ConversionReport binary, ascii;
    verify(schematic::read_dch(schematic::write_dch(document, {.diagnostics = {&binary}})), binary);
    ConversionReport ascii_import;
    const auto asc = schematic::read_asc(schematic::write_asc(document, {.diagnostics = {&ascii}}),
        {.diagnostics = {&ascii_import, "control.asc", "reference"}});
    verify(asc, ascii);
    const auto unavailable = std::ranges::find(ascii_import.notices, "asc-unavailable-pin-pad", &ConversionNotice::rule);
    const auto reopened_pins = pin_sets(asc);
    const auto paths = std::array{reopened_pins[0].child("Pin", 3).path(), reopened_pins[1].child("Pin", 3).path()};
    check(unavailable != ascii_import.notices.end() && unavailable->severity == Severity::warning
        && unavailable->operation == Operation::import_ && unavailable->format == "asc"
        && unavailable->file == "control.asc" && unavailable->label == "reference"
        && std::ranges::is_permutation(paths, unavailable->paths),
        "ASC import identifies the unavailable cached and placed selections at their exact paths");

    ConversionReport xml;
    const auto text = schematic::write_dchxml(document, {.diagnostics = {&xml}});
    const auto saved = read(text);
    for (const auto& pins : pin_sets(saved)) {
        const auto first = pins.child("Pin", 0).target("Pad");
        const auto second = pins.child("Pin", 1).target("Pad");
        check(first && second && first->integer("Id") == 1 && second->integer("Id") == 2,
            "DCHXML writes live references at the receiving pad positions");
        check(pins.child("Pin", 2).get("Pad") == Value{UnresolvedReference{{{"Index", std::int64_t{3}}}}}
            && pins.child("Pin", 3).get("Pad") == Value{UnresolvedReference{{{"Index", std::int64_t{97}}}}},
            "DCHXML moves only the unavailable key which would select a live pad");
    }
    check(std::ranges::count_if(xml.notices, [](const ConversionNotice& notice) {
        return notice.rule == "unavailable-xml-pad-key" && notice.severity == Severity::warning;
    }) == 2, "DCHXML reports the changed unavailable key for each pin");
    check(schematic::write_dchxml(saved) == text, "DCHXML positions and unavailable keys stabilize after one write");

    auto edited = document.clone();
    for (const auto& pins : pin_sets(edited)) {
        auto pin = pins.child("Pin", 2);
        pin.set("Number", std::int64_t{2});
        check(std::holds_alternative<Null>(pin.get("Pad")), "a literal does not assign a physical pad");
    }
    ConversionReport edited_binary, edited_ascii;
    const auto verify_literal = [&](const Document& saved, const ConversionReport& report) {
        for (const auto& pins : pin_sets(saved))
            check(pins.child("Pin", 2).integer("Number") == -1 && !pins.child("Pin", 2).target("Pad"),
                "the positional writer preserves a pin's unassigned state after editing its literal number");
        check(std::ranges::count_if(report.notices, [](const auto& notice) {
            return notice.rule == "unresolved-pad-assignment" && notice.severity == Severity::warning;
        }) == 2, "reports the cached and placed literal omissions");
    };
    verify_literal(schematic::read_dch(schematic::write_dch(edited, {.diagnostics = {&edited_binary}})), edited_binary);
    verify_literal(schematic::read_asc(schematic::write_asc(edited, {.diagnostics = {&edited_ascii}})), edited_ascii);
    for (const auto& pins : pin_sets(edited))
        check(pins.child("Pin", 2).integer("Number") == 2 && !pins.child("Pin", 2).target("Pad"),
            "export retains the edited source number and unassigned state");
}

void check_dch_unavailable_pin_uses_unique_pad_label() {
    auto source = embedded_symbol_source();
    constexpr std::string_view missing = R"(<Pin X="3" Y="-2" PadId="97"/>)";
    source.replace(source.find(missing), missing.size(), R"xml(
        <Pin X="3" Y="-2" PadId="97"><PadNumber>a1</PadNumber></Pin>
        <Pin X="4" Y="-2" PadId="98"><PadNumber>different</PadNumber></Pin>
        <Pin X="5" Y="-2" PadId="-1"><PadNumber>A1</PadNumber></Pin>)xml");
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
        <Components><Part Id="71" ComponentStyle="Sensor style" Sheet="3"><RefDes>U1</RefDes>
          <Pins><Pin/><Pin/><Pin/><Pin/><Pin/></Pins>
        </Part></Components>)xml");
    const auto pin_sets = [](const Document& model) {
        const auto design = model.root().child("Schematic");
        const auto cached = design.child("CacheLib").child("Slots").child("Slot").child("Definition").child("Part");
        return std::array{cached.child("Pins"), design.child("Components").child("Part").child("Pins")};
    };
    const auto model = read(source);
    for (const auto& pins : pin_sets(model))
        check(pins.child("Pin", 2).integer("Number") == 97, "XML retains its explicit unavailable key");

    auto legacy_fixture = source;
    legacy_fixture.replace(legacy_fixture.find("<PadNumber>a1</PadNumber>"), std::string_view{"<PadNumber>a1</PadNumber>"}.size(),
        "<PadNumber>z7</PadNumber>");
    const auto legacy_model = read(legacy_fixture);
    wire::Writer unique_label, matching_label;
    unique_label.text(u"z7");
    matching_label.text(u"a1");
    const auto old_label = std::move(unique_label).finish(), new_label = std::move(matching_label).finish();
    for (const auto version : {46, 52}) {
        ConversionReport export_report;
        const auto written = schematic::write_dch(model, {.version = version, .diagnostics = {&export_report}});
        ConversionReport xml_report;
        const auto xml = schematic::write_dchxml(model, {.version = version, .diagnostics = {&xml_report}});
        for (const auto& pins : pin_sets(schematic::read_dch(written))) {
            const auto omitted = pins.child("Pin", 2);
            check(!omitted.target("Pad") && omitted.integer("Number") == -1 && omitted.text("StringNumber").empty(),
                "binary output clears a stale position and the label that would attach the pin");
        }
        for (const auto& pins : pin_sets(read(xml))) {
            const auto omitted = pins.child("Pin", 2);
            check(omitted.integer("Number") == 97 && std::holds_alternative<UnresolvedReference>(omitted.get("Pad"))
                    && omitted.text("StringNumber").empty(),
                "XML output preserves the unavailable selector and clears the label that would attach the pin");
        }
        for (const auto& saved : {schematic::read_dch(written), read(xml)}) {
            for (const auto& pins : pin_sets(saved)) {
                const auto detached = pins.child("Pin", 4);
                check(!detached.target("Pad") && detached.integer("Number") == -1 && detached.text("StringNumber").empty(),
                    "an explicitly unassigned pin remains unassigned with its conflicting label omitted");
                check(pins.child("Pin", 3).text("StringNumber") == u"different",
                    "a label which cannot attach the pin is preserved");
            }
        }
        for (const auto& report : {export_report, xml_report}) {
            check(std::ranges::count_if(report.notices, [](const auto& notice) {
                return notice.rule == "schematic-pin-label-conflict" && notice.severity == Severity::warning;
            }) == 4, "reports the unavailable and explicit unassigned pin label omissions");
        }
        check(std::ranges::count_if(export_report.notices, [](const auto& notice) {
            return notice.rule == "unresolved-pad-assignment" && notice.severity == Severity::warning;
        }) == 2, "export reports both unavailable selections that the reader would recover");

        // Construct a legacy save with a stale position and a matching display label.
        auto binary = schematic::write_dch(legacy_model, {.version = version});
        unsigned replacements = 0;
        for (auto match = std::ranges::search(binary, old_label); !match.empty();
                match = std::ranges::search(match.end(), binary.end(), old_label.begin(), old_label.end())) {
            std::ranges::copy(new_label, match.begin());
            ++replacements;
        }
        check(replacements == 2, "legacy fixture replaces only the two stale pin labels");
        ConversionReport report;
        const auto saved = schematic::read_dch(binary, {.diagnostics = {&report, "pin-controls.dch", "reference save"}});
        std::vector<std::string> repaired_pins, unavailable_pins;
        for (const auto& pins : pin_sets(saved)) {
            const auto& recovered = pins.child("Pin", 2);
            repaired_pins.push_back(recovered.path());
            unavailable_pins.push_back(pins.child("Pin", 3).path());
            check(recovered.target("Pad") == pins.child("Pin").target("Pad") && recovered.text("StringNumber") == u"a1",
                "the unavailable position recovers the uniquely labelled physical pad");
            check(pins.child("Pin", 1).target("Pad")->text("StringNumber") == u"B1"
                && pins.child("Pin", 3).integer("Number") == 98
                && std::holds_alternative<UnresolvedReference>(pins.child("Pin", 3).get("Pad"))
                && pins.child("Pin", 4).integer("Number") == -1 && !pins.child("Pin", 4).target("Pad"),
                "valid, unmatched and explicitly unassigned pins retain their selections");
        }
        const auto recovery = std::ranges::find(report.notices, "dch-pin-pad-label-recovery", &ConversionNotice::rule);
        check(recovery != report.notices.end() && recovery->severity == Severity::info
            && std::ranges::is_permutation(repaired_pins, recovery->paths),
            "import reports the exact recovered pin paths as information");
        const auto unavailable = std::ranges::find(report.notices, "dch-unavailable-pin-pad", &ConversionNotice::rule);
        check(unavailable != report.notices.end() && unavailable->severity == Severity::warning
            && unavailable->operation == Operation::import_ && unavailable->file == "pin-controls.dch"
            && unavailable->label == "reference save" && std::ranges::is_permutation(unavailable_pins, unavailable->paths),
            "import warns only for the unmatched cached and placed pin selections");
    }
    auto duplicate = source;
    duplicate.replace(duplicate.find("<Number>B1</Number>"), std::string_view{"<Number>B1</Number>"}.size(),
        "<Number>A1</Number>");
    const auto ambiguous = schematic::read_dch(schematic::write_dch(read(duplicate)));
    for (const auto& pins : pin_sets(ambiguous))
        check(pins.child("Pin", 2).integer("Number") == 97
            && std::holds_alternative<UnresolvedReference>(pins.child("Pin", 2).get("Pad"))
            && pins.child("Pin", 2).text("StringNumber") == u"a1"
            && pins.child("Pin", 4).text("StringNumber") == u"A1",
            "duplicate labels preserve the unavailable selection and the authored labels");
    for (const auto& pins : pin_sets(model))
        check(pins.child("Pin", 2).text("StringNumber") == u"a1" && pins.child("Pin", 4).text("StringNumber") == u"A1",
            "export preserves authored labels in the source model");
}

void check_xml_footprint_unavailable_pad_output() {
    auto source = embedded_symbol_source();
    const auto replace = [&](std::string_view old, std::string_view change) {
        source.replace(source.find(old), old.size(), change);
    };
    replace(R"(Type="Line" PadId="0")", R"(Type="Line" PadId="2")");
    replace(R"(SubObject1="9007199254740993")", R"(SubObject1="2")");
    replace(R"(<IntCon X="0" Y="9007199254740993"/>)", R"(<IntCon X="2" Y="9007199254740993"/>)");
    const auto document = read(source);
    ConversionReport xml;
    const auto text = schematic::write_dchxml(document, {.version = 52, .diagnostics = {&xml}});
    const auto saved = read(text);
    const auto definition = saved.root().child("Schematic").child("CacheLib").child("Slots").child("Slot").child("Definition");
    const auto pattern = definition.child("Pattern");
    const auto shape = pattern.child("Shapes").child("Shape", 1);
    const auto dimension = pattern.child("Dimensions").child("Dimension");
    const auto connection = pattern.child("InternalConnections").child("IntCon");
    const auto missing_pad = Value{UnresolvedReference{{{"Index", std::int64_t{3}}}}};
    check(shape.get("Pad") == missing_pad && dimension.integer("SubObject1") == 3
        && std::holds_alternative<UnresolvedReference>(dimension.get("Attachment1"))
        && connection.get("Pad1") == missing_pad
        && connection.target("Pad2") == pattern.child("Pads").child("Pad", 2),
        "DCHXML shares the relocated unavailable pad key across footprint references");
    check(std::ranges::count_if(xml.notices, [](const ConversionNotice& notice) {
        return notice.rule == "unavailable-xml-pad-key" && notice.severity == Severity::warning;
    }) == 5, "DCHXML reports the drawings and dimensions of both variants and the internal connection");
}

void check_dch_library_omissions() {
    auto input = embedded_symbol_source();
    input.insert(input.find("</Patterns>"),
        R"(<Pattern PatternStyle="Unused"><Name>Unused</Name><DefPad Style="Main"/></Pattern>)");
    const auto document = read(input);
    const auto cache_in = [](const Document& model) { return model.root().child("Schematic").child("CacheLib"); };
    const auto cache = cache_in(document);
    const auto slot = cache.child("Slots").child("Slot");
    const auto definition = slot.child("Definition");
    auto footprint = definition.child("Pattern");
    footprint.update({{"Width", 36.}, {"Height", 21.}});
    footprint.set("Sided", true);
    footprint.set("RefDes", std::u16string{u"P"});
    footprint.set("Datasheet", std::u16string{u"Footprint notes"});
    auto part = definition.child("Part");
    part.set("Datasheet", std::u16string{u"Symbol notes"});
    auto pin = part.child("Pins").child("Pin");
    pin.set("SignalDelay", 1.5);
    auto field = part.child("UserFields").child("UserField");
    field.set("Align", std::int64_t{8});
    auto shape = part.child("Shapes").child("Shape");
    shape.set("ShowPart", true);
    auto model = slot.child("Definition", 1).child("Pattern").child("Model3D");
    model.set("Model3DFile", std::u16string{u"Parts/Model.step"});
    model.set("Model3DFile_Variable", std::u16string{u"%projectdir%/Parts/Model.step"});

    ConversionReport report;
    const auto without_report = schematic::write_dch(document);
    const auto binary = schematic::write_dch(document, {.diagnostics = {&report}});
    check(binary == without_report, "library notices do not change DCH bytes");
    const auto reopened = cache_in(schematic::read_dch(binary));
    const auto saved_slot = reopened.child("Slots").child("Slot");
    check(!reopened.child_count("PatternCategories") && !reopened.child_count("PadStyles")
        && !reopened.child_count("Patterns") && reopened.child("Categories").child("Category").text("Name") == u"Symbols"
        && saved_slot.child("Definition").child("Pattern").text("Pattern_CategoryName") == u"Connectors",
        "DCH keeps the component catalogue and footprint classification");
    const auto saved_footprint = saved_slot.child("Definition").child("Pattern");
    check(saved_footprint.number("Width") == 36. && saved_footprint.number("Height") == 21.,
        "DCH preserves footprint dimensions explicitly set in the editable model");
    check(saved_slot.child("Definition", 1).child("Pattern").child("Model3D").text("Model3DFile") == u"Parts/Model.step"
        && cache.child("Patterns").child_count("Pattern") == 1 && cache.child("PadStyles").child_count("PadStyle") == 2
        && cache.child("PatternCategories").child("Category").text("Name") == u"Connectors"
        && pin.number("SignalDelay") == 1.5 && part.text("Datasheet") == u"Symbol notes"
        && saved_slot.child("Definition").child("Part").text("Datasheet") == u"Symbol notes",
        "binary projection leaves the authored model intact");
    for (const std::string_view rule : {"standalone-library-resources", "default-pad-side",
            "footprint-reference-prefix", "footprint-datasheet", "cached-pin-delay",
            "cached-label-options", "cached-drawing-flags", "cached-secondary-model-path"})
        check(std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == rule && notice.severity == Severity::warning;
        }), "DCH reports each omitted authored library choice");
    check(std::ranges::any_of(report.notices, [](const auto& notice) {
        return notice.rule == "reconstructed-pattern-catalogue" && notice.severity == Severity::info;
    }), "DCH keeps the selection needed to recreate the omitted catalogue and its key");

    input.insert(input.find("</Categories>", input.find("Type=\"DipTrace-PatternLibrary\"")),
        R"(<Category Number="42"><Name>Independent</Name></Category>)");
    ConversionReport independent;
    (void)schematic::write_dch(read(input), {.diagnostics = {&independent}});
    check(std::ranges::any_of(independent.notices, [](const auto& notice) {
        return notice.rule == "unused-pattern-catalog" && notice.severity == Severity::warning;
    }), "DCH warns when an independent classification cannot be recreated from selections");
}

void check_embedded_library_output() {
    const auto document = read(embedded_symbol_source());
    const auto source = document.root().child("Schematic");
    const auto source_definition = source.child("CacheLib").child("Slots").child("Slot").child("Definition");
    const auto source_pattern = source_definition.child("Pattern");
    const auto source_pad = source_pattern.child("Pads").child("Pad", 1);
    const auto source_width = source_pattern.number("Width");
    ConversionReport report;
    const auto encoded = schematic::write_dchxml(document, {.version = 52, .diagnostics = {&report}});
    std::ostringstream stream;
    schematic::write_dchxml_to(stream, document, {.version = 52});
    check(stream.str() == encoded, "embedded library projection keeps the XML stream byte-identical");
    const auto reopened = read(encoded);
    const auto drawing = reopened.root().child("Schematic");
    const auto cache = drawing.child("CacheLib");
    const auto slot = cache.child("Slots").child("Slot");
    const auto definition = slot.child("Definition");
    const auto part = definition.child("Part");
    const auto pattern = definition.child("Pattern");
    const auto pads = pattern.child("Pads");
    const auto first = pads.child("Pad", 1);
    const auto second = pads.child("Pad", 2);
    const auto shape = pattern.child("Shapes").child("Shape", 1);
    const auto hole = pattern.child("Holes").child("Hole", 1);
    const auto dimension = pattern.child("Dimensions").child("Dimension");
    const auto pins = part.child("Pins");
    const auto connection = pattern.child("InternalConnections").child("IntCon");
    check(first.integer("Id") == 1 && second.integer("Id") == 2 && pads.child_count("Pad") == 4
        && first.boolean("Standard") && second.boolean("Sided")
        && pins.child("Pin").target("Pad") == first && pins.child("Pin", 1).target("Pad") == second
        && std::holds_alternative<UnresolvedReference>(pins.child("Pin", 2).get("Pad")),
        "DCHXML assigns positional pad keys and preserves standard style and the unavailable pad selection");
    check(shape.target("Pad") == first && dimension.target("Attachment1") == second && dimension.target("Attachment2") == hole
        && connection.target("Pad1") == first && connection.target("Pad2") == second
        && first.target("GroupRef") == pattern.child("Pattern_Groups").child("pt"),
        "DCHXML footprint-local links all follow the projected object keys");
    check(source_pad.integer("Id") == 0 && source_pad.number("X") == 15. && source_pattern.number("Width") == source_width
        && std::abs((second.number("X") - first.number("X")) - 6.) < 1e-12
        && std::abs((pattern.number("OriginX") - first.number("X")) - (6. - 15.)) < 1e-12,
        "frame preparation translates owned output geometry without editing the source");
    check(part.text("Name") == u"Sensor" && part.text("Component_CategoryName") == u"Symbols"
        && part.child("Suppliers").text("PartNumber") == u"S-1"
        && part.child("ModelBody").child("Line").text("Text") == u"Is=1E-14"
        && part.child("Pins").child("Pin").number("NameFontSize") == 6.5
        && drawing.child("DesignCache_Links").child("Link").target("Slot") == slot
        && cache.child("PadStyles").child_count("PadStyle") == 2,
        "cached symbol variants and independent resources reopen");
    check(schematic::write_dchxml(reopened, {.version = 52}) == encoded, "second embedded library write is stable");

    const auto older = read(schematic::write_dchxml(document, {.version = 46, .diagnostics = {&report}}));
    const auto legacy = older.root().child("Schematic").child("CacheLib").child("Slots").child("Slot").child("Definition");
    check(!legacy.child("Pattern").child("Shapes").child("Shape", 1).target("Pad")
        && legacy.child("Part").child("Pins").child("Pin").number("NameFontSize") == 6.
        && std::ranges::any_of(report.notices, [](const auto& notice) { return notice.rule == "shape-pad-id"; }),
        "older revision reports unavailable footprint links and rounds fonts");

    auto editable = source;
    auto links = editable.child("DesignCache_Links");
    const auto shared = links.child("Link").target("Slot");
    const auto alias = links.add("Link", {"DesignCacheLink", {{"SlotIndex", std::int64_t{0}}}, {}});
    editable.set("DesignCache_Count", std::int64_t{1});
    report.clear();
    const auto exported = read(schematic::write_dchxml(document, {.version = 52, .diagnostics = {&report}}));
    const auto projected = exported.root().child("Schematic");
    const auto projected_links = projected.child("DesignCache_Links");
    const auto first_slot = projected_links.child("Link").target("Slot").value();
    const auto second_slot = projected_links.child("Link", 1).target("Slot").value();
    const auto copied_definition = second_slot.child("Definition");
    check(alias.target("Slot") == shared && projected.integer("DesignCache_Count") == 1 && first_slot != second_slot
        && copied_definition.child("Part").child("Pins").child("Pin").target("Pad")
            == copied_definition.child("Pattern").child("Pads").child("Pad", 1)
        && std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == "cache-slot-alias" && notice.severity == Severity::warning
                && notice.paths == std::vector{alias.path()};
        }), "DCHXML reports a split cache alias and preserves the copied definition and its local pin target");
}

void check_inline_footprint_classification() {
    auto input = embedded_symbol_source();
    constexpr std::string_view catalogue = "<Categories><Category Number=\"41\"><Name>Connectors</Name></Category></Categories>";
    constexpr std::string_view selection = "<Category Index=\"41\"/>";
    input.erase(input.find(catalogue), catalogue.size());
    input.replace(input.find(selection), selection.size(), R"xml(<Category Index="41"><Name>Connectors</Name>
      <CategoryTypes><CategoryType><Type Index="11">Terminals</Type><SubType Index="5">Wide</SubType></CategoryType>
        <CategoryType><Type Index="29"/></CategoryType></CategoryTypes></Category>
        <PossibleNames><PossibleName>Alternate A</PossibleName><PossibleName>Alternate B</PossibleName></PossibleNames>)xml");
    const auto source = read(input);
    const auto verify = [](const Document& saved) {
        const auto cache = saved.root().child("Schematic").child("CacheLib");
        const auto definition = cache.child("Slots").child("Slot").child("Definition");
        const auto pattern = definition.child("Pattern"), types = pattern.child("Pattern_CategoryTypes");
        const auto type = types.child("CategoryType"), missing = types.child("CategoryType", 1);
        check(pattern.text("Pattern_CategoryName") == u"Connectors" && pattern.integer("Pattern_CategoryIndex") == 41
            && type.text("Type") == u"Terminals" && type.integer("TypeIndex") == 11
            && type.text("SubType") == u"Wide" && type.integer("SubTypeIndex") == 5
            && missing.text("Type").empty() && missing.integer("TypeIndex") == 29,
            "DCHXML keeps inline footprint keys, names and unavailable selectors");
        check(definition.child("Part").child("Pins").child("Pin").target("Pad") == pattern.child("Pads").child("Pad", 1),
            "inline classifications preserve the cached pin's target");
        const auto names = pattern.child("PossibleNames");
        check(names.child_count("PossibleName") == 2 && names.child("PossibleName").text("Name") == u"Alternate A"
            && names.child("PossibleName", 1).text("Name") == u"Alternate B", "alternate footprint names preserve their order");
        return type;
    };
    const auto xml = schematic::write_dchxml(source, {.version = 52});
    check(xml.find("<Category Number=\"41\"") == xml.npos && xml.find("<Category Index=\"41\"") != xml.npos
        && xml.find("<Category Index=\"24\"") != xml.npos,
        "current DCHXML keeps the footprint selection inline and the declared symbol catalogue");
    const auto reopened = read(xml);
    auto editable_type = verify(reopened);
    check(schematic::write_dchxml(reopened, {.version = 52}) == xml,
        "a repeated DCHXML save retains the inline classification without creating a catalogue");
    const auto older = schematic::write_dchxml(source, {.version = 46});
    check(older.find("<Category Number=\"41\"") != older.npos, "older DCHXML retains its catalogue projection");
    verify(read(older));
    for (const auto version : {46, 47, 48, 49, 50, 51, 52}) {
        const auto saved = schematic::write_dchxml(source, {.version = version});
        const auto pattern_start = saved.find("<Pattern PatternStyle=");
        const auto names = saved.find("<PossibleNames>", pattern_start);
        const auto category = saved.find("<Category Index=\"41\"", pattern_start);
        check(names < category && category < saved.find("</Pattern>", pattern_start),
            "DCHXML writes alternate names before the footprint category");
    }

    editable_type.set("SubTypeIndex", std::int64_t{-1});
    const auto allocated = schematic::write_dchxml(reopened, {.version = 52});
    const auto assigned = read(allocated).root().child("Schematic").child("CacheLib").child("Slots").child("Slot")
        .child("Definition").child("Pattern").child("Pattern_CategoryTypes").child("CategoryType");
    check(allocated.find("<Category Number=\"41\"") != allocated.npos
        && assigned.text("SubType") == u"Wide" && assigned.integer("SubTypeIndex") >= 0,
        "a named unassigned subtype receives a usable key on export");
}

void check_footprint_frame_survives_binary_saves() {
    std::string source(input);
    constexpr std::string_view empty_patterns = "<PadStyles/><Patterns/>";
    source.replace(source.find(empty_patterns), empty_patterns.size(), R"xml(
    <PadStyles><PadStyle Name="Fine pad" Type="Surface">
      <MainStack Shape="Rectangle" Width="0.1" Height="0.1"/>
    </PadStyle></PadStyles>
    <Patterns><Pattern PatternStyle="Fine footprint" Width="2.1001" Height="0.1">
      <Name>Fine footprint</Name><Origin X="0.1" Y="0"/><DefPad Style="Fine pad"/>
      <Pads><Pad Id="0" Style="Fine pad" X="-1" Y="0"/>
        <Pad Id="1" Style="Fine pad" X="1.0001" Y="0"/></Pads>
    </Pattern></Patterns>)xml");
    const auto empty_symbols = source.rfind("<Components/>");
    source.replace(empty_symbols, std::string_view("<Components/>").size(), R"xml(
    <Components><Component ComponentStyle="Fine symbol"><Part><Name>Fine symbol</Name>
      <Pins><Pin X="0" Y="0" PadId="0"/><Pin X="1" Y="0" PadId="1"/></Pins>
      <Pattern Style="Fine footprint"/>
    </Part></Component></Components>)xml");
    source.insert(source.find("<SheetSettings>"), "<DesignCache Count=\"1\"/>");
    const auto definition = [](const Document& doc) {
        return doc.root().child("Schematic").child("CacheLib").child("Slots").child("Slot").child("Definition");
    };
    const auto source_document = read(source);
    auto current = schematic::read_dch(schematic::write_dch(source_document, {.version = 46}));
    const auto verify = [&](const Document& doc) {
        const auto part = definition(doc);
        const auto footprint = part.child("Pattern");
        const auto pads = footprint.child("Pads");
        const auto origin = footprint.number("OriginX");
        for (const auto& pad : pads.children("Pad"))
            check(pad.child_count("PadPoints_New") == 0, "an empty schematic pad contour stays absent across formats");
        check(std::abs((pads.child("Pad", 1).number("X") - origin) + 3.3) < 1e-12
            && std::abs((pads.child("Pad", 2).number("X") - origin) - 2.7003) < 1e-12,
            "recentering must keep each pad position relative to the authored footprint origin");
        check(part.child("Part").child("Pins").child("Pin", 1).target("Pad") == pads.child("Pad", 2),
            "the schematic pin still selects the same footprint pad");
    };
    verify(source_document);
    verify(current);
    for (const int version : {46, 52}) {
        for (int pass = 0; pass < 3; ++pass) {
            const auto xml = read(schematic::write_dchxml(current, {.version = version}));
            verify(xml);
            current = schematic::read_dch(schematic::write_dch(xml, {.version = 46}));
            verify(current);
        }
    }
    for (int pass = 0; pass < 3; ++pass) {
        const auto text = schematic::read_asc(schematic::write_asc(current, {.version = 46}));
        verify(text);
        current = schematic::read_dch(schematic::write_dch(text, {.version = 46}));
        verify(current);
    }

    const auto near_center = source_document.clone();
    auto footprint = definition(near_center).child("Pattern");
    const auto pads = footprint.child("Pads");
    constexpr double origin_after_unit_conversion = -3.571900000000001;
    footprint.set("OriginX", origin_after_unit_conversion);
    pads.child("Pad", 2).set("X", 3.00005);
    for (const int version : {46, 52}) {
        const auto xml = schematic::write_dchxml(near_center, {.version = version});
        const auto saved = read(xml);
        const auto pattern = definition(saved).child("Pattern");
        check(std::abs(pattern.number("OriginX") - origin_after_unit_conversion) < 1e-12
            && std::abs(pattern.child("Pads").child("Pad", 2).number("X") - 3.00005) < 1e-12,
            "an origin just off the storage grid keeps its existing footprint frame");
        check(schematic::write_dchxml(saved, {.version = version}) == xml,
            "display conversion does not introduce a second footprint reframe");
    }
}

void check_asc_extent_uses_saved_geometry() {
    std::string source(input);
    constexpr std::string_view empty_patterns = "<PadStyles/><Patterns/>";
    source.replace(source.find(empty_patterns), empty_patterns.size(), R"xml(
    <PadStyles><PadStyle Name="Default pad" Type="Surface">
      <MainStack Shape="Rectangle" Width="0.1" Height="0.1"/>
    </PadStyle></PadStyles>
    <Patterns><Pattern PatternStyle="Fine geometry" Width="5" Height="7">
      <Name>Fine geometry</Name><Origin X="0.000003" Y="0"/><DefPad Style="Default pad"/>
      <Shapes><Shape Id="1" Type="Line" Layer="Top Silk"><Points>
        <Point X="0" Y="0"/><Point X="0.00004" Y="1"/>
      </Points></Shape></Shapes>
    </Pattern></Patterns>)xml");
    const auto empty_symbols = source.rfind("<Components/>");
    source.replace(empty_symbols, std::string_view("<Components/>").size(), R"xml(
    <Components><Component ComponentStyle="Fine geometry"><Part><Name>Fine geometry</Name>
      <Pattern Style="Fine geometry"/>
    </Part></Component></Components>)xml");
    source.insert(source.find("<SheetSettings>"), "<DesignCache Count=\"1\"/>");
    const auto pattern = [](const Document& doc) {
        return doc.root().child("Schematic").child("CacheLib").child("Slots").child("Slot")
            .child("Definition").child("Pattern");
    };
    const auto document = read(source);
    check(std::abs(pattern(document).number("Width") - .00012) < 1e-14 && pattern(document).number("Height") == 3.,
        "DCHXML loading measures the physical footprint rather than using its displayed dimensions");
    const auto binary = schematic::read_dch(schematic::write_dch(document));
    check(pattern(binary).number("Width") == .0001 && pattern(binary).number("Height") == 3.,
        "the first binary output saves the dimensions calculated on XML import");
    auto without_body = source;
    const auto shapes_start = without_body.find("<Shapes><Shape Id=\"1\" Type=\"Line\" Layer=\"Top Silk\">");
    const auto shapes_end = without_body.find("</Shapes>", shapes_start) + std::string_view{"</Shapes>"}.size();
    without_body.erase(shapes_start, shapes_end - shapes_start);
    const auto empty = read(without_body);
    check(pattern(empty).number("Width") == 15. && pattern(empty).number("Height") == 21.,
        "an empty DCHXML footprint retains its supplied selection dimensions");
    auto reopened = schematic::read_asc(schematic::write_asc(document));
    for (int pass = 0; pass < 3; ++pass) {
        const auto footprint = pattern(reopened);
        const auto points = footprint.child("Shapes").child("Shape", 1).child("Points_New");
        const auto span = points.child("pt", 1).number("X") - points.child("pt").number("X");
        check(footprint.number("Width") == .0002 && std::abs(span - footprint.number("Width")) < 1e-14,
            "ASC saves the selection width of the stored line points on the first pass");
        reopened = schematic::read_asc(schematic::write_asc(reopened));
    }
    check(std::abs(pattern(document).number("Width") - .00012) < 1e-14,
        "measuring an ASC footprint does not change the live document");
}

void check_cached_slot_path_omissions() {
    const auto document = read(embedded_symbol_source());
    const auto slots_of = [](const Document& design) {
        return design.root().child("Schematic").child("CacheLib").child("Slots");
    };
    auto slots = slots_of(document);
    auto populated = slots.child("Slot");
    populated.update({{"LibPath", u"library/cache.eli"}, {"VariablePath", u"%projectdir%/library/cache.eli"}});
    const auto empty = slots.add("Slot", {"LibrarySlot", {
        {"LibPath", u"libraries/parts.eli"}, {"Model3DFile_Variable", u"models/enclosure.step"}}, {}});
    (void)slots.add("Slot", {"LibrarySlot", {{"LibPath", u""}, {"Model3DFile_Variable", u""}}, {}});

    ConversionReport report;
    const auto encoded = schematic::write_dchxml(document, {.version = 52, .diagnostics = {&report}});
    check(encoded == schematic::write_dchxml(document, {.version = 52}), "slot path notices do not change DCHXML bytes");
    for (const std::string_view rule : {"cache-slot-path", "unattached-model-path"}) {
        check(std::ranges::count_if(report.notices, [&](const auto& notice) {
            return notice.rule == rule;
        }) == 1 && std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == rule && notice.severity == Severity::warning
                && notice.paths == std::vector{empty.path()};
        }), "DCHXML reports the omitted authored slot path at its owner");
    }
    const auto reopened = slots_of(read(encoded));
    const auto styles = read(encoded).root().child("Schematic").child("CacheLib").child("ComponentStyles");
    const auto restored = styles.child("Slot", empty.ordinal() - 1);
    const auto restored_populated = reopened.child("Slot");
    check(restored_populated.text("LibPath") == u"library/cache.eli"
        && restored_populated.text("VariablePath") == u"%projectdir%/library/cache.eli",
        "DCHXML 5.3 preserves both paths on a populated slot");
    const auto older = slots_of(read(schematic::write_dchxml(document, {.version = 46})));
    check(older.child("Slot").text("LibPath").empty(), "older DCHXML omits the cached path");
    check(reopened.child_count("Slot") == 1 && styles.child_count("Slot") == slots.child_count("Slot")
        && !restored.child_count("Definition")
        && restored.text("LibPath").empty() && restored.get("Model3DFile_Variable", u"") == Value{u""}
        && empty.text("LibPath") == u"libraries/parts.eli"
        && empty.text("Model3DFile_Variable") == u"models/enclosure.step",
        "empty slots reopen and source paths remain editable");
}

RecordInit sample_pad_terminal() {
    return {"PadTerminal", {{"Type", std::int64_t{2}}, {"X", .25}, {"Y", 0.}, {"Angle", 0.},
        {"ShapeWidth", 1.}, {"ShapeHeight", 2.}, {"ShapeCorner", 0.}}, {}};
}

void check_empty_pad_terminal_output() {
    auto document = read(embedded_symbol_source());
    const auto pad_of = [](const Document& design) {
        return design.root().child("Schematic").child("CacheLib").child("Slots").child("Slot")
            .child("Definition").child("Pattern").child("Pads").child("Pad", 1);
    };
    auto terminal = pad_of(document).add("PadTerminal", sample_pad_terminal());
    terminal.set("Type", std::int64_t{-1});
    for (const auto version : {46, 48, 52}) {
        const auto output = schematic::write_dchxml(document, {.version = version});
        check(output.find(version == 52 ? "Shape=\"None\"" : "Shape=\"-1\"") != output.npos,
            "DCHXML writes the destination profile's empty terminal shape");
        const auto saved = pad_of(read(output)).child("PadTerminal");
        check(saved.integer("Type") == -1 && saved.number("ShapeWidth") == terminal.number("ShapeWidth"),
            "the empty terminal type and its dimensions reopen intact");
    }
}

void check_default_mask_paste_round_trip() {
    const auto pattern = [](const Document& document) {
        return document.root().child("Schematic").child("CacheLib").child("Slots").child("Slot")
            .child("Definition").child("Pattern");
    };
    const auto defaults = read(embedded_symbol_source());
    const auto custom = defaults.clone();
    const auto apply_to = pattern(custom);
    auto pad = apply_to.child("Pads").child("Pad", 1);
    pad.update({{"PadMask_EdgeGap", 1.5}, {"CustomSwell_New", 0.}, {"DisableBottomPaste", std::int64_t{2}}});
    auto other = apply_to.child("Pads").child("Pad", 2);
    (void)other.child("PadMask_TopSegments").add("pt", {"PasteSegment",
        {{"X1", -1.}, {"Y1", -2.}, {"X2", 1.}, {"Y2", 2.}}, {}});

    for (const auto version : schematic::xml_write_versions()) {
        for (const auto units : {LengthUnit::mm, LengthUnit::mil, LengthUnit::inch}) {
            const schematic::XmlOutputContext context{.version = version, .units = units};
            const auto plain = schematic::write_dchxml(defaults, context);
            check(plain.find("<MaskPaste") == std::string::npos, "DCHXML omits an all-default mask and paste block");
            const auto reopened = read(plain);
            const auto saved = pattern(reopened);
            for (const auto& owner : {saved, saved.child("Pads").child("Pad", 1)})
                check(owner.number("PadMask_EdgeGap") == .9 && owner.number("PadMask_SegmentGap") == .6
                    && owner.number("PadMask_SegmentSide") == 3., "omitted lengths reopen at exact shared defaults");
            check(schematic::write_dchxml(reopened, context).find("<MaskPaste") == std::string::npos,
                "repeated saves keep the default omission");

            const auto explicit_xml = schematic::write_dchxml(custom, context);
            const auto recovered = read(explicit_xml);
            const auto saved_pads = pattern(recovered).child("Pads");
            const auto nondefault = saved_pads.child("Pad", 1);
            const auto segments = saved_pads.child("Pad", 2).child("PadMask_TopSegments");
            const LengthScale scale(units);
            check(explicit_xml.find("<MaskPaste") != std::string::npos
                && nondefault.number("PadMask_EdgeGap") == scale.to_shared(scale.from_shared(1.5))
                && nondefault.number("PadMask_SegmentSide") == 3.
                && nondefault.number("CustomSwell_New") == 0. && nondefault.integer("DisableBottomPaste") == 2
                && segments.child_count("pt") == 1, "explicit mask and paste state and opening geometry remain available");
        }
    }
}

void check_inactive_pad_geometry() {
    auto xml = embedded_symbol_source();
    constexpr std::string_view stack = R"xml(<MainStack Shape="rectangle" Width="1.5" Height="2"/>)xml";
    xml.replace(xml.find(stack), stack.size(), R"xml(
        <MainStack Shape="rectangle" Width="1.5" Height="2">
          <Points><Point X="-1" Y="-1"/><Point X="1" Y="-1"/><Point X="0" Y="1"/></Points>
        </MainStack>)xml");
    auto document = read(xml);
    const auto definition = [](const Document& design) {
        return design.root().child("Schematic").child("CacheLib").child("Slots").child("Slot").child("Definition");
    };
    const auto source_pattern = definition(document).child("Pattern");
    const auto pads = source_pattern.child("Pads");
    auto source_pad = pads.child("Pad", 1);
    auto point = source_pad.child("PadPoints_New").child("pt", 2);
    point.set("X", 1.5);
    auto unavailable = definition(document).child("Part").child("Pins").child("Pin", 2);
    unavailable.set("Pad", Null{});
    auto inactive = source_pad.copy_to(pads, "Pad", 2);
    inactive.update({{"Id", std::int64_t{771}}, {"Number_New", std::int64_t{-1}}});
    const auto terminal = inactive.add("PadTerminal", sample_pad_terminal());
    unavailable.set("Pad", inactive);
    const auto empty = pads.child("Pad", 0).copy_to(pads, "Pad", 3);
    auto locked = empty.copy_to(pads, "Pad", 4);
    locked.set("Locked", true);
    auto terminal_only = empty.copy_to(pads, "Pad", 5);
    (void)terminal_only.add("PadTerminal", sample_pad_terminal());
    auto blank_boundary = pads.child("Pad");
    blank_boundary.set("PadAngle", std::numbers::pi);
    auto boundary = pads.child("Pad", pads.child_count("Pad") - 1);
    boundary.update({{"StringNumber", u"Spare"}, {"X", -2.}});

    for (const auto version : {46, 52}) {
        ConversionReport report;
        const auto bytes = schematic::write_dchxml(document, {.version = version, .diagnostics = {&report}});
        check(bytes == schematic::write_dchxml(document, {.version = version}),
            "reporting inactive terminal omissions leaves the XML projection unchanged");
        const auto reopened = read(bytes);
        const auto saved = definition(reopened);
        const auto pattern = saved.child("Pattern");
        const auto pad = pattern.child("Pads").child("Pad", 1);
        const auto points = pad.child("PadPoints_New");
        check(pattern.integer("PadShape") == 2 && pad.integer("PadShape_New") == 2
            && pattern.child("PadPoints").child("pt", 2).number("X") == 0.
            && points.child_count("pt") == 3 && points.child("pt", 2).number("X") == 1.5
            && points.child("pt", 1).number("Y") == 3.
            && saved.child("Part").child("Pins").child("Pin").target("Pad") == pad,
            "inactive explicit vertices remain distinct from the default style and preserve pin assignments");
        const auto warnings = std::ranges::count_if(report.notices, [&](const auto& notice) {
            if (notice.rule != "pad-standard-style") return false;
            check(notice.severity == Severity::warning && notice.paths == std::vector{source_pad.path()},
                "the inferred default-style warning names the actual pad once");
            return true;
        });
        check(pad.boolean("Standard") == (version >= 52) && warnings == (version < 52 ? 1 : 0),
            "older XML reports the inferred default-style choice while current XML preserves it");
        check(std::ranges::count_if(report.notices, [&](const auto& notice) {
            return notice.rule == "inactive-pad-terminals" && notice.severity == Severity::warning
                && notice.operation == Operation::export_ && notice.paths == std::vector{inactive.path()};
        }) == 1 && pad.child_count("PadTerminal") == 0,
            "an omitted cached pad reports its terminal geometry once at the saved owner");
        check(std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == "inactive-pad-terminals" && notice.paths == std::vector{terminal_only.path()};
        }), "a terminal on an otherwise empty cached slot still reports terminal loss");
        std::vector<std::string> omitted;
        for (const auto& notice : report.notices) if (notice.rule == "inactive-cached-pad") {
            check(notice.severity == Severity::warning && notice.operation == Operation::export_,
                  "inactive cached pad content loss is an export warning");
            omitted.insert(omitted.end(), notice.paths.begin(), notice.paths.end());
        }
        check(omitted == std::vector{inactive.path(), locked.path(), boundary.path()},
            "inactive slots with saved data report cached pad loss, including the final boundary");
        const auto reopened_pads = pattern.child("Pads");
        const auto reopened_boundary = reopened_pads.child("Pad", reopened_pads.child_count("Pad") - 1);
        check(reopened_boundary.text("StringNumber").empty() && reopened_boundary.number("X") == 0.,
            "XML still omits the nonphysical boundary pad");
    }
    check(source_pad.boolean("Standard") && point.number("X") == 1.5
        && terminal.number("ShapeHeight") == 2. && inactive.child_count("PadTerminal") == 1,
        "export leaves the edited pad and inactive terminal intact");
    const auto binary = schematic::read_dch(schematic::write_dch(document));
    const auto binary_pads = definition(binary).child("Pattern").child("Pads");
    const auto binary_boundary = binary_pads.child("Pad", binary_pads.child_count("Pad") - 1);
    check(binary_boundary.text("StringNumber") == u"Spare" && binary_boundary.number("X") == -2.,
        "DCH retains the saved data of the inactive boundary pad");
    const auto saved_inactive = definition(binary).child("Pattern").child("Pads").child("Pad", 2);
    check(saved_inactive.integer("Number_New") == -1 && saved_inactive.child("PadTerminal").number("ShapeHeight") == 2.,
        "DCH retains the terminal attached to a saved inactive pad");

    const auto xml_from_binary = read(schematic::write_dchxml(binary, {.version = 46}));
    const auto projected = definition(xml_from_binary);
    const auto live = projected.child("Pattern").child("Pads");
    const auto pins = projected.child("Part").child("Pins");
    check(live.child("Pad", 1).integer("Id") == 1 && live.child("Pad", 2).integer("Id") == 2
        && pins.child("Pin").target("Pad") == live.child("Pad", 1)
        && pins.child("Pin", 1).target("Pad") == live.child("Pad", 2)
        && std::holds_alternative<UnresolvedReference>(pins.child("Pin", 2).get("Pad"))
        && pins.child("Pin", 2).integer("Number") > 2,
        "an omitted pad uses a missing key beyond the live pad positions");
}

void check_grouped_placement_reuses_cached_symbol() {
    auto source = std::string(input);
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
    <Components><Part Id="71" ComponentStyle="Grouped" Sheet="3" Angle="1.5707963267948966">
      <RefDes>U1</RefDes><Pins><Pin/></Pins>
    </Part></Components>)xml");
    source.replace(source.rfind(empty), empty.size(), R"xml(
    <Components><Component ComponentStyle="Grouped"><Part RefDes="U">
      <Name>Grouped symbol</Name>
      <Pins><Pin X="0" Y="0" Group="7"/></Pins>
      <Shapes><Shape Type="Line" Group="7"><Points><Point X="1" Y="1"/><Point X="3" Y="1"/></Points></Shape></Shapes>
      <Groups><Item Id="7" X="2" Y="-1"/></Groups>
    </Part></Component></Components>)xml");

    const auto output = schematic::write_dchxml(read(source), {.version = 52});
    const auto reopened = read(output);
    const auto design = reopened.root().child("Schematic");
    const auto cache = design.child("CacheLib");
    const auto slots = cache.child("ComponentStyles");
    check(cache.child("Slots").child_count("Slot") == 0 && slots.child_count("Slot") == 1,
        "the rotated placement reuses a supplemental grouped symbol");
    const auto cached = slots.child("Slot").child("Definition").child("Part");
    const auto group = cached.child("Groups").child("pt");
    const auto placed = design.child("Components").child("Part");
    check(placed.child("Pins").child("Pin").integer("Group") == 0
        && cached.child("Pins").child("Pin").target("GroupRef") == group
        && cached.child("Shapes").child("Shape").target("GroupRef") == group
        && group.number("X") == 6. && group.number("Y") == 3.,
        "group geometry and member assignments survive the match");
    check(schematic::write_dchxml(reopened, {.version = 52}) == output, "the next save keeps the same cached definition");
    ConversionReport report;
    const auto binary = schematic::read_dch(schematic::write_dch(reopened, {.diagnostics = {&report}}));
    const auto saved = binary.root().child("Schematic");
    check(saved.child("CacheLib").child("Slots").child_count("Slot") == 0
        && saved.child("Components").child("Part").child("Pins").child("Pin").integer("Group") == 0,
        "binary keeps the placed member selector and stores no artificial cache slot");
    check(std::ranges::any_of(report.notices, [](const auto& notice) {
        return notice.rule == "supplemental-component-styles" && notice.severity == Severity::warning;
    }), "warns about the independent local group table omitted by binary output");
}

void check_placement_datasheet_stability() {
    std::string source(input);
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
    <Components><Part Id="71" ComponentStyle="Placed" Sheet="3">
      <RefDes>U1</RefDes><Pins><Pin/></Pins>
    </Part></Components>)xml");
    source.replace(source.rfind(empty), empty.size(), R"xml(
    <Components><Component ComponentStyle="Placed"><Part RefDes="U">
      <Name>Sensor</Name><Datasheet>sensor.pdf</Datasheet><Pins><Pin X="0" Y="0"/></Pins>
    </Part></Component></Components>)xml");
    const auto design = [](const Document& doc) { return doc.root().child("Schematic"); };
    const auto slots = [&](const Document& doc) { return design(doc).child("CacheLib").child("Slots"); };
    for (const int version : {schematic::xml_default_write_version(), 52}) {
        auto current = read(source);
        for (int pass = 0; pass < 3; ++pass) {
            check(slots(current).child_count("Slot") == 0
                && current.root().child("Schematic").child("CacheLib").child_count("ComponentStyles") == 0
                && design(current).child("Components").child("Part").text("Datasheet") == u"sensor.pdf",
                "placement link stays editable without gaining cached copies");
            ConversionReport report;
            const auto saved = schematic::read_dch(schematic::write_dch(current, {.diagnostics = {&report}}));
            check(std::ranges::none_of(report.notices, [](const auto& notice) {
                return notice.rule == "cached-symbol-datasheet";
            }), "no independent datasheet is lost");
            current = read(schematic::write_dchxml(saved, {.version = version}));
        }
    }

    auto active_source = source;
    active_source.insert(active_source.find("<SheetSettings>"), "<DesignCache Count=\"1\"/>");
    const auto active = read(active_source);
    auto active_symbol = slots(active).child("Slot").child("Definition").child("Part");
    check(active_symbol.text("Datasheet") == u"sensor.pdf" && active_symbol.text("ModelNote") == u"sensor.pdf",
        "the old cached field name reads the same datasheet property");
    active_symbol.set("ModelNote", u"cached.pdf");
    ConversionReport report;
    const auto binary = schematic::read_dch(schematic::write_dch(active, {.diagnostics = {&report}}));
    check(active_symbol.text("Datasheet") == u"cached.pdf"
        && slots(binary).child("Slot").child("Definition").child("Part").text("Datasheet") == u"cached.pdf"
        && std::ranges::none_of(report.notices, [](const auto& notice) {
            return notice.rule == "cached-symbol-datasheet";
        }), "binary preserves the independently edited cached link");

    for (const int version : {schematic::xml_default_write_version(), 52}) {
        const auto reopened = read(schematic::write_dchxml(binary, {.version = version}));
        check(slots(reopened).child_count("Slot") == 1
            && slots(reopened).child("Slot").child("Definition").child("Part").text("Datasheet") == u"cached.pdf"
            && design(reopened).child("Components").child("Part").text("Datasheet") == u"sensor.pdf",
            "each XML revision preserves independent cached and placed links");
    }
    ConversionReport ascii;
    const auto reopened_ascii = schematic::read_asc(schematic::write_asc(binary, {.diagnostics = {&ascii}}));
    check(slots(reopened_ascii).child("Slot").child("Definition").child("Part").text("Datasheet").empty()
        && design(reopened_ascii).child("Components").child("Part").text("Datasheet") == u"sensor.pdf"
        && std::ranges::any_of(ascii.notices, [](const auto& notice) {
            return notice.rule == "cached-symbol-datasheet" && notice.severity == Severity::warning;
        }), "ASC reports the missing cached link and keeps the placed link");

    source.insert(source.find("</Part></Components>") + std::string_view{"</Part>"}.size(), R"xml(
    <Part Id="72" ComponentStyle="Placed" Sheet="3">
      <RefDes>U2</RefDes><Datasheet>replacement.pdf</Datasheet><Pins><Pin/></Pins>
    </Part>)xml");
    const auto distinct = read(source);
    check(distinct.root().child("Schematic").child("CacheLib").child("ComponentStyles")
               .child("Slot").child("Definition").child("Part").text("Datasheet") == u"sensor.pdf"
        && design(distinct).child("Components").child("Part", 1).text("Datasheet") == u"replacement.pdf",
        "overridden placements leave the style's own datasheet independent");

    constexpr std::string_view style_link = "<Datasheet>sensor.pdf</Datasheet>";
    source.erase(source.find(style_link), style_link.size());
    const auto placements_only = read(source);
    check(design(placements_only).child("CacheLib").child_count("ComponentStyles") == 0,
        "a blank supplemental style has no independent link to retain");
    for (const auto other_link : {u"", u"replacement.pdf"}) {
        const auto edited = placements_only.clone();
        const auto parts = design(edited).child("Components");
        parts.child("Part").set("Datasheet", u"sensor.pdf");
        parts.child("Part", 1).set("Datasheet", other_link);
        for (const int version : {46, 52}) {
            const auto saved = schematic::write_dchxml(edited, {.version = version});
            if (version == 52)
                check(saved.find(style_link) > saved.find("<Schematic>"),
                    "a generated style does not take one placement's link as an independent default");
            const auto reopened = read(saved);
            const auto reopened_parts = design(reopened).child("Components");
            check(design(reopened).child("CacheLib").child_count("ComponentStyles") == 0
                && reopened_parts.child("Part").text("Datasheet") == u"sensor.pdf"
                && reopened_parts.child("Part", 1).text("Datasheet") == other_link,
                "differing placed links round trip without adding a cached link");
            check(schematic::write_dchxml(reopened, {.version = version}) == saved,
                "differing placed links stabilize on the first save");
        }
    }
}

void check_component_styles_respect_cache_boundary() {
    auto source = std::string(input);
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
    <DesignCache Count="1"/>
    <Components>
      <Part Id="71" Sheet="3" ComponentStyle="Active"><RefDes>U1</RefDes><Pins><Pin/></Pins></Part>
      <Part Id="72" Sheet="3" ComponentStyle="Placed"><RefDes>U2</RefDes><Pins><Pin/></Pins></Part>
    </Components>)xml");
    source.replace(source.rfind(empty), empty.size(), R"xml(
    <Components>
      <Component ComponentStyle="Active"><Part RefDes="U"><Name>Base</Name>
        <Pins><Pin X="0" Y="0" Length="2"/></Pins></Part></Component>
      <Component ComponentStyle="Placed"><Part RefDes="U"><Name>Base</Name><Datasheet>example.pdf</Datasheet>
        <Pins><Pin X="0" Y="0" Length="3.5"/></Pins></Part></Component>
      <Component ComponentStyle="Unused"><Part RefDes="U"><Name>Unused definition</Name></Part></Component>
    </Components>)xml");
    const auto design = [](const Document& doc) { return doc.root().child("Schematic"); };
    const auto second = [&](const Document& doc) { return design(doc).child("Components").child("Part", 1); };
    const auto retains_placement = [&](const Document& doc) {
        const auto part = second(doc);
        return part.text("Datasheet") == u"example.pdf" && part.child("Pins").child("Pin").number("Length") == 10.5;
    };
    const auto model = read(source);
    const auto cache = design(model).child("CacheLib");
    const auto resources = cache.child("ComponentStyles").children("Slot");
    check(cache.child("Slots").child_count("Slot") == 1 && resources.size() == 1
        && resources.front().child("Definition").child("Part").text("Name") == u"Unused definition"
        && retains_placement(model), "only independent supplemental data needs a separate model resource");
    for (const int version : {46, 52}) {
        const auto saved = schematic::write_dchxml(model, {.version = version});
        const auto reopened = read(saved);
        check(retains_placement(reopened) && design(reopened).child("CacheLib").child("ComponentStyles").child_count("Slot") == 1,
            "XML recreates the placed style and keeps the independent definition");
        auto current = model.clone();
        std::vector<std::uint8_t> stable;
        for (int pass = 0; pass < 3; ++pass) {
            const auto bytes = schematic::write_dch(current);
            const auto binary = schematic::read_dch(bytes);
            check(retains_placement(binary) && design(binary).child("CacheLib").child("Slots").child_count("Slot") == 1,
                "the binary cache contains only the active entry and placed values remain");
            if (pass == 1) stable = bytes;
            if (pass == 2) check(bytes == stable, "mixed saves do not grow the binary cache");
            current = read(schematic::write_dchxml(binary, {.version = version}));
        }
    }
    ConversionReport report;
    const auto asc = schematic::read_asc(schematic::write_asc(model, {.diagnostics = {&report}}));
    check(retains_placement(asc) && design(asc).child("CacheLib").child("Slots").child_count("Slot") == 1
        && std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "supplemental-component-styles" && notice.severity == Severity::warning;
        }), "ASC omits the independent unused style with a warning and keeps placed data");
}

void check_supplemental_literal_symbol_text() {
    auto source = std::string(input);
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
    <DesignCache Count="0"/>
    <Components>
      <Part Id="71" Sheet="3" ComponentStyle="Literal" Angle="1.5707963267948966">
        <RefDes>U1</RefDes><Pins><Pin/></Pins>
      </Part>
    </Components>)xml");
    source.replace(source.rfind(empty), empty.size(), R"xml(
    <Components>
      <Component ComponentStyle="Literal"><Part RefDes="U"><Name>Control</Name>
        <Pins><Pin X="0" Y="0" Length="2"/></Pins>
        <Shapes><Shape Type="Text" TextShow="Any Text" FontSize="7" FontColor="11">
          <Points><Point X="5" Y="-6"/></Points>
          <TextLines><TextLine>Clock</TextLine><TextLine>input</TextLine></TextLines>
        </Shape></Shapes>
      </Part></Component>
    </Components>)xml");
    const auto model = read(source);
    const auto cache_library = [](const Document& doc) {
        return doc.root().child("Schematic").child("CacheLib");
    };
    const auto drawing = [](const Document& doc) {
        return doc.root().child("Schematic").child("Components").child("Part").child("Shapes").child("Shape");
    };
    const auto original = drawing(model);
    const auto anchor = original.child("Points_New").child("pt");
    const auto verify = [&](const Document& doc) {
        check(cache_library(doc).child_count("ComponentStyles") == 0,
            "the placed literal caption needs no independent style");
        const auto placed = drawing(doc);
        const auto lines = placed.child("TextLine").children("pt");
        const auto position = placed.child("Points_New").child("pt");
        check(lines.size() == 2 && lines[0].text("Text") == u"Clock" && lines[1].text("Text") == u"input"
            && position.number("X") == anchor.number("X") && position.number("Y") == anchor.number("Y")
            && placed.integer("FontColor") == 11 && placed.number("TextAngle") == original.number("TextAngle"),
            "placed literal caption preserves ordered lines, rotation, color and anchor");
    };
    verify(model);
    for (const int version : {46, 48, 52}) {
        const auto saved = schematic::write_dchxml(model, {.version = version});
        const auto reopened = read(saved);
        verify(reopened);
        check(schematic::write_dchxml(reopened, {.version = version}) == saved,
            "supplemental caption styles stabilize on the first save");
    }

    constexpr std::string_view literal = R"(TextShow="Any Text")";
    source.replace(source.find(literal), literal.size(), R"(TextShow="Name")");
    const auto bound = read(source);
    const auto cache = cache_library(bound).child("ComponentStyles").children("Slot");
    check(cache.size() == 1 && drawing(bound).child("TextLine").child("pt").text("Text") == u"Control"
        && cache.front().child("Definition").child("Part").child("Shapes").child("Shape")
            .child("TextLine").child("pt").text("Text") == u"Clock",
        "a field-bound caption retains independent cached fallback text");
}

void check_supplemental_multipart_styles_share_a_footprint() {
    constexpr std::string_view fixture = R"xml(<Source Type="DipTrace-Schematic" Version="5.3.5.1" Units="mm">
      <Library Type="DipTrace-ComponentLibrary" Version="5.3.5.1" Units="mm">
        <Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mm">
          <PadStyles><PadStyle Name="Basic" Type="Surface">
            <MainStack Shape="Rectangle" Width="1" Height="1"/>
          </PadStyle></PadStyles>
          <Patterns><Pattern PatternStyle="Footprint" Type="Free"><Name>Package</Name>
            <DefPad Style="Basic"/><Pads>
              <Pad Id="1" Style="Basic" X="0" Y="0"><Number>1</Number></Pad>
              <Pad Id="2" Style="Basic" X="2" Y="0"><Number>2</Number></Pad>
            </Pads></Pattern></Patterns>
        </Library>
        <Components>
          <Component ComponentStyle="First"><Part RefDes="U" PartType="Normal"><Name>Device</Name><PartName>A</PartName>
            <Pins><Pin X="0" Y="0" PadId="1"><Name>First signal</Name></Pin></Pins>
            <Pattern Style="Footprint"/>
          </Part></Component>
          <Component ComponentStyle="Second"><Part RefDes="U" PartType="Normal"><Name>Device</Name><PartName>B</PartName>
            <Pins><Pin X="0" Y="0" PadId="2"><Name>Second signal</Name></Pin></Pins>
            <Pattern Style="Footprint"/>
          </Part></Component>
        </Components>
      </Library>
      <Schematic><DesignCache Count="0"/><Components>
        <Part Id="1" ComponentStyle="First" Sheet="0"><RefDes>U1</RefDes><PartName>A</PartName><Pins><Pin/></Pins></Part>
        <Part Id="2" ComponentStyle="Second" Sheet="0"><RefDes>U1</RefDes><PartName>B</PartName><Pins><Pin/></Pins></Part>
      </Components><SheetSettings><ActiveSheet>0</ActiveSheet><Sheets>
        <Sheet><Id>0</Id><Name>Sheet</Name><Type>Normal</Type></Sheet>
      </Sheets></SheetSettings><Settings/></Schematic>
    </Source>)xml";
    std::string source(fixture);
    constexpr std::string_view placeholder = "<Settings/>";
    const auto settings = input.find("<Settings");
    const auto settings_end = input.find("</Settings>", settings) + std::string_view{"</Settings>"}.size();
    source.replace(source.find(placeholder), placeholder.size(), input.substr(settings, settings_end - settings));
    const auto model = schematic::read_dch(schematic::write_dch(read(source)));
    auto separate_fixture = source;
    separate_fixture.replace(separate_fixture.rfind("<RefDes>U1</RefDes>"), std::string_view{"<RefDes>U1</RefDes>"}.size(),
        "<RefDes>U2</RefDes>");
    const auto separate = schematic::read_dch(schematic::write_dch(read(separate_fixture)));
    auto reused_fixture = source;
    const auto placement_end = reused_fixture.find("</Components><SheetSettings>");
    reused_fixture.insert(placement_end, R"xml(<Part Id="3" ComponentStyle="First" Sheet="0">
        <RefDes>U2</RefDes><PartName>A</PartName><Pins><Pin/></Pins></Part>)xml");
    const auto reused = schematic::read_dch(schematic::write_dch(read(reused_fixture)));
    auto reordered_fixture = reused_fixture;
    reordered_fixture.insert(placement_end, R"xml(<Part Id="4" ComponentStyle="Second" Sheet="0">
        <RefDes>U2</RefDes><PartName>B</PartName><Pins><Pin/></Pins></Part>)xml");
    const auto reordered = schematic::read_dch(schematic::write_dch(read(reordered_fixture)));
    auto overlapping_fixture = source;
    const auto unit = overlapping_fixture.find("<Component ComponentStyle=\"Second\">");
    const auto unit_end_position = overlapping_fixture.find("</Component>", unit) + std::string_view{"</Component>"}.size();
    auto alternate = overlapping_fixture.substr(unit, unit_end_position - unit);
    alternate.replace(alternate.find("Second\""), 6, "Alternate");
    alternate.replace(alternate.find("Second signal"), 13, "Alternate signal");
    overlapping_fixture.insert(unit_end_position, alternate);
    for (const auto selector : {"Id=\"1\" ComponentStyle=\"First\"", "Id=\"2\" ComponentStyle=\"Second\""})
        overlapping_fixture.insert(overlapping_fixture.find(selector), "UpdateId=\"11\" ");
    overlapping_fixture.insert(overlapping_fixture.find("</Components><SheetSettings>"), R"xml(
        <Part Id="3" UpdateId="12" ComponentStyle="First" Sheet="0"><RefDes>U2</RefDes><PartName>A</PartName><Pins><Pin/></Pins></Part>
        <Part Id="4" UpdateId="12" ComponentStyle="Alternate" Sheet="0"><RefDes>U2</RefDes><PartName>B</PartName><Pins><Pin/></Pins></Part>)xml");
    const auto overlapping = schematic::read_dch(schematic::write_dch(read(overlapping_fixture)));
    auto partially_placed_fixture = overlapping_fixture;
    partially_placed_fixture.insert(partially_placed_fixture.find("</Components>"), R"xml(
        <Component ComponentStyle="SharedThird"><Part RefDes="U" PartType="Normal"><Name>Device</Name><PartName>C</PartName>
            <Pins><Pin X="0" Y="0" PadId="2"><Name>Third signal</Name></Pin></Pins>
            <Pattern Style="Footprint"/>
        </Part></Component>)xml");
    partially_placed_fixture.insert(partially_placed_fixture.find("</Components><SheetSettings>"), R"xml(
        <Part Id="5" UpdateId="11" ComponentStyle="SharedThird" Sheet="0"><RefDes>U1</RefDes><PartName>C</PartName><Pins><Pin/></Pins></Part>
        <Part Id="6" UpdateId="12" ComponentStyle="SharedThird" Sheet="0"><RefDes>U2</RefDes><PartName>C</PartName><Pins><Pin/></Pins></Part>
        <Part Id="7" UpdateId="13" ComponentStyle="First" Sheet="0"><RefDes>U3</RefDes><PartName>A</PartName><Pins><Pin/></Pins></Part>)xml");
    const auto partially_placed = schematic::read_dch(schematic::write_dch(read(partially_placed_fixture)));
    auto ambiguous_fixture = overlapping_fixture;
    const auto duplicate_id = ambiguous_fixture.find("UpdateId=\"12\"");
    ambiguous_fixture.replace(duplicate_id, 13, "UpdateId=\"11\"");
    ambiguous_fixture.replace(ambiguous_fixture.find("UpdateId=\"12\""), 13, "UpdateId=\"11\"");
    const auto ambiguous = schematic::read_dch(schematic::write_dch(read(ambiguous_fixture)));
    auto independent_fixture = source;
    const auto unit_end = independent_fixture.find("</Part>", independent_fixture.find("<PartName>B</PartName>"));
    independent_fixture.insert(unit_end, R"xml(<InternalConnections><IntCon X="1" Y="2"/></InternalConnections>)xml");
    const auto independent = schematic::read_dch(schematic::write_dch(read(independent_fixture)));

    auto active_fixture = source;
    const auto cache_count = active_fixture.find("Count=\"0\"");
    active_fixture.replace(cache_count, std::string_view{"Count=\"0\""}.size(), "Count=\"1\"");
    active_fixture.insert(active_fixture.find("<Component ComponentStyle=\"First\">"), R"xml(
          <Component ComponentStyle="Active"><Part RefDes="U" PartType="Normal"><Name>Device</Name><PartName>C</PartName>
            <Pins><Pin X="0" Y="0" PadId="2"><Name>Cached signal</Name></Pin></Pins>
            <Pattern Style="Footprint"/>
          </Part></Component>)xml");
    active_fixture.insert(active_fixture.find("</Components><SheetSettings>"), R"xml(
        <Part Id="3" ComponentStyle="Active" Sheet="0"><RefDes>U1</RefDes><PartName>C</PartName><Pins><Pin/></Pins></Part>)xml");
    const auto with_active = schematic::read_dch(schematic::write_dch(read(active_fixture)));

    auto different_active_fixture = active_fixture;
    const auto active_end = different_active_fixture.find("</Part>", different_active_fixture.find("<PartName>C</PartName>"));
    different_active_fixture.insert(active_end, R"xml(<InternalConnections><IntCon X="1" Y="2"/></InternalConnections>)xml");
    const auto different_active = schematic::read_dch(schematic::write_dch(read(different_active_fixture)));

    auto active_roster_fixture = source;
    active_roster_fixture.replace(active_roster_fixture.find("Count=\"0\""), 9, "Count=\"1\"");
    const auto first_part = active_roster_fixture.find("<Part RefDes=\"U\" PartType=\"Normal\">");
    active_roster_fixture.insert(first_part + std::string_view{"<Part"}.size(), " SubFolderIndex=\"0\"");
    active_roster_fixture.insert(active_roster_fixture.find("<Components>"), "<SubFolders><Item>Cached folder</Item></SubFolders>");
    active_roster_fixture.insert(active_roster_fixture.find("</Component>"), R"xml(
          <Part RefDes="U" PartType="Normal" Width="40"><Name>Device</Name><PartName>B</PartName>
            <Pins><Pin X="0" Y="0" PadId="2"><Name>Cached signal</Name></Pin></Pins>
            <Shapes><Shape Type="Line"><Points><Point X="-20" Y="0"/><Point X="20" Y="0"/></Points></Shape></Shapes>
          </Part>)xml");
    for (const auto selector : {"Id=\"1\" ComponentStyle=\"First\"", "Id=\"2\" ComponentStyle=\"Second\""})
        active_roster_fixture.insert(active_roster_fixture.find(selector), "UpdateId=\"11\" ");
    const auto active_roster = schematic::read_dch(schematic::write_dch(read(active_roster_fixture)));
    auto different_identity_fixture = active_roster_fixture;
    different_identity_fixture.replace(different_identity_fixture.rfind("UpdateId=\"11\""), 13, "UpdateId=\"12\"");
    const auto different_identity = schematic::read_dch(schematic::write_dch(read(different_identity_fixture)));
    auto shared_roster_fixture = active_roster_fixture;
    shared_roster_fixture.insert(shared_roster_fixture.find("</Components><SheetSettings>"), R"xml(
        <Part Id="3" ComponentStyle="Second" Sheet="0"><RefDes>U2</RefDes><PartName>B</PartName><Pins><Pin/></Pins></Part>)xml");
    const auto shared_roster = schematic::read_dch(schematic::write_dch(read(shared_roster_fixture)));
    auto shared_complete_fixture = active_roster_fixture;
    shared_complete_fixture.insert(shared_complete_fixture.find("</Components><SheetSettings>"), R"xml(
        <Part Id="3" UpdateId="12" ComponentStyle="First" Sheet="0">
            <RefDes>U2</RefDes><PartName>A</PartName><Value>Second package A</Value><Pins><Pin/></Pins></Part>
        <Part Id="4" UpdateId="12" ComponentStyle="Second" Sheet="0">
            <RefDes>U2</RefDes><PartName>B</PartName><Value>Second package B</Value><Pins><Pin/></Pins></Part>)xml");
    const auto shared_complete = schematic::read_dch(schematic::write_dch(read(shared_complete_fixture)));
    auto different_roster_fixture = shared_complete_fixture;
    different_roster_fixture.insert(different_roster_fixture.find("</Part>", different_roster_fixture.find("<RefDes>U2</RefDes>")),
        "<Name>Other authored primary name</Name>");
    const auto different_roster = schematic::read_dch(schematic::write_dch(read(different_roster_fixture)));

    for (const int version : {46, 48, 52}) {
        auto current = model.clone();
        for (int pass = 0; pass < 3; ++pass) {
            const auto saved = schematic::write_dchxml(current, {.version = version});
            check(saved.find("ComponentPart=\"1\"") != std::string::npos
                && saved.find("ComponentStyle=\"CompType1\"") == std::string::npos,
                "supplemental multipart units use one ordered XML component");
            current = read(saved);
            const auto reopened = current.root().child("Schematic");
            check(!reopened.child("CacheLib").child_count("ComponentStyles"),
                "the complete placed-only roster is reconstructible from the placements");
            const auto placed = reopened.child("Components");
            for (std::size_t index = 0; index < 2; ++index) {
                const auto part = placed.child("Part", index);
                const auto pin = part.child("Pins").child("Pin");
                const auto pad = pin.target("Pad");
                check(part.text("PartName") == (index == 0 ? u"A" : u"B")
                    && pin.text("Name") == (index == 0 ? u"First signal" : u"Second signal")
                    && pad && pad->text("StringNumber") == (index == 0 ? u"1" : u"2"),
                    "grouped units keep their own symbol and footprint assignments");
            }
        }
        auto package_fields = model.clone();
        const auto package_parts = package_fields.root().child("Schematic").child("Components");
        for (auto part : package_parts.children("Part")) {
            part.set("Component_CategoryName", u"Controllers");
            part.set("Component_CategoryIndex", std::int64_t{3});
            part.set("Manufacturer", u"Fixture maker");
        }
        const auto secondary_body = [](const std::string& data) {
            const auto part_name = data.find("<PartName>B</PartName>");
            const auto start = data.rfind("<Part ", part_name);
            const auto end = data.find("</Part>", part_name);
            return std::string_view(data).substr(start, end - start);
        };
        const auto shared_package = schematic::write_dchxml(package_fields, {.version = version});
        const auto shared_secondary = secondary_body(shared_package);
        check(shared_secondary.find("<Name>Device</Name>") == std::string_view::npos &&
                shared_secondary.find(" RefDes=\"U\"") == std::string_view::npos &&
                shared_secondary.find("<Manufacturer>Fixture maker</Manufacturer>") != std::string_view::npos,
            "a generated secondary definition omits repeated package labels and retains its manufacturer");
        if (version < 52)
            check(shared_secondary.find("<Category") == std::string_view::npos,
                "legacy secondary definitions use the same classification at their primary unit and placement");
        const auto reopened_package = read(shared_package);
        const auto placed_secondary = reopened_package.root().child("Schematic").child("Components").child("Part", 1);
        check(placed_secondary.text("Name") == u"Device" && placed_secondary.text("Manufacturer") == u"Fixture maker" &&
                placed_secondary.text("Component_CategoryName") == u"Controllers",
            "the placement keeps the name, manufacturer and classification through XML");

        auto independent_unit = package_parts.child("Part", 1);
        independent_unit.set("Name", u"Alternate unit");
        independent_unit.set("Component_CategoryName", u"Interfaces");
        independent_unit.set("Component_CategoryIndex", std::int64_t{4});
        const auto independent_package = schematic::write_dchxml(package_fields, {.version = version});
        const auto independent_secondary = secondary_body(independent_package);
        check(independent_secondary.find("<Name>Alternate unit</Name>") != std::string_view::npos &&
                independent_secondary.find("<Name>Interfaces</Name>") != std::string_view::npos,
            "a distinct secondary name and classification remain in the generated definition");

        const auto saved = schematic::write_dchxml(separate, {.version = version});
        check(saved.find("ComponentStyle=\"CompType1\"") != std::string::npos,
            "units on distinct physical components remain independent");
        check(schematic::write_dchxml(reused, {.version = version}).find("ComponentPart=\"1\"") == std::string::npos,
            "a shared style cannot move into a roster that omits one of its users");
        const auto reordered_xml = schematic::write_dchxml(reordered, {.version = version});
        check(reordered_xml.find("ComponentPart=\"1\"") != std::string::npos &&
                reordered_xml.find("ComponentStyle=\"CompType1\"") == std::string::npos,
            "identical unit sets share one style even if their placements occur in a different order");
        check(schematic::write_dchxml(ambiguous, {.version = version}).find("ComponentPart=\"1\"") == std::string::npos,
            "different rosters require independently identified physical components");
        auto overlap = overlapping.clone();
        std::string previous;
        for (int pass = 0; pass < 3; ++pass) {
            auto xml = schematic::write_dchxml(overlap, {.version = version});
            check(xml.find("ComponentStyle=\"CompType0\" ComponentPart=\"1\"") != std::string::npos &&
                    xml.find("ComponentStyle=\"CompType1\" ComponentPart=\"1\"") != std::string::npos &&
                    xml.find("ComponentStyle=\"CompType2\"") == std::string::npos,
                "distinct complete rosters can each contain one copy of the same unit");
            check(previous.empty() || xml == previous, "overlapping rosters repeat the same XML");
            previous = std::move(xml);
            overlap = read(previous);
            const auto parts = overlap.root().child("Schematic").child("Components");
            for (std::size_t index = 0; index < 4; ++index) {
                const auto part = parts.child("Part", index);
                const auto pin = part.child("Pins").child("Pin");
                const auto pad = pin.target("Pad");
                check(part.integer("HiddenId") == (index < 2 ? 11 : 12)
                        && pin.text("Name") == std::array{u"First signal", u"Second signal", u"First signal", u"Alternate signal"}[index]
                        && pad && pad->text("StringNumber") == std::array{u"1", u"2", u"1", u"2"}[index],
                    "overlapping rosters preserve each placed identity and pin assignment");
            }
        }
        auto different_labels = overlapping.clone();
        const auto differently_named_parts = different_labels.root().child("Schematic").child("Components");
        for (std::size_t index : {2, 3}) {
            auto part = differently_named_parts.child("Part", index);
            part.set("Name", u"Alternate package");
        }
        const auto different_labels_xml = schematic::write_dchxml(different_labels, {.version = version});
        const auto reopened_labels = read(different_labels_xml);
        const auto label_design = reopened_labels.root().child("Schematic");
        const auto label_parts = label_design.child("Components");
        check(different_labels_xml.find("ComponentStyle=\"CompType0\" ComponentPart=\"1\"") != std::string::npos
                && different_labels_xml.find("ComponentStyle=\"CompType1\" ComponentPart=\"1\"") != std::string::npos
                && different_labels_xml.find("ComponentStyle=\"CompType2\"") == std::string::npos,
            "differently named packages retain their shared unit in separate complete rosters");
        check(!label_design.child("CacheLib").child_count("ComponentStyles")
                && label_parts.child("Part", 0).text("Name") == u"Device"
                && label_parts.child("Part", 2).text("Name") == u"Alternate package",
            "each generated roster uses its own placed label without creating independent cache state");
        check(schematic::write_dchxml(reopened_labels, {.version = version}) == different_labels_xml,
            "differently named rosters repeat the same XML");
        const auto grouped_partial = schematic::write_dchxml(partially_placed, {.version = version});
        check(grouped_partial.find("ComponentStyle=\"CompType0\" ComponentPart=\"2\"") != std::string::npos &&
                grouped_partial.find("ComponentStyle=\"CompType1\" ComponentPart=\"2\"") != std::string::npos &&
                grouped_partial.find("ComponentStyle=\"CompType2\"") != std::string::npos &&
                grouped_partial.find("ComponentStyle=\"CompType3\"") == std::string::npos,
            "two distinct complete rosters and their independent partial user need three declarations");
        const auto reopened_partial = read(grouped_partial);
        const auto partial_parts = reopened_partial.root().child("Schematic").child("Components");
        const auto ids = std::array{11, 11, 12, 12, 11, 12, 13};
        const auto signals = std::array{u"First signal", u"Second signal", u"First signal", u"Alternate signal",
                                       u"Third signal", u"Third signal", u"First signal"};
        const auto numbers = std::array{u"1", u"2", u"1", u"2", u"2", u"2", u"1"};
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const auto part = partial_parts.child("Part", i);
            const auto pin = part.child("Pins").child("Pin");
            const auto pad = pin.target("Pad");
            check(part.integer("HiddenId") == ids[i] && pin.text("Name") == signals[i] &&
                    pad && pad->text("StringNumber") == numbers[i],
                "a partially placed package retains its own selector and physical pad");
        }
        check(schematic::write_dchxml(reopened_partial, {.version = version}) == grouped_partial,
            "the complete and partial rosters repeat the same XML");
        const auto distinct = schematic::write_dchxml(independent, {.version = version});
        check(distinct.find("ComponentPart=\"1\"") == std::string::npos && distinct.find("<InternalConnections>") != std::string::npos,
            "different internal connections keep the two footprint bindings independent");

        auto partial = with_active.clone();
        for (int pass = 0; pass < 3; ++pass) {
            const auto xml = schematic::write_dchxml(partial, {.version = version});
            check(xml.find("ComponentPart=\"1\"") != std::string::npos
                && xml.find("ComponentStyle=\"CompType2\"") == std::string::npos,
                "the generated units can share one supplemental style beside an active cache sibling");
            partial = read(xml);
            const auto design = partial.root().child("Schematic");
            const auto cache = design.child("CacheLib");
            check(cache.child("Slots").child_count("Slot") == 1
                && cache.child("Slots").child("Slot").child("Definition").child("Part").text("PartName") == u"C"
                && !cache.child_count("ComponentStyles"), "only the active sibling owns a saved cache entry");
            const auto parts = design.child("Components");
            for (std::size_t index = 0; index < 3; ++index) {
                const auto part = parts.child("Part", index);
                const auto pad = part.child("Pins").child("Pin").target("Pad");
                check(part.text("PartName") == std::array{u"A", u"B", u"C"}[index] && pad &&
                    pad->text("StringNumber") == std::array{u"1", u"2", u"2"}[index],
                    "partial packing preserves all three placed units and their pad targets");
            }
            if (pass == 0) {
                auto incompatible = xml;
                const auto active_style = incompatible.find("ComponentStyle=\"CompType0\">");
                incompatible.insert(incompatible.find("</Part>", active_style),
                    R"xml(<InternalConnections><IntCon X="1" Y="2"/></InternalConnections>)xml");
                check(read(incompatible).root().child("Schematic").child("CacheLib").child_count("ComponentStyles"),
                    "an authored subset with a different active footprint binding remains independently editable");
            }
            ConversionReport report;
            partial = schematic::read_dch(schematic::write_dch(partial, {.diagnostics = {&report}}));
            check(std::ranges::none_of(report.notices, [](const auto& notice) {
                return notice.rule == "supplemental-component-styles";
            }), "a reconstructible subset does not introduce a DCH omission warning");
        }
        check(schematic::write_dchxml(different_active, {.version = version}).find("ComponentPart=\"1\"") == std::string::npos,
            "a different active footprint binding prevents automatic partial packing");

        const auto grouped = schematic::write_dchxml(active_roster, {.version = version});
        check(grouped.find("ComponentStyle=\"CompType1\" ComponentPart=\"0\"") != std::string::npos &&
                grouped.find("ComponentStyle=\"CompType1\" ComponentPart=\"1\"") != std::string::npos,
            "a complete package uses one supplemental roster when its placed unit differs from the active cache");
        const auto reopened = read(grouped);
        const auto design = reopened.root().child("Schematic");
        const auto cache = design.child("CacheLib");
        const auto slot = cache.child("Slots").child("Slot");
        check(slot.child_count("Definition") == 2 && slot.child("Definition", 0).child("Part").integer("SubfolderIndex") == 0 &&
                slot.child("Definition", 1).child("Part").number("Width") == 120. &&
                !cache.child_count("ComponentStyles"),
            "the independent cache retains its folder and original unit while the new roster is reconstructible");
        const auto parts = design.child("Components");
        for (std::size_t index = 0; index < 2; ++index) {
            const auto part = parts.child("Part", index);
            const auto pin = part.child("Pins").child("Pin");
            const auto pad = pin.target("Pad");
            check(pin.text("Name") == (index == 0 ? u"First signal" : u"Second signal") &&
                    pad && pad->text("StringNumber") == (index == 0 ? u"1" : u"2"),
                "the rebuilt placed roster keeps each unit's own pin and pad bindings");
        }
        check(schematic::write_dchxml(reopened, {.version = version}) == grouped,
            "the complete placed roster is stable through repeated XML saves");
        const auto split = schematic::write_dchxml(different_identity, {.version = version});
        check(split.find("ComponentStyle=\"CompType1\" ComponentPart=\"1\"") == std::string::npos,
            "independently identified placements do not form one supplemental package");
        const auto shared = schematic::write_dchxml(shared_roster, {.version = version});
        check(shared.find("ComponentStyle=\"CompType1\" ComponentPart=\"1\"") == std::string::npos,
            "a generated unit used by another package keeps its separate component style");

        auto both = shared_complete.clone();
        std::string first_xml;
        for (int pass = 0; pass < 3; ++pass) {
            auto xml = schematic::write_dchxml(both, {.version = version});
            check(xml.find("ComponentStyle=\"CompType1\" ComponentPart=\"0\"") != std::string::npos &&
                    xml.find("ComponentStyle=\"CompType1\" ComponentPart=\"1\"") != std::string::npos &&
                    xml.find("ComponentStyle=\"CompType2\"") == std::string::npos,
                "two complete packages with a shared generated unit use one shared supplemental roster");
            check(first_xml.empty() || xml == first_xml, "a shared complete roster repeats the same XML");
            first_xml = std::move(xml);
            both = read(first_xml);
            const auto closed = both.root().child("Schematic");
            const auto active = closed.child("CacheLib").child("Slots").child("Slot");
            check(active.child("Definition", 0).child("Part").integer("SubfolderIndex") == 0 &&
                    active.child("Definition", 1).child("Part").number("Width") == 120.,
                "sharing the placed roster keeps the independent active cache");
            for (std::size_t index = 0; index < 4; ++index) {
                const auto part = closed.child("Components").child("Part", index);
                const auto pin = part.child("Pins").child("Pin");
                const auto pad = pin.target("Pad");
                check(part.integer("HiddenId") == (index < 2 ? 11 : 12) &&
                        part.text("Value") == std::array{u"", u"", u"Second package A", u"Second package B"}[index] &&
                        pin.text("Name") == (index % 2 == 0 ? u"First signal" : u"Second signal") &&
                        pad && pad->text("StringNumber") == (index % 2 == 0 ? u"1" : u"2"),
                    "both packages retain each placement's value, identity and pad target");
            }
        }
        const auto different_roster_xml = schematic::write_dchxml(different_roster, {.version = version});
        check(different_roster_xml.find("ComponentStyle=\"CompType1\" ComponentPart=\"1\"") == std::string::npos,
            "a differing authored definition does not inherit the shared supplemental roster");

        auto mixed_visibility = shared_complete.clone();
        mixed_visibility.root().child("Schematic").child("Components").child("Part", 1)
            .set("ShowNumbers", std::int64_t{2});
        const auto mixed_xml = schematic::write_dchxml(mixed_visibility, {.version = version});
        const auto reopened_mixed = read(mixed_xml);
        const auto mixed_design = reopened_mixed.root().child("Schematic");
        check(!mixed_design.child("CacheLib").child_count("ComponentStyles") &&
                mixed_design.child("Components").child("Part", 1).integer("ShowNumbers") == 2 &&
                mixed_design.child("Components").child("Part", 3).integer("ShowNumbers") == 0 &&
                schematic::write_dchxml(reopened_mixed, {.version = version}) == mixed_xml,
            "a shared Common default and its explicit Hide override are reconstructible on multipart units");

        auto independent_visibility = mixed_xml;
        const auto set_number_visibility = [&](std::size_t tag, std::string_view value) {
            constexpr std::string_view attribute{" ShowNumbers=\""};
            const auto end = independent_visibility.find('>', tag);
            const auto found = independent_visibility.find(attribute, tag);
            if (found < end) {
                const auto first = found + attribute.size();
                independent_visibility.replace(first, independent_visibility.find('"', first) - first, value);
            } else {
                independent_visibility.insert(end, std::string(attribute).append(value).append("\""));
            }
        };
        const auto component = independent_visibility.find("ComponentStyle=\"CompType1\"");
        const auto member_name = independent_visibility.find("<PartName>B</PartName>", component);
        check(member_name != std::string::npos, "find the shared definition being edited");
        set_number_visibility(independent_visibility.rfind("<Part ", member_name), "Show");
        constexpr std::string_view selector{"ComponentStyle=\"CompType1\" ComponentPart=\"1\""};
        const auto first_user = independent_visibility.find(selector);
        const auto last_user = independent_visibility.find(selector, first_user + selector.size());
        check(last_user != std::string::npos, "find the second placement using the definition");
        set_number_visibility(independent_visibility.rfind("<Part ", last_user), "Common");
        const auto retained_visibility = read(independent_visibility).root().child("Schematic").child("CacheLib");
        check(retained_visibility.child_count("ComponentStyles") &&
                retained_visibility.child("ComponentStyles").child("Slot").child("Definition", 1).child("Part")
                .integer("ShowNumbers") == 1,
            "a style default that neither placement supplies remains independently editable");
    }
    auto with_unused = schematic::write_dchxml(model, {.version = 52});
    const auto component = with_unused.find("ComponentStyle=\"CompType0\">");
    const auto end = with_unused.find("</Component>", component);
    with_unused.insert(end, "<Part PartType=\"Normal\"><PartName>Unused unit</PartName></Part>");
    const auto cache = read(with_unused).root().child("Schematic").child("CacheLib");
    check(cache.child("ComponentStyles").child("Slot").child_count("Definition") == 3,
        "an otherwise reconstructible roster with an unused definition remains editable");

    auto power_fixture = separate_fixture;
    const auto second = power_fixture.find("<Component ComponentStyle=\"Second\">");
    power_fixture.replace(power_fixture.find("PartType=\"Normal\"", second), std::string_view{"PartType=\"Normal\""}.size(),
        "PartType=\"Power\"");
    const auto verify_power = [](const Document& document) {
        const auto design = document.root().child("Schematic");
        const auto part = design.child("Components").child("Part", 1);
        const auto pin = part.child("Pins").child("Pin");
        check(part.integer("PartType") == 1 && part.text("RefDes") == u"U2" && part.text("PartName") == u"B"
            && pin.text("Name") == u"Second signal" && pin.integer("Number") == 2,
            "the placed power unit retains its identity and saved pad selector");
        check(!design.child("CacheLib").child_count("ComponentStyles"),
            "an independently serialized power unit can regenerate from its placement");
    };
    const auto power = read(power_fixture);
    verify_power(power);
    for (const int version : {46, 52}) {
        const auto xml = schematic::write_dchxml(power, {.version = version});
        const auto reopened = read(xml);
        verify_power(reopened);
        check(schematic::write_dchxml(reopened, {.version = version}) == xml,
            "discarding the redundant power definition keeps its XML stable");
    }
    power_fixture.replace(power_fixture.find("RefDes=\"U\"", second), std::string_view{"RefDes=\"U\""}.size(), "RefDes=\"P\"");
    const auto independent_power = read(power_fixture).root().child("Schematic").child("CacheLib")
        .child("ComponentStyles").child("Slot").child("Definition").child("Part");
    check(independent_power.text("RefDes") == u"P" && independent_power.integer("PartType") == 1,
        "the power style retains an independent cached reference prefix");

    auto varied_values = source;
    constexpr std::string_view reference = "<RefDes>U1</RefDes>";
    const auto first_reference = varied_values.find(reference);
    const auto second_reference = varied_values.find(reference, first_reference + reference.size());
    varied_values.insert(second_reference + reference.size(), "<Value>10k</Value>");
    varied_values.insert(first_reference + reference.size(), "<Value>10k</Value>");
    varied_values.insert(varied_values.find("</Components><SheetSettings>"), R"xml(
        <Part Id="3" ComponentStyle="First" Sheet="0"><RefDes>U2</RefDes><PartName>A</PartName><Pins><Pin/></Pins></Part>
        <Part Id="4" ComponentStyle="Second" Sheet="0"><RefDes>U2</RefDes><PartName>B</PartName><Pins><Pin/></Pins></Part>)xml");
    const auto varied = read(varied_values);
    for (const int version : {46, 52}) {
        const auto xml = schematic::write_dchxml(varied, {.version = version});
        check(xml.find("ComponentStyle=\"CompType1\"") == std::string::npos,
            "different placement values can share a generated multipart definition");
        const auto reopened = read(xml);
        const auto drawing = reopened.root().child("Schematic");
        check(!drawing.child("CacheLib").child_count("ComponentStyles"),
            "a generated package with differing values has no independent default to retain");
        const auto parts = drawing.child("Components").children("Part");
        check(parts.size() == 4 && parts[0].text("Value") == u"10k" && parts[1].text("Value") == u"10k"
            && parts[2].text("Value").empty() && parts[3].text("Value").empty(),
            "each named and blank placement value survives the shared definition");
        check(schematic::write_dchxml(reopened, {.version = version}) == xml,
            "the shared declaration does not acquire a representative value on reopen");
        auto with_default = xml;
        const auto shared_style = with_default.find("ComponentStyle=\"CompType0\"");
        with_default.insert(with_default.find("</Part>", shared_style), "<Value>Independent default</Value>");
        const auto default_style = read(with_default).root().child("Schematic").child("CacheLib")
            .child("ComponentStyles").child("Slot").child("Definition").child("Part");
        check(default_style.text("Value") == u"Independent default", "the reader retains an authored symbol default");
    }
}

void check_net_port_style_rebuilds_from_placement() {
    auto model = schematic::new_schematic();
    const auto design = model.root().child("Schematic");
    auto port = design.child("Components").add("Part",
        schematic::new_part(design.child("Pages").child("Page"), u"Signal port", u"NetPort12"));
    port.update({{"PartType", std::int64_t{2}}, {"ShowNumbers", std::int64_t{2}}});
    auto pin = port.child("Pins").add("Pin", schematic::new_pin());
    pin.update({{"Name", u"Signal"}, {"X", 2.5}, {"Y", 0.75}});
    auto attached = model.clone();
    attached.root().child("Schematic").child("Components").child("Part").child("Pattern")
        .set("Name", u"Independent package");

    for (const int version : {46, 52}) {
        const auto xml = schematic::write_dchxml(model, {.version = version});
        const auto reopened = read(xml);
        const auto saved = reopened.root().child("Schematic");
        const auto next = saved.child("Components").child("Part");
        const auto selected_pin = next.child("Pins").child("Pin");
        check(next.integer("PartType") == 2 && next.text("RefDes") == u"NetPort12"
                && selected_pin.text("Name") == u"Signal" && selected_pin.number("X") == 2.5,
            "the placed net port retains its identity and pin");
        check(!saved.child("CacheLib").child_count("ComponentStyles"),
            "a symbol-only net port does not need a separate editable style");
        check(schematic::write_dchxml(reopened, {.version = version}) == xml,
            "the net port declaration is rebuilt from the placement");
        const auto mixed = schematic::read_dch(schematic::write_dch(reopened, {.version = version}));
        check(schematic::write_dchxml(mixed, {.version = version}) == xml,
            "the port declaration also regenerates after returning through DCH");

        auto independent = xml;
        constexpr std::string_view prefix = "RefDes=\"NetPort\"";
        const auto stored = independent.find(prefix);
        check(stored != independent.npos, "the fixture carries a cached net-port prefix");
        independent.replace(stored, prefix.size(), "RefDes=\"Different\"");
        const auto retained = read(independent).root().child("Schematic").child("CacheLib")
            .child("ComponentStyles").child("Slot").child("Definition").child("Part");
        check(retained.text("RefDes") == u"Different", "an independent net-port prefix retains its style");

        const auto attached_saved = read(schematic::write_dchxml(attached, {.version = version})).root().child("Schematic");
        const auto attached_style = attached_saved.child("CacheLib").child("ComponentStyles").child("Slot").child("Definition");
        check(attached_style.child("Pattern").text("Name") == u"Independent package",
            "a net port with a footprint retains its style");
    }
}

void check_placement_style_catalogue_keys() {
    std::string source(input);
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
      <Components><Part Id="71" ComponentStyle="Copied" Sheet="3">
        <RefDes>J1</RefDes><Name>Connector</Name><Pins><Pin/></Pins>
        <Category Index="23"><Name>Connectors</Name><CategoryTypes><CategoryType>
          <Type Index="13">Plugs</Type><SubType Index="17">Headers</SubType>
        </CategoryType></CategoryTypes></Category>
      </Part></Components>)xml");
    source.replace(source.rfind(empty), empty.size(), R"xml(
      <Categories><Category Index="0"><Name>Connectors</Name><Types>
        <Type Index="0"><Name>Plugs</Name><SubTypes><SubType Index="0"><Name>Headers</Name></SubType></SubTypes></Type>
      </Types></Category></Categories>
      <Components><Component ComponentStyle="Copied"><Part RefDes="J">
        <Name>Connector</Name><Pins><Pin X="0" Y="0"/></Pins>
        <Category Index="0"><Name>Connectors</Name><CategoryTypes><CategoryType>
          <Type Index="0">Plugs</Type><SubType Index="0">Headers</SubType>
        </CategoryType></CategoryTypes></Category>
      </Part></Component></Components>)xml");
    const auto verify = [&](std::string_view data, bool supplemental) {
        const auto drawing = read(data).root().child("Schematic");
        const auto part = drawing.child("Components").child("Part");
        const auto type = part.child("Component_CategoryTypes").child("CategoryType");
        check(part.text("Component_CategoryName") == u"Connectors" && part.integer("Component_CategoryIndex") == 23
            && type.integer("TypeIndex") == 13 && type.integer("SubTypeIndex") == 17,
            "placement keeps its own classification keys");
        check(drawing.child("CacheLib").child_count("ComponentStyles") == supplemental,
            "only a reconstructable placement style can be removed");
    };
    verify(source, false);

    auto omitted = source;
    const auto style_category = omitted.find("<Category Index=\"0\">", omitted.find("<Component ComponentStyle=\"Copied\">"));
    omitted.erase(style_category, omitted.find("</Category>", style_category) - style_category + std::string_view{"</Category>"}.size());
    verify(omitted, false);

    auto ambiguous = source;
    ambiguous.insert(ambiguous.find("</Categories>"), "<Category Index=\"2\"><Name>Connectors</Name></Category>");
    verify(ambiguous, true);
    auto unresolved = source;
    constexpr std::string_view subtype = "<SubType Index=\"0\">Headers";
    unresolved.replace(unresolved.find(subtype), subtype.size(), "<SubType Index=\"9\">Headers");
    verify(unresolved, true);
}

void check_inline_component_classification() {
    std::string source(input);
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
      <DesignCache Count="2"/>
      <Components><Part Id="71" ComponentStyle="First" Sheet="3">
        <RefDes>U1</RefDes>
        <Category Index="23"><Name>Placed only</Name><CategoryTypes><CategoryType>
          <Type Index="-1">Interface</Type>
        </CategoryType></CategoryTypes></Category>
      </Part></Components>)xml");
    source.replace(source.rfind(empty), empty.size(), R"xml(
      <Components>
        <Component ComponentStyle="First"><Part RefDes="U"><Name>Driver</Name>
          <Category Index="11"><Name>Microcircuits</Name><CategoryTypes>
            <CategoryType><Type Index="6">Power</Type><SubType Index="3">Switches</SubType></CategoryType>
            <CategoryType><Type Index="-1">Voltage regulators</Type></CategoryType>
          </CategoryTypes></Category>
        </Part></Component>
        <Component ComponentStyle="Second"><Part RefDes="D"><Name>Rectifier</Name>
          <Category Index="11"><Name>Diodes</Name><CategoryTypes>
            <CategoryType><Type Index="6">Protection</Type></CategoryType>
          </CategoryTypes></Category>
        </Part></Component>
      </Components>)xml");
    const auto model = read(source);
    const auto xml = schematic::write_dchxml(model, {.version = 52});
    const auto reopened = read(xml);
    const auto design = reopened.root().child("Schematic");
    const auto cache = design.child("CacheLib");
    const auto slots = cache.child("Slots");
    const auto driver = slots.child("Slot").child("Definition").child("Part");
    const auto rectifier = slots.child("Slot", 1).child("Definition").child("Part");
    const auto driver_types = driver.child("Component_CategoryTypes");
    const auto placed = design.child("Components").child("Part");
    check(xml.find("<Categories>") == xml.npos && !cache.child("Categories").child_count("Category"),
        "current schematic XML keeps component classifications inline when the source has no catalogue");
    check(driver.integer("Component_CategoryIndex") == 11 && driver.text("Component_CategoryName") == u"Microcircuits"
        && rectifier.integer("Component_CategoryIndex") == 11 && rectifier.text("Component_CategoryName") == u"Diodes"
        && driver_types.child("CategoryType").integer("TypeIndex") == 6
        && driver_types.child("CategoryType").integer("SubTypeIndex") == 3
        && driver_types.child("CategoryType", 1).integer("TypeIndex") == -1
        && driver_types.child("CategoryType", 1).text("Type") == u"Voltage regulators",
        "independent local keys and unassigned named choices survive reopening");
    check(placed.integer("Component_CategoryIndex") == 23 && placed.text("Component_CategoryName") == u"Placed only"
        && placed.child("Component_CategoryTypes").child("CategoryType").integer("TypeIndex") == -1,
        "the placed classification keeps its own key and choice");
    check(schematic::write_dchxml(reopened, {.version = 52}) == xml, "inline component classifications are stable");

    const auto older = read(schematic::write_dchxml(model, {.version = 46}));
    const auto categories = older.root().child("Schematic").child("CacheLib").child("Categories");
    check(categories.child_count("Category") == 3, "older XML writes the catalogue for named component selections");
}

void check_generated_style_reuses_placement_number_visibility() {
    std::string source(input);
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
      <DesignCache Count="0"/>
      <Components>
        <Part Id="71" Sheet="3" ComponentStyle="Shared" ShowNumbers="Hide"><RefDes>U1</RefDes><Pins><Pin/></Pins></Part>
        <Part Id="72" Sheet="3" ComponentStyle="Shared" ShowNumbers="Hide"><RefDes>U2</RefDes><Pins><Pin/></Pins></Part>
      </Components>)xml");
    source.replace(source.rfind(empty), empty.size(), R"xml(
      <Components><Component ComponentStyle="Shared"><Part RefDes="U" ShowNumbers="Hide">
        <Pins><Pin X="0" Y="0" ElectricType="Input"/></Pins>
      </Part></Component></Components>)xml");
    const auto design = [](const Document& doc) { return doc.root().child("Schematic"); };
    const auto model = read(source);
    check(design(model).child("CacheLib").child_count("ComponentStyles") == 0,
        "the two placed symbols already carry all supplemental style data");
    const auto show_numbers = [&](const Document& doc, std::size_t part) {
        return design(doc).child("Components").child("Part", part).integer("ShowNumbers");
    };
    constexpr std::int64_t common = 0, shown = 1, hidden = 2;
    check(show_numbers(model, 0) == hidden && show_numbers(model, 1) == hidden,
        "both placements specify the hidden-pin choice");

    for (const int version : {46, 52}) {
        for (const auto other : {hidden, shown, common}) {
            auto edited = model.clone();
            design(edited).child("Components").child("Part", 1).set("ShowNumbers", other);
            const auto saved = schematic::write_dchxml(edited, {.version = version});
            const auto library = std::string_view(saved).substr(0, saved.find("<Schematic>"));
            const auto expected = other == common ? "ShowNumbers=" : "ShowNumbers=\"Hide\"";
            check((library.find(expected) == library.npos) == (other == common),
                "a generated style provides a visibility default compatible with both placements");
            const auto reopened = read(saved);
            check(design(reopened).child("CacheLib").child_count("ComponentStyles") == 0
                && show_numbers(reopened, 0) == hidden && show_numbers(reopened, 1) == other,
                "sharing a generated style preserves both choices without materializing a cached symbol");
            check(schematic::write_dchxml(reopened, {.version = version}) == saved,
                "the generated visibility default stabilizes on the first save");
        }
    }
}

void check_rotated_symbol_shares_its_measured_extent() {
    std::string source(input);
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
      <Components><Part Id="71" Sheet="3" ComponentStyle="ArcStyle" ComponentPart="0" Angle="4.71238898038469">
        <RefDes>Q1</RefDes>
      </Part></Components>)xml");
    source.replace(source.rfind(empty), empty.size(), R"xml(
      <Components><Component ComponentStyle="ArcStyle"><Part RefDes="Q"><Name>Arc shape</Name>
        <Origin X="0" Y="0"/><Shapes><Shape Type="Arc"><Points>
          <Point X="-1.4" Y="-0.8"/><Point X="-0.9" Y="0.4"/><Point X="-1.2" Y="-0.4"/>
        </Points></Shape></Shapes>
      </Part></Component></Components>)xml");
    source.insert(source.find("<SheetSettings>"), "<DesignCache Count=\"1\"/>");
    const auto model = read(source);
    const auto design = model.root().child("Schematic");
    auto cached = design.child("CacheLib").child("Slots").child("Slot").child("Definition").child("Part");
    auto placed = design.child("Components").child("Part");
    const auto cached_bounds = geometry::symbol_bounds(cached).value();
    const auto placed_bounds = geometry::symbol_bounds(placed).value();
    cached.update({{"Width", cached_bounds.width()}, {"Height", cached_bounds.height()}});
    placed.update({{"Width", placed_bounds.width()}, {"Height", placed_bounds.height()}});
    for (const int version : {46, 52}) {
        const auto saved = schematic::write_dchxml(model, {.version = version});
        check(saved.find("ComponentStyle=\"CompType1\"") == saved.npos,
              "rotation of an identical measured symbol body uses the active cache style");
        auto edited = model.clone();
        auto override = edited.root().child("Schematic").child("Components").child("Part");
        override.set("Width", placed_bounds.width() + .1);
        const auto distinct = schematic::write_dchxml(edited, {.version = version});
        check(distinct.find("ComponentStyle=\"CompType1\"") != distinct.npos,
              "an independent selection extent requires a distinct symbol style");
    }
}

void check_placement_fields_share_a_symbol_style() {
    std::string source(input);
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
    <Components>
      <Part Id="71" ComponentStyle="Shared" Sheet="3">
        <RefDes>U1</RefDes><Name>Controller</Name><Value>1k</Value><Pins><Pin/></Pins>
        <AddFields><AddField Type="Link"><Name>Placed field</Name><Text>placed.txt</Text></AddField></AddFields>
        <Category Name="Placed controller" Index="50"/>
      </Part>
      <Part Id="72" ComponentStyle="Shared" Sheet="3" ShowNumbers="Show">
        <RefDes>A1</RefDes><Name>Sensor</Name><Value>2k</Value><Pins><Pin/></Pins>
      </Part>
    </Components>)xml");
    source.replace(source.rfind(empty), empty.size(), R"xml(
    <SubFolders><Item>Cached folder</Item></SubFolders>
    <Components><Component ComponentStyle="Shared"><Part RefDes="U" ShowNumbers="Hide" SubFolderIndex="0">
      <Name>Library name</Name><Value>Default value</Value>
      <Category Name="Cached controller" Index="51"/>
      <AddFields><AddField Type="Text"><Name/><Text>Cached field</Text></AddField></AddFields>
      <Pins><Pin X="0" Y="0" Group="0" ElectricType="Input"/></Pins>
    </Part></Component></Components>)xml");
    source.insert(source.find("<SheetSettings>"), "<DesignCache Count=\"1\"/>");
    const auto model = read(source);
    for (const int version : {schematic::xml_default_write_version(), 52}) {
        auto current = model.clone();
        if (version == 52) {
            const auto design = current.root().child("Schematic");
            auto cached = design.child("CacheLib").child("Slots").child("Slot").child("Definition").child("Part");
            cached.update({{"Manufacturer", u"Cached manufacturer"}, {"Datasheet", u"cached.pdf"}});
            auto part = design.child("Components").child("Part");
            part.update({{"Manufacturer", u"Placed manufacturer"}, {"Datasheet", u"placed.pdf"}});
        }
        const auto saved = schematic::write_dchxml(current, {.version = version});
        const auto reopened = read(saved).root().child("Schematic");
        const auto slots = reopened.child("CacheLib").child("Slots");
        const auto definition = slots.child("Slot").child("Definition").child("Part");
        const auto placed = reopened.child("Components");
        check(slots.child_count("Slot") == 1 && definition.text("Name") == u"Library name"
            && definition.text("Value") == u"Default value" && definition.text("RefDes") == u"U"
            && definition.text("Component_CategoryName") == u"Cached controller"
            && definition.integer("SubfolderIndex") == 0
            && reopened.child("CacheLib").child("Subfolders").child("Folder").text("Name") == u"Cached folder",
            "instance fields reuse the saved style without replacing its defaults");
        check(placed.child("Part").text("Name") == u"Controller"
            && placed.child("Part").text("Value") == u"1k" && placed.child("Part").text("RefDes") == u"U1"
            && placed.child("Part", 1).text("Name") == u"Sensor"
            && placed.child("Part", 1).text("Value") == u"2k" && placed.child("Part", 1).text("RefDes") == u"A1",
            "independent labels survive both placements");
        check(placed.child("Part").text("Component_CategoryName") == u"Placed controller"
            && placed.child("Part", 1).text("Component_CategoryName").empty(),
            "explicit and absent placement categories remain independent of the cached category");
        check(definition.integer("ShowNumbers") == 2 && placed.child("Part").integer("ShowNumbers") == 2
            && placed.child("Part", 1).integer("ShowNumbers") == 1
            && saved.find("ComponentStyle=\"CompType1\"") == saved.npos,
            "an explicit pin-number visibility override keeps the same symbol style");
        const auto cached_field = definition.child("UserFields").child("UserField");
        const auto placed_field = placed.child("Part").child("UserFields").child("UserField");
        check(cached_field.text("Name").empty() && cached_field.text("Value") == u"Cached field"
            && placed_field.text("Name") == u"Placed field" && placed_field.text("Value") == u"placed.txt"
            && placed.child("Part", 1).child("UserFields").child_count("UserField") == 0,
            "cached and placed user fields keep their own rows");
        check(saved.find("Group=\"0\"") != std::string::npos
            && placed.child("Part").child("Pins").child("Pin").integer("Group") == -1,
            "group zero in an empty cached group table retains its spelling and resolves to no placed group");
        if (version == 52) {
            check(definition.text("Manufacturer") == u"Cached manufacturer" && definition.text("Datasheet") == u"cached.pdf"
                && placed.child("Part").text("Manufacturer") == u"Placed manufacturer"
                && placed.child("Part").text("Datasheet") == u"placed.pdf"
                && placed.child("Part", 1).text("Datasheet").empty(),
                "current XML can carry independent placed manufacturer and datasheet values");
        }

        auto output_pin = current.root().child("Schematic").child("Components").child("Part", 1).child("Pins").child("Pin");
        constexpr std::int64_t input_type = 2, output_type = 3;
        output_pin.set("ElectricType", output_type);
        for (int pass = 0; pass < 3; ++pass) {
            current = read(schematic::write_dchxml(current, {.version = version}));
            const auto design = current.root().child("Schematic");
            const auto cached = design.child("CacheLib").child("Slots");
            const auto parts = design.child("Components");
            check(cached.child_count("Slot") == 1 && cached.child("Slot").child("Definition").child("Part")
                    .child("Pins").child("Pin").integer("ElectricType") == input_type
                && parts.child("Part").child("Pins").child("Pin").integer("ElectricType") == input_type
                && parts.child("Part", 1).child("Pins").child("Pin").integer("ElectricType") == output_type,
                "distinct electrical pin types retain separate placement styles and the cached default");
        }
    }
    auto pin = model.root().child("Schematic").child("Components").child("Part", 1).child("Pins").child("Pin");
    pin.set("X", 7.);
    const auto edited = read(schematic::write_dchxml(model)).root().child("Schematic");
    check(edited.child("CacheLib").child("Slots").child_count("Slot") == 1
        && edited.child("Components").child("Part", 1).child("Pins").child("Pin").number("X") == 7.,
        "distinct symbol geometry requires a separate style");

    auto hidden_origin = read(source);
    auto origin = hidden_origin.root().child("Schematic").child("Components").child("Part", 1);
    origin.update({{"Origin_X", 7.}, {"ShowOrigin", false}});
    const auto saved_origin = read(schematic::write_dchxml(hidden_origin)).root().child("Schematic");
    const auto origin_cache = saved_origin.child("CacheLib").child("Slots");
    const auto saved_part = saved_origin.child("Components").child("Part", 1);
    check(origin_cache.child_count("Slot") == 1
        && origin_cache.child("Slot").child("Definition").child("Part").number("Origin_X") == 0.
        && saved_part.number("Origin_X") == 7. && !saved_part.boolean("ShowOrigin"),
        "a hidden placement origin remains editable without replacing the cached origin");

    auto common = read(source);
    auto placed = common.root().child("Schematic").child("Components").child("Part", 1);
    placed.set("ShowNumbers", std::int64_t{0});
    for (const int version : {46, 48, 52}) {
        const auto text = schematic::write_dchxml(common, {.version = version});
        check(text.find("ShowNumbers=\"Common\"") != text.npos && text.find("ComponentStyle=\"CompType1\"") == text.npos,
            "an explicit Common placement reuses a style with hidden numbers");
        const auto reopened = read(text);
        const auto restored = reopened.root().child("Schematic");
        check(restored.child("Components").child("Part", 1).integer("ShowNumbers") == 0
                && restored.child("CacheLib").child("Slots").child("Slot").child("Definition").child("Part").integer("ShowNumbers") == 2,
            "Common preserves the placement's choice and the cached default");
        check(schematic::write_dchxml(reopened, {.version = version}) == text,
            "a Common override and shared style remain stable");
    }

    for (const int version : {46, 48, 52}) {
        auto modified = read(source);
        const auto parts = modified.root().child("Schematic").child("Components");
        parts.child("Part").set("ShowNumbers", std::int64_t{2});
        parts.child("Part", 1).set("ShowNumbers", std::int64_t{0});
        for (const auto& part : parts.children("Part")) part.child("Pins").child("Pin").set("X", 7.);
        for (int pass = 0; pass < 3; ++pass) {
            const auto text = schematic::write_dchxml(modified, {.version = version});
            check(text.find("ComponentStyle=\"CompType1\">") != text.npos
                    && text.find("ComponentStyle=\"CompType2\">") == text.npos,
                "common and explicitly hidden placements share one generated style");
            modified = read(text);
            const auto saved = modified.root().child("Schematic");
            const auto primary = saved.child("CacheLib").child("Slots").child("Slot").child("Definition").child("Part");
            const auto hidden = saved.child("Components").child("Part"), inherited = saved.child("Components").child("Part", 1);
            check(primary.integer("ShowNumbers") == 2 && hidden.integer("ShowNumbers") == 2
                    && inherited.integer("ShowNumbers") == 0 && hidden.child("Pins").child("Pin").number("X") == 7.
                    && inherited.child("Pins").child("Pin").number("X") == 7.,
                "the cache visibility, placement overrides and edited symbol geometry survive sharing");
        }
    }
}

void check_pin_assignment_requires_a_distinct_symbol_style() {
    auto source = embedded_pattern_source();
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
    <Components>
      <Part Id="71" ComponentStyle="Shared" Sheet="3"><RefDes>U1</RefDes><Pins><Pin/></Pins></Part>
      <Part Id="72" ComponentStyle="Shared" Sheet="3"><RefDes>U2</RefDes><Pins><Pin/></Pins></Part>
    </Components>)xml");
    source.replace(source.rfind(empty), empty.size(), R"xml(
    <Components><Component ComponentStyle="Shared"><Part RefDes="U">
      <Name>Sensor</Name><Pattern Style="Footprint A"/>
      <Pins><Pin X="0" Y="0" PadId="0"><Name>Sense</Name><PadNumber>Signal</PadNumber></Pin></Pins>
    </Part></Component></Components>)xml");
    source.insert(source.find("<SheetSettings>"), "<DesignCache Count=\"1\"/>");

    auto model = read(source);
    const auto placed = model.root().child("Schematic").child("Components").child("Part", 1);
    auto edited = placed.child("Pins").child("Pin");
    edited.set("Pad", placed.child("Pattern").child("Pads").child("Pad", 2));

    for (const int version : {schematic::xml_default_write_version(), 52}) {
        auto current = model.clone();
        for (int pass = 0; pass < 3; ++pass) {
            current = read(schematic::write_dchxml(current, {.version = version}));
            const auto design = current.root().child("Schematic");
            const auto slots = design.child("CacheLib").child("Slots");
            const auto parts = design.child("Components");
            check(slots.child_count("Slot") == 1, "distinct placed pin assignments do not add a cache slot");
            for (std::size_t ordinal : {0, 1}) {
                const auto part = parts.child("Part", ordinal);
                const auto pin = part.child("Pins").child("Pin");
                const auto pad = part.child("Pattern").child("Pads").child("Pad", ordinal + 1);
                check(pin.target("Pad") == pad && pin.text("StringNumber") == u"Signal",
                    "matching symbol geometry and pin labels preserves each physical pad assignment");
            }
        }
    }
}

void check_placed_base_name_initialization() {
    auto source = embedded_symbol_source();
    source.replace(source.find("<Components/>"), std::string_view{"<Components/>"}.size(), R"xml(
      <Components>
        <Part Id="70" ComponentStyle="Sensor style" Sheet="3">
          <RefDes>U1</RefDes><Name>Placed Name</Name><BaseName/><Pins><Pin/><Pin/><Pin/></Pins>
        </Part>
        <Part Id="71" ComponentStyle="Sensor style" Sheet="3">
          <RefDes>U2</RefDes><Name>Other Name</Name><BaseName>Independent</BaseName><Pins><Pin/><Pin/><Pin/></Pins>
        </Part>
        <Part Id="72" ComponentStyle="Sensor style" Sheet="3">
          <RefDes>U3</RefDes><Name/><Pins><Pin/><Pin/><Pin/></Pins>
        </Part>
        <Part Id="73" ComponentStyle="Sensor style" Sheet="3">
          <RefDes>U4</RefDes><Name>Present without base</Name><Pins><Pin/><Pin/><Pin/></Pins>
        </Part>
      </Components>)xml");
    const auto parts = [](const Document& doc) { return doc.root().child("Schematic").child("Components"); };
    const auto current = parts(read(source));
    check(current.child("Part", 0).text("BaseName") == u"Placed Name"
        && current.child("Part", 1).text("BaseName") == u"Independent"
        && current.child("Part", 2).text("BaseName").empty()
        && current.child("Part", 3).text("BaseName") == u"Present without base"
        && current.child("Part", 0).text("BaseRefDes").empty(),
        "current XML fills only empty base names from the placed label");

    source.replace(source.find("5.3.5.1"), std::string_view{"5.3.5.1"}.size(), "4.3.0.5");
    const auto legacy = read(source);
    check(parts(legacy).child("Part", 0).text("BaseName").empty()
        && parts(legacy).child("Part", 3).text("BaseName").empty(), "older XML keeps its empty name defaults");
    ConversionReport report;
    const auto modern = schematic::write_dchxml(legacy, {.version = 52, .diagnostics = {&report}});
    const auto modern_saved = read(modern);
    check(parts(legacy).child("Part", 0).text("BaseName").empty()
        && parts(modern_saved).child("Part", 0).text("BaseName") == u"Placed Name"
        && parts(modern_saved).child("Part", 1).text("BaseName") == u"Independent"
        && std::ranges::count_if(report.notices, [](const auto& notice) {
            return notice.rule == "schematic-xml-placed-name-default" && notice.severity == Severity::info;
        }) == 2, "current XML writes the derived name and reports the projection without editing the model");
    check(schematic::write_dchxml(modern_saved, {.version = 52}) == modern,
        "the current XML save stays stable after base-name initialization");
}

void check_placed_symbols() {
    auto source = embedded_symbol_source();
    constexpr std::string_view empty = "<Components/>";
    source.replace(source.find(empty), empty.size(), R"xml(
    <Components>
      <Part Id="9007199254740993" ComponentStyle="Sensor style" ComponentPart="0" Sheet="3" Group="71"
            Angle="1.5707963267948966" X="10" Y="-20" UpdateId="48" HorzFlip="Y" MarkingFontSizeFloat="6.25">
        <RefDes>U1</RefDes><BaseName>Original Name</BaseName><PartName>A</PartName><PartRefDes>A</PartRefDes><Value>20k</Value>
        <LibPath><Path>Parts/sensor.eli</Path><Var>%projectdir%/Parts/sensor.eli</Var></LibPath>
        <RefDesMarking Show="Show" ShowPart="Hide" Align="Position" X="2" Y="-1" Horz="Left"/>
        <AddFields><AddField Type="Link" Show="Show"><Name>Data</Name><Text>instance/manual</Text></AddField></AddFields>
        <Pins><Pin Id="7" NetId="19"/><Pin NetId="21"/><Pin NotConnected="Y"/></Pins>
        <Category Name="Placed only" Index="52"><CategoryTypes>
          <CategoryType><Type Index="7">Logic</Type><SubType Index="8">Control</SubType></CategoryType>
        </CategoryTypes></Category>
      </Part>
      <Part Id="41" ComponentStyle="Hierarchy" Sheet="12" BlockId="429496"><RefDes>H1</RefDes><Pins><Pin/></Pins></Part>
      <Part Id="42" ComponentStyle="Connector" Sheet="3"><RefDes>Panel</RefDes></Part>
    </Components>)xml");
    const auto cached = source.find("<Component Id=\"7\">");
    source.insert(cached, R"xml(
      <Component ComponentStyle="Hierarchy"><Part PartType="Hierarchy Block" Int1="1">
        <Pins><Pin X="0" Y="0" PadId="42"><PadNumber>Panel</PadNumber></Pin></Pins>
      </Part></Component>
      <Component ComponentStyle="Connector"><Part PartType="Hierarchy Connector"/></Component>)xml");
    const auto net = source.find("<Name>Clock</Name><Wires>");
    source.insert(net + std::string_view{"<Name>Clock</Name>"}.size(), "<Pins><Item Part=\"9007199254740993\" Pin=\"0\"/></Pins>");
    const auto wire = source.find("<Wire Id=\"80\" Sheet=\"3\"") + std::string_view{"<Wire Id=\"80\" Sheet=\"3\""}.size();
    source.insert(wire, " Connected1=\"Pin\" Object1=\"9007199254740993\" SubObject1=\"0\"");
    const auto point = source.find("X=\"0\" Y=\"0\" Dir=\"-1\"", wire);
    source.replace(point, std::string_view{"X=\"0\" Y=\"0\""}.size(), "X=\"12\" Y=\"-19\"");
    source.insert(source.find("</Signals>"), "<Signal Type=\"Current\" Id=\"9007199254740993\"/>");

    auto document = read(source);
    const auto design = document.root().child("Schematic");
    const auto parts = design.child("Components");
    auto placed = parts.child("Part");
    const auto pins = placed.child("Pins");
    const auto pin = pins.child("Pin");
    const auto pattern = placed.child("Pattern");
    const auto figure = placed.child("Shapes").child("Shape");
    const auto vertex = figure.child("Points_New").child("pt");
    const auto clock = design.child("Nets").child("Net");
    const auto return_net = design.child("Nets").child("Net", 1);
    const auto wire_end = clock.child("Lines").child("Line");
    const auto signal = design.child("ssimulator").child("signals").child("signal", 1);
    const auto pages = design.child("Pages");
    check(placed.text("RefDes") == u"U1" && placed.text("Name") == u"Sensor" && placed.text("Manufacturer") == u"Control vendor"
        && placed.text("BaseName") == u"Original Name" && placed.text("BaseRefDes").empty() && placed.text("Value") == u"20k",
        "placed text defaults and overrides");
    check(placed.integer("PageHiddenId") == -1, "an omitted block ID on an ordinary placement stays unassigned");
    check(placed.target("Sheet") == pages.child("Page", 1)
        && placed.target("GroupRef") == design.child("Groups").child("Group", 1)
        && placed.boolean("HorzFlip") && placed.number("Angle") == 90. && placed.number("Width") == 36.
        && placed.number("Origin_X") == 9. && placed.number("Origin_Y") == -6.
        && placed.number("MarkingFontSize") == 6.25 && vertex.number("X") == 18. && vertex.number("Y") == -15.,
        "placement rotates symbol geometry and attributes around its authored origin");
    check(placed.child("UserFields").child("UserField").text("Value") == u"instance/manual"
        && placed.child("Suppliers").text("PartNumber") == u"S-1"
        && placed.text("LibPath_Variable") == u"%projectdir%/Parts/sensor.eli"
        && placed.child("Component_CategoryTypes").child("CategoryType").text("SubType") == u"Control",
        "instance marking, classification, and descriptive properties");
    check(pin.number("X") == 6. && pin.number("Y") == -3. && pin.integer("Orientation") == 0
        && pin.target("Pad") == pattern.child("Pads").child("Pad", 1)
        && clock.child("Parts").child("pt").target("Pin") == pin && wire_end.target("Endpoint1") == pin
        && pin.get("Net") == Value{clock} && !pin.target("UnconfirmedNet")
        && pins.child("Pin", 1).target("UnconfirmedNet") == return_net
        && pins.child("Pin", 2).boolean("NoConnect") && signal.target("SignalTarget") == placed,
        "electrical members, pin claims, wire attachments and current signals follow native instances");
    const auto block = parts.child("Part", 1);
    const auto block_pin = block.child("Pins").child("Pin");
    auto connector = parts.child("Part", 2);
    const auto cached_block = design.child("CacheLib").child("Slots").child("Slot").child("Definition").child("Part");
    const auto cached_pin = cached_block.child("Pins").child("Pin");
    check(block.target("HierarchyPage") == pages.child("Page", 1) && block.integer("PageHiddenId") == 429496
        && block_pin.target("Connector") == connector
        && cached_pin.target("Connector") == connector, "placed and cached hierarchy connector identities");
    connector.set("RefDes", u"PanelIO");
    placed.move_to(parts, "Part", 2);
    check(block_pin.text("StringNumber") == u"PanelIO" && cached_pin.text("StringNumber") == u"PanelIO"
        && wire_end.target("Endpoint1") == pin && signal.target("SignalTarget") == placed,
        "hierarchy renaming and placement reordering update relationships");

    const auto reopened = schematic::read_dch(schematic::write_dch(document));
    const auto saved = reopened.root().child("Schematic");
    const auto saved_parts = saved.child("Components");
    const auto saved_pin = saved_parts.child("Part", 2).child("Pins").child("Pin");
    const auto saved_clock = saved.child("Nets").child("Net");
    check(saved_pin.get("Net") == Value{saved_clock} && saved_clock.child("Lines").child("Line").target("Endpoint1") == saved_pin
        && saved.child("ssimulator").child("signals").child("signal", 1).target("SignalTarget") == saved_parts.child("Part", 2)
        && saved_parts.child("Part").child("Pins").child("Pin").target("Connector") == saved_parts.child("Part", 1),
        "DCH reopen preserves edited connections across the binary boundary");

    const std::u16string part_string = u"Authored \"part\" & <data>\twith\nwhitespace\r";
    placed.set("PartString", part_string);
    const auto xml_text = schematic::write_dchxml(document, {.version = 52});
    check(xml_text.find("<Component Id=\"0\" ComponentStyle=\"CompType0\"") != xml_text.npos
        && xml_text.find("<Shape Id=\"0\" Type=\"Text\"") != xml_text.npos
        && xml_text.find("<Pin Id=\"0\" NetId=") != xml_text.npos
        && xml_text.find("<Pin Id=\"1\" NetId=") != xml_text.npos,
        "current project XML numbers component declarations, symbol drawings and placed pins by scope");
    check(xml_text.find("PartString=\"Authored &quot;part&quot; &amp; &lt;data&gt;&#9;with&#10;whitespace&#13;\"") != xml_text.npos
        && xml_text.find("<PartString") == xml_text.npos && xml_text.find("PartString=\"\"") == xml_text.npos,
        "current project XML writes authored part data as an attribute and omits empty defaults");
    ConversionReport legacy_part_strings;
    const auto legacy_xml = schematic::write_dchxml(document, {.version = 48, .diagnostics = {&legacy_part_strings}});
    check(legacy_xml.find("PartString=") == legacy_xml.npos
        && std::ranges::count_if(legacy_part_strings.notices, [&](const auto& notice) {
            return notice.rule == "component-part-string" && notice.severity == Severity::warning
                && notice.paths == std::vector<std::string>{placed.path()};
        }) == 1, "legacy XML reports the loss only on placements with authored part data");
    const auto xml_design = read(xml_text).root().child("Schematic");
    const auto xml_parts = xml_design.child("Components");
    const auto xml_placed = xml_parts.child("Part", 2);
    const auto xml_pin = xml_placed.child("Pins").child("Pin");
    const auto xml_clock = xml_design.child("Nets").child("Net");
    check(xml_placed.number("Angle") == 90. && xml_placed.number("Origin_X") == 9.
        && xml_placed.number("Origin_Y") == -6. && xml_pin.number("X") == 6.
        && xml_pin.number("Y") == -3. && xml_pin.integer("Orientation") == 0
        && xml_pin.target("Pad") == xml_placed.child("Pattern").child("Pads").child("Pad", 1),
        "XML reopen retains rotated symbol geometry and its physical pad binding");
    check(xml_pin.get("Net") == Value{xml_clock} && xml_clock.child("Lines").child("Line").target("Endpoint1") == xml_pin
        && xml_placed.child("Pins").child("Pin", 1).target("UnconfirmedNet") == xml_design.child("Nets").child("Net", 1)
        && xml_placed.child("Pins").child("Pin", 2).boolean("NoConnect")
        && xml_design.child("ssimulator").child("signals").child("signal", 1).target("SignalTarget") == xml_placed
        && xml_parts.child("Part").child("Pins").child("Pin").target("Connector") == xml_parts.child("Part", 1),
        "XML reopen retains edited wires, pin overrides, signal and hierarchy references");
    check(xml_placed.text("BaseName") == u"Original Name" && xml_placed.text("PartString") == part_string
        && xml_placed.text("LibPath_Variable") == placed.text("LibPath_Variable")
        && xml_placed.child("UserFields").child("UserField").text("Value") == u"instance/manual",
        "XML reopen retains current instance labels, paths and marking content");
    const auto catalogue = xml_design.child("CacheLib").child("Categories").children("Category");
    const auto introduced = std::ranges::find_if(catalogue, [](const auto& row) { return row.text("Name") == u"Placed only"; });
    check(introduced != catalogue.end() && introduced->integer("Index") != 52
        && introduced->child("Type").child("Subtype").text("Name") == u"Control"
        && xml_placed.integer("Component_CategoryIndex") == 52,
        "library classifications allocate scoped keys while instance overrides keep their values");

    auto pin_with_omitted_pad = pins.child("Pin", 2);
    pin_with_omitted_pad.set("Pad", Null{});
    const auto pads = pattern.child("Pads");
    auto inactive = pads.child("Pad", 1).copy_to(pads, "Pad", 2);
    inactive.update({{"Id", std::int64_t{77}}, {"Number_New", std::int64_t{1}}});
    inactive.move_to(pads, "Pad", 1);
    const auto terminal = inactive.add("PadTerminal", sample_pad_terminal());
    pin_with_omitted_pad.set("Pad", inactive);
    check(inactive.integer("Number_New") == 1 && !inactive.follows_ordinal("Number_New"),
        "reordering preserves the inactive marker even when it matches the new position");
    auto model = pattern.child("Model3D");
    model.update({{"Model3DFile", u"X:/Fixture/Models/Case.step"}, {"Model3DFile_Variable", u""}});
    ConversionReport report;
    schematic::XmlOutputContext context;
    context.version = 52;
    context.project_dir = u"X:/Fixture";
    context.path_variables.emplace();
    context.diagnostics.report = &report;
    const auto projected = read(schematic::write_dchxml(document, context)).root().child("Schematic")
        .child("Components").child("Part", 2);
    const auto projected_pattern = projected.child("Pattern");
    const auto missing_pin = projected.child("Pins").child("Pin", 2);
    const auto missing = std::get<UnresolvedReference>(missing_pin.get("Pad"));
    check(missing.selector == std::vector<NamedValue>{{"Index", std::int64_t{77}}}
        && projected_pattern.child("Pads").child_count("Pad") == 4
        && pin_with_omitted_pad.target("Pad") == inactive
        && std::ranges::any_of(report.notices, [](const auto& notice) { return notice.rule == "inactive-pad-assignment"; }),
        "an inactive physical pad becomes an explicitly unavailable public key only in output");
    check(std::ranges::count_if(report.notices, [&](const auto& notice) {
        return notice.rule == "inactive-pad-terminals" && notice.severity == Severity::warning
            && notice.paths == std::vector{inactive.path()};
    }) == 1 && terminal.number("ShapeHeight") == 2.,
        "the placed pad reports its omitted terminals separately from the retained pin key");
    check(projected_pattern.child("Model3D").text("Model3DFile_Variable") == u"%projectdir%/Models/Case.step"
        && model.text("Model3DFile_Variable").empty(), "placed model paths use optional export aliases");
}

void check_schematic_xml_active_viewport() {
    auto source = read(input);
    auto root = source.root();
    const auto pages = root.child("Schematic").child("Pages");
    const auto first = pages.child("Page"), second = pages.child("Page", 1);
    root.set("Scale", 186.25);
    root.set("Xpos", -12.3456);
    root.set("Ypos", 44.25);
    const auto last_scale = second.number("PageScale");
    const auto last_x = second.number("PageXPos");
    const auto last_y = second.number("PageyPos");
    for (const int version : {46, 52}) {
        ConversionReport report;
        schematic::XmlOutputContext options;
        options.version = version;
        options.units = LengthUnit::inch;
        options.diagnostics = {&report};
        const auto normal = read(schematic::write_dchxml(source, options));
        check(normal.root().number("Scale") == 186.25
            && std::abs(normal.root().number("Xpos") + 12.3456) < 1e-12
            && std::abs(normal.root().number("Ypos") - 44.25) < 1e-12,
            "DCHXML restores the intended zoom and pan on the active sheet");
        check(std::ranges::count_if(report.notices, [](const auto& note) {
            return note.rule == "schematic-xml-active-viewport" && note.severity == Severity::info;
        }) == 1, "the viewport projection reports the affected sheet");
        options.active_sheet = 0;
        const auto overridden = read(schematic::write_dchxml(source, options));
        const auto saved = overridden.root().child("Schematic");
        const auto previously_active = saved.child("Pages").child("Page", 1);
        check(saved.integer("ActiveSheet") == 0
            && overridden.root().number("Scale") == first.number("PageScale") * 100.
            && previously_active.number("PageScale") == 1.8625
            && std::abs(previously_active.number("PageXPos") + 12.3456) < 1e-12
            && std::abs(previously_active.number("PageyPos") - 44.25) < 1e-12,
            "an active-sheet override keeps the original current view on its own sheet");
    }
    check(second.number("PageScale") == last_scale && second.number("PageXPos") == last_x
        && second.number("PageyPos") == last_y, "the viewport projection leaves the source snapshot intact");
}

void check_schematic_xml_output() {
    auto source = read(input);
    const auto design = source.root().child("Schematic");
    auto normal_sheet = design.child("Pages").child("Page");
    normal_sheet.set("PageHiddenId", std::int64_t{413});
    const auto nets = design.child("Nets");
    auto clock = nets.child("Net");
    clock.set("Name", u"Edited clock");
    auto clock_class = *clock.target("Class");
    clock_class.set("Clearance", .5);
    auto active_wire = clock.child("Lines").child("Line");
    clock.set("ActiveRoute", active_wire);
    auto bus = design.child("Buses").child("Bus");
    auto active_bus_wire = bus.child("Lines").child("Line");
    bus.set("ActiveRoute", active_bus_wire);
    clock.move_to(nets, "Net", 1);
    auto connector = design.child("PageConnectors").child("PageConnector");
    active_wire.set("Region", std::int64_t{0});
    bus.set("Region", std::int64_t{7});
    active_bus_wire.set("Region", std::int64_t{9});
    connector.set("Region", std::int64_t{11});
    check(!design.child("Groups").child("Group").boolean("Enabled"), "authored inactive group control");

    ConversionReport report;
    schematic::XmlOutputContext options;
    options.version = 52;
    options.diagnostics = {&report};
    options.units = LengthUnit::inch;
    options.active_sheet = 0;
    options.project_dir = u"Project & Assembly";
    options.grid_snap = false;
    const auto bytes = schematic::write_dchxml(source, options);
    check(bytes.find("Version=\"5.3.5.1\" Units=\"inch\"") != bytes.npos, "native source header uses selected version and units");
    const auto reopened = read(bytes);
    const auto saved = reopened.root().child("Schematic");
    const auto sheet = saved.child("Pages").child("Page", 1);
    check(saved.target("ActivePage") == saved.child("Pages").child("Page")
        && saved.child("Pages").child("Page").integer("PageHiddenId") == 413
        && sheet.integer("PageHiddenId") == 429496 && normal_sheet.integer("PageHiddenId") == 413
        && std::ranges::none_of(report.notices, [](const auto& note) { return note.rule == "normal-sheet-id"; }),
        "current XML retains normal and hierarchy IDs and sheet links");
    check(reopened.root().number("Scale") == 100. && saved.integer("ActiveSheet") == 0
        && saved.text("ProjectDir") == u"Project & Assembly" && !saved.child("Settings").boolean("GridSnap")
        && saved.child("Settings").boolean("UnitsINCH") && saved.child("Settings").number("PartFontSize") == 2.5
        && design.integer("ActiveSheet") == 1 && design.child("Settings").boolean("UnitsMM"),
        "export context affects the destination without editing the source");
    const auto saved_clock = saved.child("Nets").child("Net", 1);
    const auto first_bus = saved.child("Buses").child("Bus");
    const auto saved_drawing = saved.child("Shapes").child("Shape");
    check(std::abs(saved_clock.number("Width") - .75) < 1e-14 && std::abs(saved_clock.number("Clearance") - .5) < 1e-14
        && clock.number("Width") == .75 && clock.number("Clearance") == .5
        && clock.target("ActiveRoute") == active_wire && bus.target("ActiveRoute") == active_bus_wire
        && !saved_clock.target("ActiveRoute") && !first_bus.target("ActiveRoute"),
        "DCHXML retains class routing rules and clears UI selections only in the destination");
    check(std::ranges::none_of(report.notices, [](const auto& notice) {
        return notice.rule == "net-route-preferences";
    }) && std::ranges::count_if(report.notices, [](const auto& notice) {
        return notice.rule == "active-route-selection" && notice.severity == Severity::info;
    }) == 2, "routing diagnostics identify only the omitted UI selections");
    const auto region_paths = std::vector{active_wire.path(), bus.path(), active_bus_wire.path(), connector.path()};
    check(std::ranges::count_if(report.notices, [](const auto& notice) {
        return notice.rule == "schematic-xml-region-omission";
    }) == region_paths.size() && std::ranges::all_of(region_paths, [&](const auto& path) {
        return std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == "schematic-xml-region-omission" && notice.severity == Severity::warning
                && notice.paths == std::vector{path};
        });
    }), "each saved route region omitted by XML has a warning at its object");
    check(saved_clock.child("Lines").child("Line").integer("Region") == -1
        && first_bus.integer("Region") == -1 && first_bus.child("Lines").child("Line").integer("Region") == -1
        && saved.child("PageConnectors").child("PageConnector").integer("Region") == -1
        && active_wire.integer("Region") == 0 && bus.integer("Region") == 7
        && active_bus_wire.integer("Region") == 9 && connector.integer("Region") == 11,
        "region indices become unassigned only in the XML destination");
    check(saved_clock.text("Name") == u"Edited clock" && saved_clock.integer("HiddenId") == 751
        && first_bus.child("Nets").child("pt").target("Net") == saved_clock
        && saved.child("DifferentialPairs").child("DifferentialPair").target("PositiveNet") == saved_clock
        && saved_drawing.target("NetLabelTarget") == saved_clock && saved_drawing.target("Sheet") == sheet
        && !saved.child("Groups").child("Group").boolean("Enabled"),
        "native output projects reordered connectivity and retains inactive group records");
    check(saved_clock.child("Lines").child("Line", 1).target("Endpoint2")
            == first_bus.child("Lines").child("Line").child("Points").child("pt", 1)
        && saved.child("ssimulator").child("signals").child("signal").target("SignalTarget") == saved_clock
        && saved.child("ssimulator").child("OptionsDC").integer("Iteration") == 15
        && saved.child("Shapes").child("Shape", 2).boolean("PictureFlipped"),
        "native XML round-trip keeps electrical routing, simulator settings and picture orientation");
    const auto grid = sheet.child("TitleBlocks").child("TitleBlock", 3);
    const auto table = saved.child("Tables").child("Table");
    check(grid.child("Cells").child("Cell").target("TitleFieldRef") == grid.child("Contents").child("Content", 1)
        && table.child("Cells").child("Cell").text("Text") == u"Input\n\nClock"
        && table.target("Sheet") == sheet && table.child("Cells").child("Cell").boolean("FontMono"),
        "native XML round-trip keeps styled cells and title identity links");

    ConversionReport legacy;
    auto legacy_options = options;
    legacy_options.diagnostics = {&legacy};
    legacy_options.version = 46;
    const auto older = read(schematic::write_dchxml(source, legacy_options)).root().child("Schematic");
    check(older.child("Settings").number("PartFontSize") == 2.
        && !older.child("Shapes").child("Shape", 2).boolean("PictureFlipped")
        && older.child("Nets").child("Net", 1).integer("HiddenId") == 1,
        "older XML selects compatibility font size, picture and net fields");
    for (const auto name : {"fractional-font-size", "picture-flipped", "net-hidden-id"})
        check(std::ranges::any_of(legacy.notices, [&](const auto& note) { return note.rule == name; }),
            "older XML projections report omitted facts");
    check(older.child("Pages").child("Page").integer("PageHiddenId") == 0
        && older.child("Pages").child("Page", 1).integer("PageHiddenId") == 429496
        && std::ranges::count_if(legacy.notices, [&](const auto& notice) {
            return notice.rule == "normal-sheet-id" && notice.severity == Severity::warning
                && notice.paths == std::vector<std::string>{normal_sheet.path()};
        }) == 1, "older XML reports the normal sheet's omitted ID and retains the hierarchy ID");
    for (int version = 46; version <= 52; ++version) {
        const auto blank = schematic::new_schematic(u"Å & β");
        ConversionReport blank_report;
        schematic::XmlOutputContext blank_options;
        blank_options.version = version;
        blank_options.diagnostics.report = &blank_report;
        const auto data = schematic::write_dchxml(blank, blank_options);
        const auto drawing = read(data).root().child("Schematic");
        check(drawing.child("Pages").child("Page").text("Name") == u"Å & β", "all XML output versions reopen");
        check(std::ranges::none_of(blank_report.notices,
            [](const auto& note) { return note.rule == "inactive-simulator"; }),
            "reconstructable simulator defaults need no warning");
    }
    const auto dormant = schematic::new_schematic();
    auto ac = dormant.root().child("Schematic").child("ssimulator").child("sim_ac");
    ConversionReport dormant_report;
    schematic::XmlOutputContext dormant_options;
    dormant_options.version = 49;
    dormant_options.diagnostics.report = &dormant_report;
    const auto default_frequency = ac.text("StartFrequency");
    ac.set("StartFrequency", u"125");
    const auto dormant_output = schematic::write_dchxml(dormant, dormant_options);
    check(std::ranges::any_of(dormant_report.notices, [](const auto& note) {
        return note.rule == "inactive-simulator" && note.severity == Severity::warning;
    }), "older XML warns when it omits edited inactive simulator arguments");
    const auto reopened_ac = read(dormant_output).root().child("Schematic").child("ssimulator").child("sim_ac");
    check(ac.text("StartFrequency") == u"125" && reopened_ac.text("StartFrequency") == default_frequency,
        "older XML omission leaves source settings intact and reconstructs defaults on import");
    auto picture = design.child("Shapes").child("Shape", 2);
    picture.set("Picture_File", u"");
    picture.set("Picture_File_Variable", u"");
    picture.set("BitmapIndex", std::int64_t{1});
    const auto missing = read(schematic::write_dchxml(source, options)).root().child("Schematic").child("Shapes").child("Shape", 2);
    check(missing.text("Picture_File").empty() && missing.integer("BitmapIndex") == -1
        && std::ranges::any_of(report.notices, [](const auto& note) { return note.rule == "unresolved-picture-reference"; }),
        "unavailable bitmap index becomes an unassigned source with a warning");
    options.legacy_picture_files = {u"", u"Pictures/assembly.bmp"};
    auto settings = design.child("Settings");
    settings.remove("PartFontSize");
    settings.remove("PartFontColor");
    settings.remove("UsePartFontColor");
    auto sim = design.child("ssimulator");
    sim.set("tp", std::int64_t{10});
    sim.child("sim_digital").set("GroupBuses", u"+");
    options.version = 51;
    const auto compatible = read(schematic::write_dchxml(source, options)).root().child("Schematic");
    check(compatible.child("Shapes").child("Shape", 2).text("Picture_File") == u"Pictures/assembly.bmp"
        && picture.integer("BitmapIndex") == 1 && compatible.child("Settings").number("PartFontSize") == 2.
        && compatible.child("ssimulator").integer("tp") == 10
        && compatible.child("ssimulator").child("sim_digital").text("GroupBuses") == u"+",
        "explicit picture filenames, optional defaults and older digital syntax reopen");
    options.version = 49;
    const auto old_sim = read(schematic::write_dchxml(source, options)).root().child("Schematic").child("ssimulator");
    check(old_sim.integer("tp") == 0, "digital simulation is inactive before DCHXML schema 50");
    options.version = 53;
    try { (void)schematic::write_dchxml(source, options); }
    catch (const UnsupportedFileError&) { return; }
    throw std::runtime_error("unsupported schematic XML output version was accepted");
}

void check_optional_marking_font() {
    for (const int version : {46, 52}) {
        const auto verify = [&](const Value& selected) {
            auto document = schematic::new_schematic();
            auto drawing = document.root().child("Schematic");
            drawing.set("PartFontVector", false);
            if (!std::holds_alternative<Null>(selected)) drawing.child("Settings").set("MarkingFontName", selected);
            const auto saved = schematic::write_dchxml(document, {.version = version});
            const auto reopened = read(saved);
            const auto imported = reopened.root().child("Schematic").child("Settings");
            check(imported.get("MarkingFontName", Null{}) == selected, "missing, empty and named marking families stay distinct");
            check(schematic::write_dchxml(reopened, {.version = version}) == saved, "marking family is stable after reopen");
        };
        verify(Null{});
        verify(std::u16string{});
        verify(std::u16string{u"Arial"});
    }
}

void check_sheet_fill_color() {
    std::string fixture(input);
    constexpr std::string_view drawings = "<Shapes>";
    fixture.insert(fixture.find(drawings) + drawings.size(), R"xml(
        <Shape Sheet="3" Type="FillObround" Color="2241348"><Points><Point X="0" Y="0"/><Point X="3" Y="2"/></Points></Shape>
        <Shape Sheet="3" Type="FillRect" Color="21"><Points><Point X="5" Y="0"/><Point X="8" Y="2"/></Points></Shape>
    )xml");
    const auto design = read(fixture);
    const auto shapes = design.root().child("Schematic").child("Shapes");
    auto obround = shapes.child("Shape");
    auto rectangle = shapes.child("Shape", 1);
    check(obround.integer("Color") == 0x223344 && obround.integer("BrushColor") == 0x223344
        && rectangle.integer("BrushColor") == 21, "the single XML color initializes both drawing colors");
    constexpr std::int64_t fill_color = 0xaa33bb;
    obround.set("BrushColor", fill_color);
    for (const auto version : schematic::xml_write_versions()) {
        ConversionReport report;
        schematic::XmlOutputContext options;
        options.version = version;
        options.diagnostics.report = &report;
        const auto saved = read(schematic::write_dchxml(design, options));
        const auto reopened = saved.root().child("Schematic").child("Shapes").child("Shape");
        check(reopened.integer("Color") == 0x223344 && reopened.integer("BrushColor") == 0x223344
            && obround.integer("BrushColor") == fill_color, "XML projects the single color without editing the source");
        check(std::ranges::count_if(report.notices, [](const auto& notice) {
            return notice.rule == "sheet-drawing-fill-color";
        }) == 1 && std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == "sheet-drawing-fill-color" && notice.severity == Severity::warning
                && notice.paths == std::vector{obround.path()};
        }), "only the filled sheet drawing with an independent color receives the warning");
    }
    ConversionReport report;
    schematic::XmlOutputContext options;
    options.diagnostics.report = &report;
    obround.set("BrushColor", std::int64_t{0});
    (void)schematic::write_dchxml(design, options);
    check(std::ranges::any_of(report.notices, [&](const auto& notice) {
        return notice.rule == "sheet-drawing-fill-color" && notice.severity == Severity::warning
            && notice.paths == std::vector{obround.path()};
    }), "a black fill is distinct when XML saves a nonblack outline color");
}

void check_free_wire_ends() {
    constexpr std::string_view routes = R"xml(<Nets><Net Id="0"><Wires>
        <Wire Id="0" Sheet="0" Connected1="Free" Object1="20" SubObject1="3" Bus1="9"><Points>
          <Point X="0" Y="0" Dir="-1"/><Point X="8" Y="0" Dir="0"/>
        </Points></Wire>
        <Wire Id="1" Sheet="0" Connected1="4" Connected2="Wire" Object2="0" SubObject2="1" Bus2="0"><Points>
          <Point X="4" Y="3" Dir="-1"/><Point X="4" Y="0" Dir="1"/>
        </Points></Wire>
      </Wires></Net></Nets>)xml";
    auto fixture = schematic::write_dchxml(schematic::new_schematic(), {.version = 46});
    fixture.insert(fixture.find("</Schematic>"), routes);
    const auto design = read(fixture);
    const auto wires = design.root().child("Schematic").child("Nets").child("Net").child("Lines");
    auto first = wires.child("Line");
    const auto second = wires.child("Line", 1);
    check(first.integer("ConnectMode1") == -1 && first.integer("ConnectMode2") == -1
        && second.integer("ConnectMode1") == -1 && second.integer("ConnectMode2") == 1,
        "lexical and omitted XML free modes reopen as ordinary disconnected wire ends");
    check(!first.has("FreeMode1") && !second.has("FreeMode1") && !first.target("Endpoint1")
        && second.target("Endpoint2") == first.child("Points").child("pt", 1),
        "irrelevant free selectors do not compete with the live wire attachment");

    first.set("FreeMode1", std::int64_t{4});
    for (const auto version : schematic::xml_write_versions()) {
        ConversionReport report;
        schematic::XmlOutputContext options;
        options.version = version;
        options.diagnostics.report = &report;
        const auto reopened = read(schematic::write_dchxml(design, options));
        const auto lines = reopened.root().child("Schematic").child("Nets").child("Net").child("Lines");
        const auto host = lines.child("Line");
        check(first.integer("ConnectMode1") == 4 && host.integer("ConnectMode1") == -1
            && host.child("Points").child("pt", 1).number("X") == 24.
            && lines.child("Line", 1).target("Endpoint2") == host.child("Points").child("pt", 1),
            "XML normalizes the free-mode spelling with geometry and connectivity intact");
        check(std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == "schematic-xml-free-endpoint" && notice.severity == Severity::info
                && notice.paths == std::vector{first.path()};
        }), "free endpoint projection is informational");
    }
}

void check_group_origins() {
    auto doc = read(R"xml(<Source Type="DipTrace-Schematic" Version="4.3.0.5" Units="mm">
  <Schematic>
    <SheetSettings><Sheets><Sheet><Id>0</Id><Name>Sheet 1</Name></Sheet></Sheets></SheetSettings>
    <Settings><Markings><RefDesGlobal/><NameGlobal/><ValueGlobal/><ManufacturerGlobal/><DatasheetGlobal/></Markings>
      <Grid><Size>1</Size></Grid><Origin/>
      <LineWidth><Wire>0.1</Wire><NodeSize>0.3</NodeSize><Bus>0.3</Bus><Table>0.1</Table><Titles>0.1</Titles></LineWidth>
      <BusConnections><Show>NetName</Show><Position>Above</Position></BusConnections><PinNumbers/>
    </Settings>
    <Groups><Group Id="3"/><Group Id="5"/><Group Id="7"/><Group Id="11"/></Groups>
    <Buses><Bus Id="0"><Wires><Wire Group="3">
      <Points><Point X="18" Y="25"/><Point X="60" Y="25"/><Point X="60" Y="48"/></Points>
    </Wire></Wires></Bus></Buses>
    <Tables><Table Group="5" X1="32" Y1="134" X2="57" Y2="145" CellWidth="25" CellHeight="11">
      <ColWidths><Item>25</Item></ColWidths><RowHeights><Item>11</Item></RowHeights>
      <Cells><Cell><Cell X2="25" Y2="11"/></Cell></Cells>
    </Table></Tables>
    <Shapes>
      <Shape Group="3" Type="Line" LineWidth="3"><Points><Point X="5" Y="20"/><Point X="6" Y="21"/></Points></Shape>
      <Shape Group="5" Type="Line"><Points><Point X="5" Y="110"/><Point X="6" Y="111"/></Points></Shape>
      <Shape Group="7" Type="Line"><Points><Point X="5" Y="165"/><Point X="6" Y="166"/></Points></Shape>
      <Shape Group="7" Type="Arc"><Points><Point X="67" Y="165"/><Point X="85" Y="183"/><Point X="67" Y="192"/></Points></Shape>
      <Shape Group="11" Type="Line"><Points><Point X="5" Y="215"/><Point X="6" Y="216"/></Points></Shape>
      <Shape Group="11" Type="Text"><Points><Point X="38" Y="240"/></Points><TextLines><TextLine>Labels</TextLine></TextLines></Shape>
    </Shapes>
  </Schematic>
</Source>)xml");
    const auto design = doc.root().child("Schematic");
    const auto groups = design.child("Groups");
    auto bus = groups.child("Group");
    const auto table = groups.child("Group", 1), arc = groups.child("Group", 2), text = groups.child("Group", 3);
    check(bus.number("X") == 97.5 && bus.number("Y") == -102. &&
        table.number("X") == 93. && table.number("Y") == -366. &&
        std::abs(arc.number("X") - 136.0954) < .00005 && arc.number("Y") == -535.5,
        "group origins use member geometry including the extremum between arc vertices");
    check(text.number("X") == 0. && text.number("Y") == 0. && text.incoming().size() == 2,
        "an unavailable text envelope leaves the group and its memberships intact");

    ConversionReport report;
    schematic::XmlOutputContext options;
    options.diagnostics.report = &report;
    bus.set("X", 0.);
    const auto xml = schematic::write_dchxml(doc, options);
    const auto has_origin_notice = [&](const Record& group, Severity severity) {
        return std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == "schematic-group-position" && notice.severity == severity &&
                notice.paths == std::vector{group.path()};
        });
    };
    check(has_origin_notice(bus, Severity::warning) && has_origin_notice(arc, Severity::info) &&
        !has_origin_notice(arc, Severity::warning) && bus.number("X") == 0.,
        "XML export distinguishes an independent origin from a reconstructed one");
    const auto reopened = read(xml).root().child("Schematic").child("Groups");
    check(reopened.child("Group").number("X") == 97.5 && reopened.child("Group", 2).number("X") == arc.number("X"),
        "the reconstructed origins are stable through XML output and its group key projection");
}

template<class Error>
void reject(std::string_view old_text, std::string_view new_text) {
    std::string changed(input);
    changed.replace(changed.find(old_text), old_text.size(), new_text);
    ConversionReport report;
    try { (void)read(changed, {&report}); }
    catch (const Error&) {
        check(report.notices.size() == 1 && report.notices.front().operation == Operation::import_, "structured rejection report");
        return;
    }
    throw std::runtime_error("invalid or unimplemented XML input was accepted");
}
}

int main() {
    try {
        check_layout_and_settings();
        check_embedded_pattern_library();
        check_named_pad_style_output();
        check_embedded_symbol_library();
        check_secondary_placement_uses_primary_pattern();
        check_identical_cached_secondary_footprint_binding();
        check_unattached_footprint_stability();
        check_legacy_footprint_boundary_placeholders();
        check_legacy_symbol_without_footprint();
        check_legacy_net_port_without_footprint();
        check_pin_label_conflicts();
        check_positional_unavailable_pad_output();
        check_dch_unavailable_pin_uses_unique_pad_label();
        check_xml_footprint_unavailable_pad_output();
        check_dch_library_omissions();
        check_embedded_library_output();
        check_inline_footprint_classification();
        check_footprint_frame_survives_binary_saves();
        check_asc_extent_uses_saved_geometry();
        check_cached_slot_path_omissions();
        check_empty_pad_terminal_output();
        check_default_mask_paste_round_trip();
        check_inactive_pad_geometry();
        check_grouped_placement_reuses_cached_symbol();
        check_placement_datasheet_stability();
        check_component_styles_respect_cache_boundary();
        check_supplemental_literal_symbol_text();
        check_supplemental_multipart_styles_share_a_footprint();
        check_net_port_style_rebuilds_from_placement();
        check_placement_style_catalogue_keys();
        check_inline_component_classification();
        check_generated_style_reuses_placement_number_visibility();
        check_placement_fields_share_a_symbol_style();
        check_rotated_symbol_shares_its_measured_extent();
        check_pin_assignment_requires_a_distinct_symbol_style();
        check_placed_base_name_initialization();
        check_placed_symbols();
        check_schematic_xml_active_viewport();
        check_schematic_xml_output();
        check_optional_marking_font();
        check_sheet_fill_color();
        check_free_wire_ends();
        check_group_origins();
        const auto families = schematic::xml_read_families();
        check(!families.empty() && families.front() == std::array{4, 3} && families.back() == std::array{5, 3},
            "published XML input families");
        const auto versions = schematic::xml_write_versions();
        check(versions.size() == 7 && versions.front() == schematic::xml_default_write_version()
            && versions.back() == 52, "published XML output revisions");
        reject<UnsupportedFileError>("5.3.5.1", "7.0.0.0");
        reject<xml::Error>("<Id>3</Id>", "<Id>12</Id>");
        reject<xml::Error>("<ActiveSheet>1</ActiveSheet>", "<ActiveSheet>3</ActiveSheet>");
        reject<xml::Error>("<FontSizeFloat>2.5</FontSizeFloat>", "<FontSizeFloat>2.5</FontSizeFloat><Unknown>4</Unknown>");
        reject<xml::Error>("<Components/>", "<Components><Part Id=\"1\"/></Components>");
        reject<xml::Error>("Field Id=\"9007199254740992\"", "Field Id=\"9007199254740993\"");
        reject<xml::Error>("FieldId=\"9007199254740993\"", "FieldId=\"32\"");
        reject<xml::Error>("<Item>15</Item>", "");
        reject<xml::Error>("Table Id=\"33\" Sheet=\"3\" Group=\"71\"", "Table Id=\"33\" Sheet=\"3\" Group=\"72\"");
        reject<xml::Error>("Table Id=\"33\" Sheet=\"3\"", "Table Id=\"33\" Sheet=\"4\"");
        reject<xml::Error>("Shape Id=\"792\" Sheet=\"3\"", "Shape Id=\"792\" Sheet=\"-1\"");
        reject<xml::Error>("Net Id=\"21\"", "Net Id=\"19\"");
        reject<xml::Error>("Wire Id=\"2\"", "Wire Id=\"80\"");
        reject<xml::Error>("Bus1=\"19\"", "Bus1=\"21\"");
        reject<xml::Error>("NetId=\"21\" ConnectionNumber=\"8\"", "NetId=\"27\" ConnectionNumber=\"8\"");
        std::cout << "Schematic XML layout, settings and connectivity checks passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
