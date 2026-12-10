#include <diptrace/schematic.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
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
    check(pattern.text("Name") == u"Sensor package" && pattern.number("Width") == 36. && pattern.number("OriginX") == 6.
        && pads.child_count("Pad") == 4 && pad.number("X") == 15. && pad.number("Y") == 6.
        && pad.follows_ordinal("Number_New") && pad.number("PadWidth_New") == 4.5 && pad.boolean("Standard")
        && pad.target("GroupRef") == group && group.number("X") == 3. && group.number("Y") == 6.
        && other.boolean("Sided") && other.integer("Id") == 9007199254740993,
        "native footprint keeps authored extents and geometry in the schematic frame");
    check(drawing.target("Pad") == pad && holes.child_count("Hole") == 3
        && dim.target("Attachment1") == other && dim.target("Attachment2") == holes.child("Hole", 1)
        && dim.number("FontWidth") == .75 && cache.child("PadStyles").child("PadStyle").text("Name") == u"Spare"
        && cache.child("PadStyles").child("PadStyle", 1).text("Name") == u"Another",
        "locations use exact pad keys and unused styles stay editable");
    pad.move_to(pads, "Pad", 2);
    check(drawing.target("Pad") == pad && dim.target("Attachment1") == other && pad.integer("Number_New") == 2,
        "embedded geometry selections follow pad reordering");
}

std::string embedded_symbol_source() {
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
    source.insert(source.find("<SheetSettings>"), "<DesignCache Count=\"1\"/>");
    return source;
}

void check_embedded_symbol_library() {
    auto source = embedded_symbol_source();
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
    check(link.target("Slot") == slot && design.integer("DesignCache_Count") == 0
        && cache.child_count("Patterns") == 0 && second_slot.child("Definition").child("Pattern").child("Pads").child_count("Pad") == 2,
        "the active cache prefix and owned definitions are linked");
    check(part.text("Name") == u"Sensor" && part.text("PartName") == u"A"
        && part.integer("ShowNumbers") == 2 && part.number("Width") == 30.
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
}

void check_dch_unavailable_pad_output() {
    auto source = embedded_symbol_source();
    constexpr std::string_view missing = R"(<Pin X="3" Y="-2" PadId="97"/>)";
    source.insert(source.find(missing), R"(<Pin X="4" Y="-2" PadId="2"/>)");
    const auto document = read(source);
    const auto pins_in = [](const Document& model) {
        return model.root().child("Schematic").child("CacheLib").child("Slots").child("Slot")
            .child("Definition").child("Part").child("Pins");
    };
    const auto pins = pins_in(document);
    const auto missing_pad = pins.child("Pin", 2).get("Pad");
    check(std::holds_alternative<UnresolvedReference>(missing_pad), "XML key 2 is unavailable");

    ConversionReport report;
    const auto saved = schematic::read_dch(schematic::write_dch(document, {.diagnostics = {&report}}));
    const auto reopened = pins_in(saved);
    check(reopened.child("Pin", 0).target("Pad") && reopened.child("Pin", 1).target("Pad"),
        "DCH keeps the two resolved cached pin selections");
    check(reopened.child("Pin", 2).integer("Number") == -1 && !reopened.child("Pin", 2).target("Pad")
        && reopened.child("Pin", 3).integer("Number") == 97
        && std::holds_alternative<UnresolvedReference>(reopened.child("Pin", 3).get("Pad")),
        "DCH only clears an unavailable key that would become a live pad position");
    check(pins.child("Pin", 2).get("Pad") == missing_pad, "DCH output leaves the unavailable source selector unchanged");
    check(std::count_if(report.notices.begin(), report.notices.end(), [](const ConversionNotice& notice) {
        return notice.rule == "unresolved-pad-assignment" && notice.severity == Severity::warning;
    }) == 1, "DCH reports the omitted selector exactly once");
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
    check(saved_slot.child("Definition", 1).child("Pattern").child("Model3D").text("Model3DFile") == u"Parts/Model.step"
        && cache.child("Patterns").child_count("Pattern") == 1 && cache.child("PadStyles").child_count("PadStyle") == 2
        && cache.child("PatternCategories").child("Category").text("Name") == u"Connectors"
        && pin.number("SignalDelay") == 1.5 && part.text("Datasheet") == u"Symbol notes",
        "binary projection leaves the authored model intact");
    for (const std::string_view rule : {"standalone-library-resources", "unused-pattern-catalog", "default-pad-side",
            "footprint-reference-prefix", "footprint-datasheet", "cached-symbol-datasheet", "cached-pin-delay",
            "cached-label-options", "cached-drawing-flags", "cached-secondary-model-path"})
        check(std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == rule && notice.severity == Severity::warning;
        }), "DCH reports each omitted authored library choice");
}

void check_embedded_library_output() {
    const auto document = read(embedded_symbol_source());
    const auto source = document.root().child("Schematic");
    const auto source_definition = source.child("CacheLib").child("Slots").child("Slot").child("Definition");
    const auto source_pattern = source_definition.child("Pattern");
    const auto source_pad = source_pattern.child("Pads").child("Pad", 1);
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
    check(first.integer("Id") == 0 && second.integer("Id") == 9007199254740993 && pads.child_count("Pad") == 4
        && first.boolean("Standard") && second.boolean("Sided")
        && pins.child("Pin").target("Pad") == first && pins.child("Pin", 1).target("Pad") == second
        && std::holds_alternative<UnresolvedReference>(pins.child("Pin", 2).get("Pad")),
        "DCHXML preserves declared public pad keys, standard style, and a reserved unavailable pad selection");
    check(shape.target("Pad") == first && dimension.target("Attachment1") == second && dimension.target("Attachment2") == hole
        && connection.target("Pad1") == first && connection.target("Pad2") == second
        && first.target("GroupRef") == pattern.child("Pattern_Groups").child("pt"),
        "DCHXML footprint-local links all follow the projected object keys");
    check(source_pad.number("X") == 15. && source_pattern.number("Width") == 36.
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
    const auto restored = reopened.child("Slot", empty.ordinal());
    const auto restored_populated = reopened.child("Slot");
    check(restored_populated.text("LibPath") == u"library/cache.eli"
        && restored_populated.text("VariablePath") == u"%projectdir%/library/cache.eli",
        "DCHXML 5.3 preserves both paths on a populated slot");
    const auto older = slots_of(read(schematic::write_dchxml(document, {.version = 46})));
    check(older.child("Slot").text("LibPath").empty(), "older DCHXML omits the cached path");
    check(reopened.child_count("Slot") == slots.child_count("Slot") && !restored.child_count("Definition")
        && restored.text("LibPath").empty() && restored.get("Model3DFile_Variable", u"") == Value{u""}
        && empty.text("LibPath") == u"libraries/parts.eli"
        && empty.text("Model3DFile_Variable") == u"models/enclosure.step",
        "empty slots reopen and source paths remain editable");
}

RecordInit sample_pad_terminal() {
    return {"PadTerminal", {{"Type", std::int64_t{2}}, {"X", .25}, {"Y", 0.}, {"Angle", 0.},
        {"ShapeWidth", 1.}, {"ShapeHeight", 2.}, {"ShapeCorner", 0.}}, {}};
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
    }
    check(source_pad.boolean("Standard") && point.number("X") == 1.5
        && terminal.number("ShapeHeight") == 2. && inactive.child_count("PadTerminal") == 1,
        "export leaves the edited pad and inactive terminal intact");
    const auto binary = schematic::read_dch(schematic::write_dch(document));
    const auto saved_inactive = definition(binary).child("Pattern").child("Pads").child("Pad", 2);
    check(saved_inactive.integer("Number_New") == -1 && saved_inactive.child("PadTerminal").number("ShapeHeight") == 2.,
        "DCH retains the terminal attached to a saved inactive pad");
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
    const auto slots = design.child("CacheLib").child("Slots");
    check(slots.child_count("Slot") == 1, "the rotated placement reuses its grouped cached symbol");
    const auto cached = slots.child("Slot").child("Definition").child("Part");
    const auto group = cached.child("Groups").child("pt");
    const auto placed = design.child("Components").child("Part");
    check(placed.child("Pins").child("Pin").integer("Group") == 0
        && cached.child("Pins").child("Pin").target("GroupRef") == group
        && cached.child("Shapes").child("Shape").target("GroupRef") == group
        && group.number("X") == 6. && group.number("Y") == 3.,
        "group geometry and member assignments survive the match");
    check(schematic::write_dchxml(reopened, {.version = 52}) == output, "the next save keeps the same cached definition");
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
            check(slots(current).child_count("Slot") == 1
                && slots(current).child("Slot").child("Definition").child("Part").text("Datasheet").empty()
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
    ConversionReport report;
    (void)schematic::write_dch(active, {.diagnostics = {&report}});
    check(slots(active).child("Slot").child("Definition").child("Part").text("Datasheet") == u"sensor.pdf"
        && std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "cached-symbol-datasheet" && notice.severity == Severity::warning;
        }), "an independently cached datasheet remains editable and warns on binary export");

    source.insert(source.find("</Part></Components>") + std::string_view{"</Part>"}.size(), R"xml(
    <Part Id="72" ComponentStyle="Placed" Sheet="3">
      <RefDes>U2</RefDes><Datasheet>replacement.pdf</Datasheet><Pins><Pin/></Pins>
    </Part>)xml");
    const auto distinct = read(source);
    check(slots(distinct).child("Slot").child("Definition").child("Part").text("Datasheet") == u"sensor.pdf"
        && design(distinct).child("Components").child("Part", 1).text("Datasheet") == u"replacement.pdf",
        "overridden placements leave the style's own datasheet independent");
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
    check(block.target("HierarchyPage") == pages.child("Page", 1) && block_pin.target("Connector") == connector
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

    const auto xml_design = read(schematic::write_dchxml(document, {.version = 52})).root().child("Schematic");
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
    check(xml_placed.text("BaseName") == u"Original Name" && xml_placed.text("LibPath_Variable") == placed.text("LibPath_Variable")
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

void check_schematic_xml_output() {
    auto source = read(input);
    const auto design = source.root().child("Schematic");
    auto normal_sheet = design.child("Pages").child("Page");
    normal_sheet.set("PageHiddenId", std::int64_t{413});
    const auto nets = design.child("Nets");
    auto clock = nets.child("Net");
    clock.set("Name", u"Edited clock");
    clock.set("Width", .75);
    clock.set("Clearance", .5);
    const auto active_wire = clock.child("Lines").child("Line");
    clock.set("ActiveRoute", active_wire);
    auto bus = design.child("Buses").child("Bus");
    const auto active_bus_wire = bus.child("Lines").child("Line");
    bus.set("ActiveRoute", active_bus_wire);
    clock.move_to(nets, "Net", 1);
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
        && saved.child("Pages").child("Page").integer("PageHiddenId") == 0
        && sheet.integer("PageHiddenId") == 429496 && normal_sheet.integer("PageHiddenId") == 413
        && std::ranges::any_of(report.notices, [](const auto& note) {
            return note.rule == "normal-sheet-id" && note.severity == Severity::warning;
        }), "DCHXML reports the omitted normal sheet ID and retains the hierarchy ID and sheet links");
    check(reopened.root().number("Scale") == 100. && saved.integer("ActiveSheet") == 0
        && saved.text("ProjectDir") == u"Project & Assembly" && !saved.child("Settings").boolean("GridSnap")
        && saved.child("Settings").boolean("UnitsINCH") && saved.child("Settings").number("PartFontSize") == 2.5
        && design.integer("ActiveSheet") == 1 && design.child("Settings").boolean("UnitsMM"),
        "export context affects the destination without editing the source");
    const auto saved_clock = saved.child("Nets").child("Net", 1);
    const auto first_bus = saved.child("Buses").child("Bus");
    const auto saved_drawing = saved.child("Shapes").child("Shape");
    check(saved_clock.number("Width") == -1. && saved_clock.number("Clearance") == -1.
        && clock.number("Width") == .75 && clock.number("Clearance") == .5
        && clock.target("ActiveRoute") == active_wire && bus.target("ActiveRoute") == active_bus_wire
        && !saved_clock.target("ActiveRoute") && !first_bus.target("ActiveRoute"),
        "DCHXML restores inherited routing preferences and clears UI selections only in the destination");
    check(std::ranges::count_if(report.notices, [](const auto& notice) {
        return notice.rule == "net-route-preferences" && notice.severity == Severity::warning;
    }) == 1 && std::ranges::count_if(report.notices, [](const auto& notice) {
        return notice.rule == "active-route-selection" && notice.severity == Severity::info;
    }) == 2, "routing diagnostics distinguish authored overrides from UI selections");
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

    options.version = 46;
    const auto older = read(schematic::write_dchxml(source, options)).root().child("Schematic");
    check(older.child("Settings").number("PartFontSize") == 2.
        && !older.child("Shapes").child("Shape", 2).boolean("PictureFlipped")
        && older.child("Nets").child("Net", 1).integer("HiddenId") == 1,
        "older XML selects compatibility font size, picture and net fields");
    for (const auto name : {"fractional-font-size", "picture-flipped", "net-hidden-id"})
        check(std::ranges::any_of(report.notices, [&](const auto& note) { return note.rule == name; }),
            "older XML projections report omitted facts");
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
    constexpr std::int64_t fill_color = 0xaa33bb;
    obround.set("BrushColor", fill_color);
    for (const auto version : schematic::xml_write_versions()) {
        ConversionReport report;
        schematic::XmlOutputContext options;
        options.version = version;
        options.diagnostics.report = &report;
        const auto saved = read(schematic::write_dchxml(design, options));
        const auto reopened = saved.root().child("Schematic").child("Shapes").child("Shape");
        check(reopened.integer("Color") == 0x223344 && reopened.integer("BrushColor") == 0
            && obround.integer("BrushColor") == fill_color, "XML projects the single color without editing the source");
        check(std::ranges::count_if(report.notices, [](const auto& notice) {
            return notice.rule == "sheet-drawing-fill-color";
        }) == 1 && std::ranges::any_of(report.notices, [&](const auto& notice) {
            return notice.rule == "sheet-drawing-fill-color" && notice.severity == Severity::warning
                && notice.paths == std::vector{obround.path()};
        }), "only the filled sheet drawing with an independent color receives the warning");
    }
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
        check_embedded_symbol_library();
        check_dch_unavailable_pad_output();
        check_dch_library_omissions();
        check_embedded_library_output();
        check_cached_slot_path_omissions();
        check_inactive_pad_geometry();
        check_grouped_placement_reuses_cached_symbol();
        check_placement_datasheet_stability();
        check_placed_symbols();
        check_schematic_xml_output();
        check_sheet_fill_color();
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
