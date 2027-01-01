#include <diptrace/pcb.hpp>

#include <diptrace/formats.hpp>
#include <diptrace/geometry.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>

namespace {
using namespace diptrace;

constexpr std::u16string_view foundation = uR"asc(
(Source "DipTrace-PCBN" 53)
(Units "mil")
(Scale 203.75%)
(Xpos 4.25)
(Ypos -3)
(Board
  (Xmin -999)
  (Enabled "Y")
  (Points (pt 0 -9 "N") (pt 31 -5 "Y"))
  (Layers
    (Name 003 (Number 17) (Color 120) (HoleRing 0.14) (HoleSize 1.5) (Enabled "Y") (Locked "Y"))
    (Name "Quoted!Layer" (Number 19) (Type 1) (NetNumber 17))
    (Name (Number 18)))
  (NonSignals (NonSignal "Notes" 81 0 2))
  (LayerPanel_NonSignal (pt "N"))
  (Groups (Group 8 1 2 "Y" "N" "Y"))
  (Hierarchy_Sheets (HSheet "Power" 8 (pt 90 "Supply")))
  (ViaStyles (ViaStyle "Blind" "N" 1.8 0.9 1 9) (ViaStyle "Through" "Y" 2 1 -7 -5))
  (LayerStack "Control stack" 2 (pt -1 "Core" 2 "Y" 1.72 4.3 0) (pt 1 "Foil" 1 "N" 0.21 0 0.7))
  (NetClasses
    (NetClass "Default" (AllLayers "Y") (RouteParity "Y") (ParityValue 9)
      (LayProperties
        (LayProperty (Width 0.4) (MinWidth 3) (MaxWidth 0.23)
          (ClearDetails (pt -1 -1 0.12 -1 -1) (pt 77 -1 -1 -1 -1) (pt -1 -1 0.23 -1 -1) (pt -1 -1 -1 -1 -1)))
        (LayProperty (Width 9.8)))
      (ViaStyle (pt 0))
      (RouteLayers (pt "Y") (pt "N") (pt "Y")))
    (NetClass "Sense" (AllLayers "Y") (LayProperties (LayProperty (Width 0.9)))))
  (ClassToClass "Y")
  (CTC_Cells 2
    (Cell 0 0 "Y" (pt -1))
    (Cell 0 1 "Y" (pt 2.6))
    (Cell 1 0 "N" (pt -1) (pt 0) (pt 0.45))
    (Cell 1 1 "Y" (pt 0.3)))
  (Components)
  (Nets (Net "Sense" (Number 17) (NetClass 1) (HideConnections "Y") (Component) (Lines))
    (Net "Clock" (Number 7) (NetClass 0) (Component) (Lines))))
)asc";

void require(bool result, const char* message) {
    if (!result) throw std::runtime_error(message);
}

std::u16string change(std::u16string_view from, std::u16string_view to) {
    auto input = std::u16string(foundation);
    input.replace(input.find(from), from.size(), to);
    return input;
}

void board_resources() {
    const auto design = pcb::read_asc(foundation);
    const auto root = design.root(), board = root.child("Board"), layers = board.child("Layers");
    const auto first = layers.child("Layer"), plane = layers.child("Layer", 1), last = layers.child("Layer", 2);
    const auto custom = board.child("NonSignals").child("NonSignal"), styles = board.child("ViaStyles");
    const auto item = board.child("LayerStackItems").child("LayerStackItem", 1);
    const auto classes = board.child("NetClasses");
    const auto original_default = classes.child("NetClass"), sense_class = classes.child("NetClass", 1);
    const auto properties = original_default.child("LayProperties"), property = properties.child("LayProperty");
    const auto nets = board.child("Nets");
    auto sense = nets.child("Net");
    require(root.text("Units") == u"mil" && root.number("Scale") == 203.75 && root.number("Ypos") == -3.
        && board.child("Points").child("pt", 1).number("X") == 31., "viewport and board coordinates use the correct units");
    require(first.text("Name") == u"003" && first.number("HoleRing") == .75 && plane.text("Name") == u"\"Quoted Layer\""
        && last.text("Name").empty() && custom.text("Name") == u"Notes" && !custom.boolean("Visible"),
        "copper tokens retain their spelling and the last ring declaration wins");
    require(!styles.child("ViaStyle").boolean("Through") && styles.child("ViaStyle").target("SpanFrom") == plane
        && styles.child("ViaStyle").target("SpanTo") == last && styles.child("ViaStyle", 1).boolean("Through")
        && item.target("Layer") == plane && item.child("Material").integer("Type") == 1,
        "stack materials and spans select current copper layers");
    require(board.child("HierarchySheets").child("HSheet").child("UpdateIds").child("UId").integer("Id") == 90
        && board.child("Groups").child("Group").number("Y") == 2., "hierarchy keys and group positions are retained");
    require(board.target("DefaultClass") == original_default && properties.child_count("LayProperty") == 1
        && property.number("MinWidth") == .23 && property.number("MaxWidth") == 3.
        && property.child("ClearanceDetails").number("TraceToPad") == .12
        && original_default.child("AllowedVias").child("ViaStyle").target("Via") == styles.child("ViaStyle")
        && original_default.child("RouteLayers").child("Item", 1).target("Layer") == plane
        && original_default.boolean("RoutePriority"), "rule dimensions, parity aliases and per-layer records resolve");
    const auto cell = board.child("ClassClearances").child("Cell", 1), values = cell.child("LayerClearances");
    require(cell.target("Class1") == sense_class && cell.target("Class2") == original_default
        && std::holds_alternative<Null>(values.child("LayerClearance").get("Clearance"))
        && values.child("LayerClearance", 1).number("Clearance") == 0. && plane.target("Net") == sense
        && sense.target("Class") == sense_class && sense.boolean("HideRatlines"),
        "lower matrix triangle retains inherited values and zero while a sparse plane net key resolves");

    auto edit = board;
    edit.set("DefaultClass", sense_class);
    sense.move_to(nets, "Net", 1);
    sense.set("Name", u"Sensor");
    ConversionReport report;
    const auto output = pcb::write_asc(design, {.diagnostics = Diagnostics{&report}});
    require(output.find(u"(Name 003") != std::u16string::npos && output.find(u"(CTC_Cells 2") != std::u16string::npos,
        "output regenerates the ASC layer spelling and the symmetric matrix");
    const auto first_layer = std::u16string_view(output).substr(output.find(u"(Name 003"));
    const auto saved_layer = first_layer.substr(0, first_layer.find(u"\n    )"));
    require(saved_layer.find(u"(Enabled \"Y\")") < saved_layer.find(u"(Number ")
        && saved_layer.find(u"(NetNumber ") < saved_layer.find(u"(HoleSize ")
        && saved_layer.find(u"(HoleRing ") < saved_layer.find(u"(Locked \"Y\")")
        && saved_layer.find(u"(Locked \"Y\")") != saved_layer.npos,
        "PCB ASC writes copper-layer fields in editor order");
    const auto default_class = std::u16string_view(output).substr(output.find(u"(NetClass \"Default\""));
    const auto saved_rule = default_class.substr(0, default_class.find(u"\n    )"));
    require(saved_rule.find(u"(Width 0.4)") < saved_rule.find(u"(MinWidth 3)")
        && saved_rule.find(u"(MinWidth 3)") < saved_rule.find(u"(MaxWidth 0.23)")
        && saved_rule.find(u"(MaxWidth 0.23)") < saved_rule.find(u"(ClearDetails")
        && saved_rule.find(u"(ClearDetails") < saved_rule.find(u"(ViaStyle")
        && saved_rule.find(u"(ViaStyle") < saved_rule.find(u"(RouteParity \"Y\")")
        && saved_rule.find(u"(RouteParity \"Y\")") < saved_rule.find(u"(ParityValue 9)")
        && saved_rule.find(u"(ParityValue 9)") < saved_rule.find(u"(RouteLayers")
        && saved_rule.find(u"(RouteLayers") != saved_rule.npos,
        "PCB ASC writes class and layer fields in editor order while retaining the historical width spellings");
    std::size_t next_section = 0;
    for (const auto tag : {u"\n  (Points", u"\n  (Layers", u"\n  (NonSignals", u"\n  (LayerPanel_NonSignal",
            u"\n  (Hierarchy_Sheets", u"\n  (ViaStyles", u"\n  (NetClasses", u"\n  (ClassToClass", u"\n  (CTC_Cells",
            u"\n  (LayerStack", u"\n  (Components", u"\n  (Connections", u"\n  (Nets", u"\n  (Groups", u"\n  (CopperPours"}) {
        const auto position = output.find(tag, next_section);
        require(position != output.npos, "PCB ASC writes board sections in editor order");
        next_section = position + 1;
    }
    const auto connections = output.find(u"\n  (Connections\n  )"), net_section = output.find(u"\n  (Nets\n");
    require(net_section != std::u16string::npos && connections < net_section,
        "PCB Layout needs the Connections section before Nets, even without ratlines");
    require(pcb::write_asc(pcb::new_document()).find(u"\n  (CTC_Cells 0\n  )") != std::u16string::npos,
        "PCB Layout needs the matrix section even when it is empty");
    const auto reopened = pcb::read_asc(output);
    const auto saved = reopened.root().child("Board"), saved_classes = saved.child("NetClasses");
    const auto saved_plane = saved.child("Layers").child("Layer", 1);
    const auto saved_net = saved.child("Nets").child("Net", 1);
    require(saved_plane.target("Net") == saved_net && saved_net.text("Name") == u"Sensor"
        && saved_net.target("Class") == saved.target("DefaultClass") && saved_classes.child("NetClass").text("Name") == u"Sense",
        "net edits and class reordering retain the intended identities");
    require(std::ranges::any_of(report.notices, [](const auto& notice) { return notice.rule == "viewport-position"; })
        && std::ranges::any_of(report.notices, [](const auto& notice) { return notice.rule == "asc-token-sanitization"; })
        && root.number("Xpos") == 4.25 && plane.text("Name") == u"\"Quoted Layer\"",
        "destination projection reports constraints and preserves authored coordinates and names");
    require(pcb::write_asc(reopened) == output, "repeated PCB ASC output is stable");
}

void document_settings() {
    const auto source = change(u"(Xmin -999)", uR"asc(
    (PanelX 2) (PanelDY -7.2) (RailShow "Y") (RailLeft 8)
    (Panelize_Single "N") (Panelize_Type 1) (Panelize_TabWidth 6.4)
    (Panelize_HorzTabX (pt 3.7) (pt 6.3)) (Panelize_VertTabY (pt -3.8))
    (PageWidth 210) (Bottom 4)
    (ShowText 900) (RotateMarkings "N") (OriginX 3.4) (OriginY -4)
    (RefDes_Global_SilkShow 1)
    (Userfields_Global (Userfield (Name "Order Code") (Value "discarded") (SilkShow 1)))
    (AssemblyVariants (AssemblyVariant "Test") (AssemblyVariant "Production"))
    (LayerPanel_TopPaste "N")
    (Settings
      (GridSize 0.45) (GridSnap "Y") (ContrastEdit "Y") (ShowFiducials "Y")
      (DisplayTitles "Y") (DisplaySheet "N")
      (UnitsMM "Y") (Router 1) (TraceWidth 0.71) (TraceClearance 0.34)
      (Connectivity_Pours "N")
      (DRC_Name "Checks") (DRC_CheckPours "Y") (DRC_OnlineMode 2) (DRC_AllLayers "Y")
      (DRC_LayClearances (DRC_LayClearance (DRC_SameSmdToPad 0.22)
        (pt 1 2 3 4 5 6 7) (pt -1 8 9 10 11 12 13) (pt -1 -1 14 15 16 17 18)
        (pt -1 -1 -1 19 20 21 22) (pt -1 -1 -1 -1 23 24 25) (pt -1 -1 -1 -1 -1 26 27)))
      (DRC_LaySizes (DRC_LaySize 0.2 0.3 0.4 0.5 0.6 0.7) (DRC_LaySize 1 2 3 4 5 6)))
    )asc");
    ConversionReport report;
    const auto design = pcb::read_asc(source, {.diagnostics = Diagnostics{&report}});
    const auto board = design.root().child("Board"), display = board.child("Settings"), sheet = board.child("SheetSettings");
    auto panel = board.child("Panel"), routing = display.child("Routing");
    const auto drc = board.child("DRC"), sizes = drc.child("LaySizes"), clearances = drc.child("LayClearances").child("LayClearance");
    auto marking = board.child("Userfields_Global").child("UserField");
    require(design.root().text("Units") == u"mil" && display.boolean("EditInactiveLayer") && display.boolean("ShowCompFiducials")
        && !display.child("LayerPanel").boolean("TopPaste") && !board.child("ConnectivityCheck").boolean("CopperPours")
        && sheet.boolean("DisplayTitles") && !sheet.boolean("DisplaySheet") && sheet.number("BottomMargin") == 4.,
        "sheet, display, and connectivity choices attach to their model owners");
    require(panel.integer("Type") == 1 && board.number("PanelDY") == -7.2 && board.number("OriginY") == -4.
        && panel.child("HorzTabsX").child("Item", 1).number("Position") == 6.3
        && panel.child("VertTabsY").child("Item").number("Position") == -3.8,
        "panel and origin coordinates retain their sign and shared units");
    require(drc.boolean("CheckCopperPours") && drc.integer("RealTimeMode") == 2 && sizes.child_count("LaySize") == 1
        && sizes.child("LaySize").number("MaxNonPlatedHole") == .7
        && clearances.child("ClearanceDetails").number("DrillToBoard") == 27.,
        "design-rule aliases, uniform rows and detail columns use current meanings");
    require(routing.number("TraceWidth") == .4 && routing.number("TraceClearance") == .34
        && board.child("AssemblyVariants").child("AssemblyVariant", 1).text("Name") == u"Production"
        && marking.text("Value") == u"ordercode", "routing copies and the old name key resolve to current fields");
    require(report.notices.size() == 1 && report.notices.front().severity == Severity::info,
        "discarded redundant display values produce an informational notice");

    marking.set("Name", u"Part Number");
    routing.set("TraceWidth", .8);
    panel.set("LeftGap", 1.4);
    auto outline = board;
    outline.set("ShieldGroup", std::int64_t{23});
    report.notices.clear();
    const auto saved = pcb::write_asc(design, {.diagnostics = Diagnostics{&report}});
    const auto settings_start = saved.find(u"\n  (Settings\n");
    require(settings_start != saved.npos, "PCB ASC writes the Settings record");
    const auto settings_text = std::u16string_view(saved).substr(settings_start);
    const auto settings_fields = settings_text.substr(0, settings_text.find(u"\n  )"));
    std::size_t next = 0;
    for (const auto tag : {u"(GridSize ", u"(GridSnap ", u"(DisplayTitles ", u"(ContrastEdit ", u"(UnitsMM ",
            u"(Router ", u"(TraceWidth ", u"(DRC_Name ", u"(DRC_LayClearances", u"(DRC_LaySizes",
            u"(Connectivity_Pours ", u"(DRC_OnlineMode ", u"(ShowFiducials "}) {
        const auto position = settings_fields.find(tag, next);
        require(position != settings_fields.npos, "PCB ASC writes settings in editor order across record owners");
        next = position + 1;
    }
    const auto reopened = pcb::read_asc(saved);
    const auto restored = reopened.root().child("Board");
    require(restored.child("Settings").child("Routing").number("TraceWidth") == .8
        && restored.child("Userfields_Global").child("UserField").text("Value") == u"partnumber"
        && !restored.child("Panel").has("LeftGap") && panel.number("LeftGap") == 1.4
        && std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "panel-gaps" && notice.severity == Severity::warning;
        }), "edits regenerate derived fields and apply documented panel limitations only on export");
    require(outline.integer("ShieldGroup") == 23 && !restored.has("ShieldGroup")
        && std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "board-shieldgroup" && notice.severity == Severity::warning;
        }), "ASC reports the independent outline shield selection without editing its source");
    require(pcb::write_asc(reopened) == saved, "panel, display and rule output is stable");
}

void differential_class_routing_fallback() {
    auto input = change(u"(NetClass \"Sense\" (AllLayers \"Y\") (LayProperties (LayProperty (Width 0.9))))",
        u"(NetClass \"Sense\" (Type 1) (AllLayers \"Y\") (LayProperties (LayProperty "
        u"(Width -0.9999) (Clearance 0) (DifClearance 0.25))))");
    input.replace(input.find(u"(Width 0.4)"), std::u16string_view(u"(Width 0.4)").size(), u"(Width 0.62)");
    input.insert(input.find(u"(Xmin -999)"), u"(Settings (TraceWidth 0.4) (TraceClearance 0.34))\n  ");
    const auto verify = [](const Document& design) {
        const auto board = design.root().child("Board");
        const auto pair = board.child("NetClasses").child("NetClass", 1);
        const auto rule = pair.child("LayProperties").child("LayProperty");
        require(board.child("Settings").child("Routing").number("TraceWidth") == .62
            && rule.number("Width") == .4 && rule.number("Clearance") == .34 && rule.number("DifClearance") == .25,
            "nonpositive differential rules use the stored routing fallback and positive rules survive");
        require(board.child("Nets").child("Net").target("Class") == pair, "class normalization retains net assignments");
    };
    const auto design = pcb::read_asc(input);
    verify(design);
    verify(pcb::read_asc(pcb::write_asc(design)));
}

void conventions_and_errors() {
    const auto current = pcb::asc_default_write_version();
    require(std::ranges::binary_search(pcb::asc_read_versions(), current)
        && std::ranges::binary_search(pcb::asc_write_versions(), current), "public PCB ASC version queries include the output default");
    for (const auto& invalid : {change(u"53)", u"53.0)"),
             change(u"(Cell 1 1", u"(Cell 0 1"),
             change(u"(NetNumber 17)", u"(NetNumber 29)"),
             change(u"(Components)", u"(Components (Component \"Unmapped\"))"),
             change(u"(Net \"Sense\"", u"(Net \"Sense\" (Name \"Duplicate\")"),
             change(u"(ViaStyle (pt 0))", u"(ViaStyle (pt 999))")}) {
        ConversionReport report;
        try {
            (void)pcb::read_asc(invalid, {.diagnostics = Diagnostics{&report}});
            throw std::runtime_error("invalid PCB ASC reached the editable model");
        } catch (const asc::Error&) {
            require(report.notices.size() == 1 && report.notices.front().rule == "import-failed",
                "parse errors are reported once");
        }
    }
    try {
        (void)pcb::read_asc(change(u"53)", u"54)"));
        throw std::runtime_error("unsupported revision accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.family == "pcb" && error.format == "asc" && error.reason == "version", "revision error keeps the file identity");
    }
    const auto design = pcb::read_asc(foundation);
    try {
        (void)pcb::write_asc(design, {.version = 54});
        throw std::runtime_error("unsupported PCB ASC output revision accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.family == "pcb" && error.format == "asc" && error.reason == "version", "output revision error keeps the file identity");
    }
}

void placed_components() {
    auto source = change(u"(Components)", uR"asc(
  (AssemblyVariants (AssemblyVariant "Prototype"))
  (Connections (Connection "Y" 23 -5 25 -5 227 227 1 97 "Y")
    (Connection "Y" 23 -5 26 -4 227 228 1 97 "N"))
  (Components
    (Component "Filter" 003
      (Number 227) (Enabled "Y") (Group 8) (ConnectedLayer 0) (Pattern "Filter body")
      (X 24) (Y -5) (Angle 0) (HiddenId 309) (Hidden_Path 2 (pt 90) (pt 309))
      (AssemblyExclude 1 (pt 0))
      (UserFields (UserField "Selection" "Lab" 0 (SilkShow 1)))
      (PadPoints (Type -1 -2) (Type 1 2))
      (Pads
        (Pad 0 "" "" 0 0 (Number -1))
        (Pad 1 "1" "input" -1 0 (Number 1) (PadWidth 0.8) (PadHeight 0.6) (NetNumber 17)
          (PadPoints) (HideLayer (pt 1)) (CustomSpokes (CustomSpoke (Layer 2) (Type 1) (Spoke 4) (Width 0.2)))
          (Teardrop_Trace 1) (PadTerminals (PadTerminal (Type 1) (X 0.3) (ShapePoints (pt 0.1 0.2)))))
        (Pad 2 "2" "output" 1 0 (Number 97) (PadWidth 0.8) (PadHeight 0.6) (NetNumber 7)
          (PadShape 3) (PadPoints (pt -0.3 -0.2) (pt 0.3 0.1) (pt 0.1 0.2)))
        (Pad 3 "" "" 0 0 (Number -1)))
      (Holes (Hole "N" "N" 0 0 0 0 -1) (Hole "Y" "N" 0 0 1.1 0.8 -1) (Hole "N" "N" 0 0 0 0 -1))
      (Shapes
        (Shape 2 "N" 1 0 0 0 0 0 0 "" "" "Y" 2 1 0.1 0 0.8123 0)
        (TextHorz 0) (TextVert 0) (TextAlign 0) (LineSpacing 1.2) (AllLayers "N") (Group -1)
        (Width 0.9124) (Points (pt -1 0) (pt 1 0)) (TextLines))
      (Dimensions
        (Dimension (Enabled "Y") (Locked "N") (Type 2)
          (Connected1 3) (Object1 1) (SubObject1 0) (Point1 0)
          (Connected2 2) (Object2 0) (SubObject2 1) (Point2 0)
          (Layer 13) (X1 -1) (Y1 0) (X2 0) (Y2 0) (XD -1) (YD 2)
          (ArrowSize 2) (Units 0) (VectorFont "Y") (FontName "Arial") (FontSize 2)
          (FontScale 1) (FontWidth -2) (ShowUnits "N") (Angle 0) (ExternalRadius 0)
          (PointerMode 0) (PointerText "") (Group -1)))
      (InternalConnection_Records (pt 1 97))
      (InternalConnections (IntCon (ConnectAll "Y") (PadNum (pt 1) (pt 97)) (Line (pt 1 97))))
      (Model3D (ModelType 0) (Model3DFile "body.step") (pt 0 0 1 0.2 -0.3 0.4 1 1 1 "N" "N" 0)))
    (Component "Removed" D4 (Enabled "N")))
  (DesignErrors
    (DesignError (ObjectType1 21) (Object1 17) (SubObject1 0) (Point1 90)
      (ObjectType2 21) (Object2 17) (SubObject2 90)))
    )asc");
    const std::u16string selector = u"(Net \"Sense\" (Number 17) (NetClass 1) (HideConnections \"Y\") (Component)";
    source.replace(source.find(selector), selector.size(),
        u"(Net \"Sense\" (Number 17) (NetClass 1) (HideConnections \"Y\") (Component (pt 227 1))");
    const std::u16string member = u"(Component (pt 227 1)) (Lines)";
    source.replace(source.find(member), member.size(), uR"asc(
      (Component (pt 227 1))
      (Teardrops (Teardrop (DrawX 1) (DrawY 2) (Layer 1)
        (Points (Point 2 2) (Point 2.5 2) (Point 2.5 2.4))))
      (Lines
        (Line (OldNumber 93) (Group 8)
          (ConnectMode1 0) (Connect1 227) (ConnectL1 1) (ConnectP1 -1)
          (ConnectMode2 -1) (Connect2 -1) (ConnectP2 -1) (ConnectL2 -1)
          (Points
            (pt 23 -5 0 0 0.4 9 8 0 "Y" "N" 1 42 2 7 "N" 18 3.2 -100000 3 "N" 0 0)
            (pt 25 -5 1 1 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0))
          (Teardrops_Connected (pt 0)))
        (Line (OldNumber 12)
          (ConnectMode1 1) (Connect1 17) (ConnectL1 8) (ConnectP1 0)
          (ConnectMode2 1) (Connect2 17) (ConnectP2 93) (ConnectL2 1)
          (Points
            (pt 27 -6 1 0 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0)
            (pt 25 -5 1 0 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0)))
        (Line (OldNumber 8)
          (ConnectMode1 -1) (Connect1 -1) (ConnectL1 -1) (ConnectP1 -1)
          (ConnectMode2 -1) (Connect2 -1) (ConnectP2 -1) (ConnectL2 -1)
          (Points (pt 27 -6 1 0 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0)))
        (Line (OldNumber 54)
          (ConnectMode1 -1) (Connect1 -1) (ConnectL1 -1) (ConnectP1 -1)
          (ConnectMode2 -1) (Connect2 -1) (ConnectP2 -1) (ConnectL2 -1)
          (Points
            (pt 37 2 1 0 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0)
            (pt 37.001 2 1 0 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0)))
        (Line (OldNumber 55)
          (ConnectMode1 -1) (Connect1 -1) (ConnectL1 -1) (ConnectP1 -1)
          (ConnectMode2 -1) (Connect2 -1) (ConnectP2 -1) (ConnectL2 -1)
          (Points
            (pt 37 3 1 0 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0)
            (pt 37.0009 3 1 0 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0))))
    )asc");
    const auto design = pcb::read_asc(source);
    const auto board = design.root().child("Board"), nets = board.child("Nets");
    const auto components = board.child("Components"), part = components.child("Component"), pattern = part.child("Pattern");
    const auto input = pattern.child("Pads").child("Pad"), output = pattern.child("Pads").child("Pad", 1);
    require(pattern.child("Shapes").child("Shape").number("Width") == .8123,
        "placed ASC drawing width comes from the header when a different named width is present");
    require(components.child_count() == 1 && part.text("RefDes") == u"003" && part.target("Group") == board.child("Groups").child("Group")
        && part.child("HierarchyPath").child("Item").integer("Id") == 90
        && part.child("AssemblyExclude").child("Item").target("Variant") == board.child("AssemblyVariants").child("AssemblyVariant"),
        "saved placement keys resolve to current group, hierarchy and variant identities");
    require(input.get("Net") == Value{nets.child("Net")} && output.get("Net") == Value{nets.child("Net", 1)}
        && output.target("DirectNet") == nets.child("Net", 1) && !input.target("DirectNet")
        && input.child("CustomSpokes").child("CustomSpoke").target("Layer") == board.child("Layers").child("Layer", 2),
        "sparse pad keys bind member and direct net relations");
    require(input.child_count("PadPoints_New") == 0 && output.child("PadPoints_New").child_count("pt") == 3
        && output.child("PadPoints_New").child("pt", 1).number("Y") == .1,
        "empty placed pad outlines are absent and populated outlines retain their vertices");
    require(input.child("PadTerminal").child("ShapePoints").child("pt").number("Y") == .2
        && pattern.child("Shapes").child("Shape").child("Points_New").child_count() == 2
        && pattern.child("Holes").child_count() == 1 && pattern.child("Model3D").child("Offset").number("Z") == .4,
        "placed physical extensions populate the shared model");
    const auto dimension = pattern.child("Dimensions").child("Dimension");
    require(dimension.target("Attachment1") == input.child("PadTerminal")
        && dimension.target("Attachment2") == pattern.child("Holes").child("Hole")
        && dimension.number("YD") == 2., "local dimension resolves one-based physical selectors");
    require(dimension.has("FontMono") && !dimension.boolean("FontMono"),
        "placed ASC dimensions without FontMono read as proportional");
    auto explicit_font = source;
    const auto placement_dimension = explicit_font.find(u"(Dimension (Enabled \"Y\") (Locked \"N\") (Type 2)");
    require(placement_dimension != std::u16string::npos, "fixture contains a placed dimension");
    explicit_font.insert(placement_dimension + std::u16string_view(u"(Dimension ").size(), u"(FontMono \"Y\") ");
    const auto with_font_design = pcb::read_asc(explicit_font);
    const auto with_font = with_font_design.root().child("Board").child("Components").child("Component")
        .child("Pattern").child("Dimensions").child("Dimension");
    require(with_font.boolean("FontMono"), "an explicit placed dimension font choice is retained");
    const auto net = nets.child("Net"), trace_list = net.child("Traces"), first_trace = trace_list.child("Trace");
    auto branch = trace_list.child("Trace", 1);
    const auto first_point = first_trace.child("Points").child("Point");
    const auto second_point = first_trace.child("Points").child("Point", 1);
    require(trace_list.child_count() == 3 && first_trace.target("Target1") == input
        && !branch.target("Target1") && branch.target("Target2") == second_point
        && first_point.target("Via") == board.child("ViaStyles").child("ViaStyle", 1)
        && first_point.number("PhaseFwd") == 3.2 && !first_point.has("PhaseBack"),
        "saved trace, layer and via keys bind while unusable routes detach");
    require(trace_list.child("Trace", 2).child("Points").child("Point", 1).number("X") == 37.001,
        "the exact ten-grid-tick route survives while the unused shorter stub is removed");
    require(first_trace.child("ConnectedTeardrops").child("Item").target("Teardrop") == net.child("Teardrops").child("Teardrop"),
        "supplied teardrop is linked by identity");
    const auto ratlines = board.child("Ratlines");
    require(ratlines.child_count() == 1 && ratlines.child("Ratline").target("Pad2") == output,
        "ratlines keep live pad targets and discard guides with absent pads");
    branch.move_to(trace_list, "Trace", 0);
    auto reordered = output;
    reordered.move_to(pattern.child("Pads"), "Pad", 0);
    auto renamed = part; renamed.set("RefDes", u"F10");
    const auto saved = pcb::write_asc(design);
    require(saved.find(u"(Width 0.8123)") == std::u16string::npos && saved.find(u"0.9124") == std::u16string::npos,
        "placed ASC drawing output uses one width in the header");
    const auto drawing_start = saved.find(u"(Shape 2");
    const auto text_lines = saved.find(u"(TextLines", drawing_start);
    const auto points = saved.find(u"(Points", drawing_start);
    require(drawing_start < text_lines && text_lines < points && points < saved.find(u"(Shape ", drawing_start + 1),
        "placed ASC writes the text declaration before the drawing coordinates");
    const auto reopened = pcb::read_asc(saved);
    const auto loaded = reopened.root().child("Board");
    const auto placement = loaded.child("Components").child("Component");
    const auto pads = placement.child("Pattern").child("Pads");
    const auto restored_dimension = placement.child("Pattern").child("Dimensions").child("Dimension");
    require(placement.text("RefDes") == u"F10" && pads.child("Pad").text("Name") == u"output"
        && loaded.child("Nets").child("Net").child("Pads").child("Item").target("Pad") == pads.child("Pad", 1)
        && placement.child("IntConRecords").child("Item").target("Pad1") == pads.child("Pad", 1)
        && placement.child("InternalConnections").child("IntCon").boolean("ConnectAll"),
        "reference and order edits survive regenerated ASC keys");
    require(restored_dimension.target("Attachment1") == pads.child("Pad", 1).child("PadTerminal")
        && restored_dimension.integer("Object1") == 2
        && restored_dimension.target("Attachment2") == placement.child("Pattern").child("Holes").child("Hole"),
        "placed dimension follows the terminal identity when pad order changes");
    require(restored_dimension.has("FontMono") && !restored_dimension.boolean("FontMono"),
        "placed dimension spacing remains proportional across ASC saves");
    const auto saved_traces = loaded.child("Nets").child("Net").child("Traces");
    const auto saved_branch = saved_traces.child("Trace"), saved_first = saved_traces.child("Trace", 1);
    require(saved_branch.target("Target2") == saved_first.child("Points").child("Point", 1)
        && saved_first.target("Target1") == pads.child("Pad", 1)
        && saved_first.child("ConnectedTeardrops").child("Item").integer("Index") == 0,
        "reordering regenerates ASC endpoint and polygon selectors");
    const auto guide = loaded.child("Ratlines").child("Ratline");
    const auto check = loaded.child("DesignErrors").child("DesignError");
    require(check.target("Target1") == loaded.child("Nets").child("Net").child("Teardrops").child("Teardrop")
        && check.integer("Point1") == -1 && std::holds_alternative<Null>(check.get("Target2")),
        "supplied teardrop checks bind live polygons and detach unavailable selections in a known scope");
    require(guide.target("Pad2") == pads.child("Pad") && guide.boolean("Hidden") && guide.number("Y1") == -5.,
        "ratline order change preserves targets and supplied coordinates");
    require(pcb::write_asc(reopened) == saved, "placed PCB ASC round trip is stable");
}

void differential_pairs() {
    auto source = change(u"(Components)", uR"asc(
    (Components
      (Component "Source" J1 (Number 31) (Pattern "A") (X 0) (Y 1)
        (Pads (Pad 0 "" "" 0 0 (Number -1))
              (Pad 1 "P" "" 0 0 (Number 1) (PadWidth 0.8) (PadHeight 0.8) (NetNumber 17))
              (Pad 2 "" "" 0 0 (Number -1))))
      (Component "Sink" J2 (Number 41) (Pattern "B") (X 0) (Y -1)
        (Pads (Pad 0 "" "" 0 0 (Number -1))
              (Pad 1 "N" "" 0 0 (Number 1) (PadWidth 0.8) (PadHeight 0.8) (NetNumber 7))
              (Pad 2 "" "" 0 0 (Number -1)))))
    (DifferentialPairs
      (DifferentialPair "Signal"
        (Enabled "Y") (Number 63) (NetClass 1) (PosNet 17) (NegNet 7) (PadPoints_Auto "N")
        (PadPoints 1 (pt 31 1 41 1))
        (Segments
          (Segment (PosLine 31) (NegLine 87) (StartSegment -1) (StartPoint 0)
            (CenterPoints
              (CenterPoint (X 0) (Y 0) (Layer 0) (ViaStyle -1) (Orientation 0) (Type 2)
                (PosLine_StartPoint 0) (PosLine_EndPoint 99) (NegLine_StartPoint 0)
                (PosPoints 0) (NegPoints 0))
              (CenterPoint (X 4) (Y 0) (Layer 0) (ViaStyle 0) (Type 0)
                (PosLine_StartPoint 1) (NegLine_StartPoint 1)
                (PosPoints 1 (pt 0 1 "N" 0 0 "N" 0 0 "N"))
                (NegPoints 1 (pt 0 -1 "N" 0 0 "Y" 1 0 "N"))))))
        (SeparateLines_Pos
          (Line_Pos (OldNumber 51) (NetLine_Link 31)
            (ConnectMode1 -1) (Connect1 -1) (ConnectL1 -1) (ConnectP1 -1)
            (ConnectMode2 1) (Connect2 17) (ConnectL2 39) (ConnectP2 1)
            (Points (Point 5 2 0 0 0.4 0 "N" 0 "N" -1 0 -1 -1 "N" "N" 0 0)
                    (Point 4 1 0 0 0.4 0 "N" 0 "N" -1 0 -1 -1 "N" "N" 0 0))))
        (SeparateLines_Neg)))
    (RemovedDifferentialPairs
      (RemovedDifferentialPair "Earlier" (Number 2) (Enabled "N") (NetClass 1) (PosNet 17) (NegNet 7)
        (PadPoints 1 (pt 31 1 41 1)) (Segments)))
    )asc");
    source.erase(source.find(u"  (Nets"));
    source += uR"asc(
    (DesignErrors (DesignError (Value 7.25) (ObjectType1 17) (Object1 0) (SubObject1 0) (Point1 1)))
    (Nets
      (Net "Sense" (Number 17) (NetClass 1) (Component (pt 31 1))
        (Lines (Line (OldNumber 31) (PairLine_Link 51)
          (ConnectMode1 0) (Connect1 31) (ConnectL1 1) (ConnectP1 -1)
          (ConnectMode2 5) (Connect2 0) (ConnectP2 1) (ConnectL2 0)
          (Points (pt 0 1 0 0 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" 0 0 0 1 "N" 0 0)
                  (pt 4 1 0 1 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" 1 0 0 0 "N" 0 0)))
          (Line (OldNumber 39)
            (ConnectMode1 -1) (Connect1 -1) (ConnectL1 -1) (ConnectP1 -1)
            (ConnectMode2 -1) (Connect2 -1) (ConnectP2 -1) (ConnectL2 -1)
            (Points (pt 4 1 0 0 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0)
                    (pt 4.0009 1 0 1 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0)))))
      (Net "Clock" (Number 7) (NetClass 1) (Component (pt 41 1))
        (Lines (Line (OldNumber 87)
          (ConnectMode1 0) (Connect1 41) (ConnectL1 1) (ConnectP1 -1)
          (ConnectMode2 -1) (Connect2 -1) (ConnectP2 -1) (ConnectL2 -1)
          (Points (pt 0 -1 0 0 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" 0 0 0 1 "N" 0 0)
                  (pt 4 -1 0 1 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" 1 0 0 0 "N" 0 0)))))))
    )asc";
    ConversionReport report;
    const auto document = pcb::read_asc(source, {.diagnostics = Diagnostics{&report}});
    const auto board = document.root().child("Board");
    const auto pair = board.child("DifferentialPairs").child("DifferentialPair");
    const auto archived = board.child("RemovedDifferentialPairs").child("RemovedDifferentialPair");
    const auto segment = pair.child("Segments").child("Segment"), centers = segment.child("CenterPoints");
    auto last = centers.child("CenterPoint", 1);
    const auto traces = board.child("Nets").child("Net").child("Traces"), trace = traces.child("Trace");
    const auto separate = pair.child("PosSeparateTraces").child("PosTrace");
    const auto point = last.child("PosPoints").child("PosPoint");
    require(segment.target("Start") == pair.child("PadPoints").child("PadPoint")
        && segment.target("PosTrace") == trace && archived.child("PadPoints").child_count() == 1,
        "active segment and archived pair retain pad and trace identities");
    require(trace.target("Target2") == point && trace.child("Points").child("Point", 1).target("PairTarget") == point
        && separate.target("NetTrace") == trace
        && separate.target("Target2") == traces.child("Trace", 1).child("Points").child("Point", 1),
        "ordinary and separate endpoints and point memberships bind in the appropriate dialect");
    require(centers.child("CenterPoint").integer("PosTrace_EndPoint") == 99
        && std::ranges::any_of(report.notices, [](const auto& notice) { return notice.rule == "unresolved-pair-range"; }),
        "unavailable range is retained with its owning trace");

    last.move_to(centers, "CenterPoint", 0);
    const auto output = pcb::write_asc(document);
    require(output.find(u"(PosPoints 0\n") != std::u16string::npos
        && output.find(u"(NegPoints 0\n") != std::u16string::npos,
        "empty differential side-point collections close on their own lines");
    const auto reopened = pcb::read_asc(output);
    const auto saved = reopened.root().child("Board");
    const auto saved_pair = saved.child("DifferentialPairs").child("DifferentialPair");
    const auto saved_points = saved_pair.child("Segments").child("Segment").child("CenterPoints");
    const auto saved_trace = saved.child("Nets").child("Net").child("Traces").child("Trace");
    const auto saved_check = saved.child("DesignErrors").child("DesignError");
    require(saved_trace.target("Target2") == saved_points.child("CenterPoint").child("PosPoints").child("PosPoint")
        && saved_points.child("CenterPoint", 1).integer("PosTrace_EndPoint") == 99
        && saved_pair.child("PosSeparateTraces").child("PosTrace").target("NetTrace") == saved_trace
        && saved_check.target("Target1") == saved_points.child("CenterPoint") && saved_check.number("Value") == 7.25,
        "changed center order regenerates both endpoint and membership keys");
    const auto repeated = pcb::write_asc(reopened);
    if (repeated != output) {
        const auto [first, second] = std::mismatch(output.begin(), output.end(), repeated.begin(), repeated.end());
        const auto line = [](std::u16string_view text, std::size_t at) {
            const auto start = text.rfind(u'\n', at);
            const auto end = text.find(u'\n', at);
            return unicode::to_utf8(text.substr(start + 1, end - start - 1));
        };
        throw std::runtime_error("differential ASC changed on the second save from " + line(output, first - output.begin())
            + " to " + line(repeated, second - repeated.begin()));
    }

    const std::u16string parameters = u"(PadPoints_Auto \"N\")\n        (PadPoints 1 (pt 31 1 41 1))";
    source.replace(source.find(parameters), parameters.size(), u"(PadPoints_Auto \"Y\") (PadPoints 0)");
    const auto automatic = pcb::read_asc(source);
    const auto rebuilt = automatic.root().child("Board").child("DifferentialPairs").child("DifferentialPair");
    require(rebuilt.child("PadPoints").child_count() == 1
        && rebuilt.child("Segments").child("Segment").target("Start") == rebuilt.child("PadPoints").child("PadPoint"),
        "automatic members inferred in the current model also bind segment endpoint selectors");

    constexpr std::u16string_view segment_end = u"(ConnectMode2 5) (Connect2 0) (ConnectP2 1) (ConnectL2 0)";
    source.replace(source.find(segment_end), segment_end.size(),
        u"(ConnectMode2 6) (Connect2 -1) (ConnectP2 0) (ConnectL2 0)");
    const auto separate_document = pcb::read_asc(source);
    const auto route_board = separate_document.root().child("Board");
    const auto route_pair = route_board.child("DifferentialPairs").child("DifferentialPair");
    const auto target = route_pair.child("PosSeparateTraces").child("PosTrace").child("Points").child("Point");
    require(route_board.child("Nets").child("Net").child("Traces").child("Trace").target("Target2") == target,
        "a separate trace endpoint selects its side's position even when the saved old number differs");

    auto incomplete = source;
    const auto separate_at = incomplete.find(u"(Line_Pos");
    constexpr std::u16string_view free_end = u"(ConnectMode1 -1) (Connect1 -1) (ConnectL1 -1) (ConnectP1 -1)";
    incomplete.replace(incomplete.find(free_end, separate_at), free_end.size(),
        u"(ConnectMode1 5) (Connect1 0) (ConnectL1 -1) (ConnectP1 -1)");
    try {
        (void)pcb::read_asc(incomplete);
        throw std::runtime_error("an incomplete separate endpoint with a noncoincident peer was accepted");
    } catch (const asc::Error&) {}
    constexpr std::u16string_view own_point = u"(Point 5 2", peer_point = u"(Point 4 1";
    incomplete.replace(incomplete.find(peer_point, separate_at), peer_point.size(), own_point);
    incomplete.replace(incomplete.find(own_point, separate_at), own_point.size(), peer_point);
    ConversionReport recovered_report;
    const auto recovered = pcb::read_asc(incomplete, {.diagnostics = Diagnostics{&recovered_report}});
    const auto check_anchor = [](const Document& design) {
        const auto board = design.root().child("Board");
        const auto trace = board.child("DifferentialPairs").child("DifferentialPair")
            .child("PosSeparateTraces").child("PosTrace");
        const auto point = trace.child("Points").child("Point");
        require(trace.target("Target1") == point && trace.target("NetTrace")->target("Target2") == point,
            "an incomplete segment endpoint uses the same vertex as its coincident ordinary peer");
    };
    check_anchor(recovered);
    require(std::ranges::any_of(recovered_report.notices, [](const auto& notice) {
        return notice.rule == "incomplete-differential-endpoint" && notice.severity == Severity::warning;
    }), "a recovered separate endpoint reports the unavailable segment point");
    const auto normalized = pcb::write_asc(recovered);
    ConversionReport normalized_report;
    check_anchor(pcb::read_asc(normalized, {.diagnostics = Diagnostics{&normalized_report}}));
    require(std::ranges::none_of(normalized_report.notices, [](const auto& notice) {
        return notice.rule == "incomplete-differential-endpoint";
    }), "the normalized ASC saves an explicit endpoint");
}

void board_drawings() {
    const auto source = change(u"(Components)", uR"asc(
      (PictureCount 2)
      (Shapes
        (Shape (OldNumber 42) (Enabled "Y") (Type 3) (Layer 1) (ShapeType 6)
          (NetNumber 17) (Group 8) (Orientation 2) (TextAngle 2.2) (RasterIndex 3)
          (Name "stale") (TextLines (TextLine "First") (TextLine "Second"))
          (Points (pt 33.4 -1)))
        (Shape (OldNumber 19) (Enabled "Y") (Type 15) (Layer 0) (ShapeType 7)
          (NetNumber 999) (Orientation 2) (Name "Legacy") (BitmapIndex 1)
          (Picture_Width 4) (Picture_Height 2) (Picture_Proportions "Y")
          (Vector_Width 4) (Vector_Height 2)
          (Vector_Polygons (Vector_Polygon (Points (pt 0 0) (pt 4 2) (pt 1 1))))
          (Points (pt 5 6)))
        (Shape (OldNumber 4) (Enabled "Y") (ShapeType 3) (Points (pt 4.0001 2) (pt 4 3)))
        (Shape (OldNumber 5) (Enabled "Y") (ShapeType 3) (Points (pt 4 2) (pt 4 3)))
        (Shape (OldNumber 42) (Enabled "N") (Points)))
      (Components))asc");
    ConversionReport imported;
    const auto design = pcb::read_asc(source, {.diagnostics = Diagnostics{&imported}});
    const auto board = design.root().child("Board"), drawings = board.child("Shapes");
    const auto text = drawings.child("Shape"), picture = drawings.child("Shape", 1);
    const auto layers = board.child("Layers"), nets = board.child("Nets");
    auto layer = layers.child("Layer", 1), net = nets.child("Net");
    require(drawings.child_count("Shape") == 3 && text.target("LayerTarget") == layer && text.target("Net") == net
        && text.target("Group") == board.child("Groups").child("Group") && text.number("TextAngle") == 2.2
        && text.child("TextLine").child("pt", 1).text("Text") == u"Second",
        "board drawings resolve keys and retain named text while degenerate and inactive rows drop");
    const auto polygon = picture.child("PictureVector").child("Polygons").child("Polygon");
    require(picture.target("LayerTarget") == board.child("NonSignals").child("NonSignal") && !picture.target("Net")
        && picture.integer("BitmapIndex") == 1 && picture.number("TextAngle") == 2.
        && picture.child("TextLine").child("pt").text("Text") == u"Legacy"
        && polygon.child("Points").child("Item", 1).number("X") == 4.,
        "legacy text, unresolved picture reference and vector geometry use current board records");
    require(std::ranges::any_of(imported.notices, [](const auto& item) { return item.rule == "picture-raster-cache"; })
        && std::ranges::any_of(imported.notices, [](const auto& item) { return item.rule == "unavailable-graphic-net"; }),
        "discarded cache indices and unresolved drawing nets have separate diagnostics");

    layer.move_to(layers, "Layer", 0);
    net.move_to(nets, "Net", 1);
    const auto output = pcb::write_asc(design, {.legacy_picture_files = {u"", u"art/logo.svg"}});
    auto key = output.find(u"\n    (Shape\n");
    const auto shape_end = output.find(u"\n    )", key);
    require(shape_end != output.npos, "board drawing has a written shape block");
    for (const auto field : {u"BitmapIndex ", u"Group ", u"Name ", u"Picture_File ", u"TextLines",
                             u"Vector_Width ", u"Points", u"NetNumber ", u"OldNumber "}) {
        key = output.find(std::u16string(u"\n      (") + field, key+1);
        require(key < shape_end, "board ASC drawing fields follow the canonical declaration order");
    }
    const auto reopened = pcb::read_asc(output);
    const auto saved = reopened.root().child("Board"), shapes = saved.child("Shapes");
    const auto saved_text = shapes.child("Shape"), saved_picture = shapes.child("Shape", 1);
    require(saved_text.target("LayerTarget") == saved.child("Layers").child("Layer")
        && saved_text.target("Net") == saved.child("Nets").child("Net", 1)
        && saved_picture.text("Picture_File") == u"art/logo.svg" && saved_picture.integer("BitmapIndex") == -1
        && picture.integer("BitmapIndex") == 1 && !picture.has("Picture_File"),
        "drawing identities follow reordering and explicit picture filenames project without editing the source");
    const auto box = shapes.child("Shape", 2).child("Points");
    require(box.child("pt").number("X") == 4. && box.child("pt").number("Y") == 2.
        && box.child("pt", 1).number("X") == 4.0001 && box.child("pt", 1).number("Y") == 3.
        && drawings.child("Shape", 2).child("Points").child("pt").number("X") == 4.0001,
        "board ASC emits box corners in order without changing the source");
    require(pcb::write_asc(reopened) == output, "board drawing ASC repeat output is stable");
}

void copper_pours() {
    const auto source = change(u"(Components)", uR"asc(
      (Settings (GridEnabled "Y"))
      (CopperPours
        (CopperPour (OldNumber 60) (Enabled "Y") (Layer 1) (Group 8) (NetNumber 17) (Poured "Y") (MinimumArea 2.5)
          (Points (pt 0 0) (pt 1 0)) (Lines (pt 0 0 1 0 18) (pt 0 1 1 1 -1))
          (SpokeLine (pt 0 0 0 1 0.25 3))
          (Polygons (Poly 18 (pt 0 0) (pt 0 1) (pt 1 0))) (Type 0) (Priority 1) (Regions_Counted "Y"))
        (CopperPour (OldNumber 2) (Enabled "Y") (Layer 0) (Poured "Y") (MinimumArea 0)
          (Points) (Lines (pt 0 0 0 1 9)) (Regions_Counted "N"))
        (CopperPour (OldNumber 3) (Enabled "Y") (Layer 0) (Poured "Y") (MinimumArea 0)
          (Points) (Polygons) (Regions_Counted "Y"))
        (CopperPour (OldNumber 4) (Enabled "Y") (Layer 0) (Poured "Y") (MinimumArea 0)
          (Points) (Regions_Counted "N")))
      (Components))asc");
    const auto design = pcb::read_asc(source);
    const auto board = design.root().child("Board"), pours = board.child("CopperPours");
    const auto first = pours.child("CopperPour"), fill = first.child("Fill");
    const auto lines = fill.child("Lines"), polygon = fill.child("Polygons").child("Poly");
    const auto group = fill.child("Regions").child("Region", 1);
    const auto layers = board.child("Layers"), nets = board.child("Nets");
    auto layer = layers.child("Layer", 1), net = nets.child("Net");
    require(first.target("Layer") == layer && first.target("Net") == net
        && first.target("Group") == board.child("Groups").child("Group") && first.number("MinimumArea") == 6.25
        && lines.child("Line").target("Region") == group && !lines.child("Line", 1).target("Region")
        && polygon.target("Region") == group && fill.child("SpokeLine").child("Line").integer("RegionId") == 3,
        "fill primitives share current region identities alongside boundary settings and board references");
    const auto unclassified = pours.child("CopperPour", 1).child("Fill");
    require(!unclassified.child_count("Regions") && unclassified.child("Lines").child("Line").integer("RegionId") == -1
        && !pours.child("CopperPour", 2).child("Fill").child("Regions").child_count()
        && !pours.child("CopperPour", 3).child_count("Fill"),
        "unavailable classification, classified empty fill and unavailable fill remain distinct");

    auto edited = group;
    edited.set("Number", std::int64_t{29});
    layer.move_to(layers, "Layer", 0);
    net.move_to(nets, "Net", 1);
    const auto output = pcb::write_asc(design);
    const auto shapes_position = output.find(u"\n  (Shapes\n  )");
    const auto groups_position = output.find(u"(Groups");
    const auto pours_position = output.find(u"(CopperPours");
    require(pours_position != std::u16string::npos && output.find(u"(Nets") < shapes_position
        && shapes_position < groups_position && groups_position < pours_position,
        "PCB Layout reads copper pours after nets, board shapes and groups, including an empty Shapes block");
    const auto first_pour = output.find(u"(CopperPour\n", pours_position);
    require(first_pour != output.npos, "PCB ASC writes the first copper pour record");
    const auto next_pour = output.find(u"(CopperPour\n", first_pour + 1);
    const auto record = std::u16string_view(output).substr(first_pour, next_pour - first_pour);
    std::size_t position = 0;
    for (const auto name : {u"(MinimumArea ", u"(Group ", u"(Layer ", u"(NetNumber ", u"(Points",
            u"(Lines", u"(Polygons", u"(Type ", u"(SpokeLine", u"(OldNumber ", u"(Regions_Counted ", u"(Priority "}) {
        position = record.find(name, position);
        require(position != record.npos, "PCB ASC writes the boundary, fill and settings in editor order");
        ++position;
    }
    const auto tables_position = output.find(u"\n  (Tables\n  )");
    const auto dimensions_position = output.find(u"\n  (Dimensions\n  )");
    const auto settings_position = output.find(u"\n  (Settings\n");
    require(settings_position != std::u16string::npos && pours_position < tables_position
        && tables_position < dimensions_position && dimensions_position < settings_position,
        "PCB Layout needs Tables and Dimensions before Settings to retain its design cache");
    const auto reopened = pcb::read_asc(output);
    const auto saved = reopened.root().child("Board"), saved_pours = saved.child("CopperPours");
    const auto saved_first = saved_pours.child("CopperPour");
    const auto boundary_only = saved_pours.child("CopperPour", 3);
    require(saved_first.target("Layer") == saved.child("Layers").child("Layer")
        && saved_first.target("Net") == saved.child("Nets").child("Net", 1)
        && saved_first.child("Fill").child("Lines").child("Line").integer("RegionId") == 29
        && saved_first.child("Fill").child("Polygons").child("Poly").integer("RegionId") == 29
        && boundary_only.boolean("Poured") && !boundary_only.child_count("Fill"),
        "ASC output projects current identities and retains a filled choice with no supplied fill");
    require(pcb::write_asc(reopened) == output, "PCB ASC pour output is stable after the first save");
}

void board_dimensions() {
    auto source = change(u"(Components)", uR"asc(
      (Shapes
        (Shape (OldNumber 19) (Enabled "Y") (ShapeType 8) (Points (pt 1 0) (pt 2 0)))
        (Shape (OldNumber 12) (Enabled "Y") (ShapeType 2) (Points (pt 0 0) (pt 4 2))))
      (CopperPours (CopperPour (OldNumber 60) (Enabled "Y") (Layer 0)
        (MinimumArea 3) (Points (pt 0 1) (pt 0 2))))
      (Components (Component "Target" J1 (Number 227) (Pattern "Body") (X 10)
        (Pads (Pad 0 "" "" 0 0 (Number -1))
          (Pad 1 "1" "" 0 0 (Number 1) (PadWidth 1) (PadHeight 1))
          (Pad 2 "" "" 0 0 (Number -1)))
        (Shapes
          (Shape 0 "N" 0 0 0 0 0 0 0 "" "" "Y" 0 1 0 0 0 0)
          (Shape 8 "N" 1 0 0 0 0 0 0 "" "" "Y" 2 1 0.1 0 0.1 0)
          (TextHorz 0) (TextVert 0) (TextAlign 0) (LineSpacing 1.2) (AllLayers "N") (Group -1)
          (Points (pt 0 0) (pt 1 0))
          (Shape 0 "N" 0 0 0 0 0 0 0 "" "" "Y" 0 1 0 0 0 0))
        (Holes (Hole "N" "N" 0 0 0 0 -1) (Hole "Y" "N" 1 0 1 0.8 -1)
          (Hole "Y" "N" 3 0 1 0.8 -1) (Hole "N" "N" 0 0 0 0 -1))))
      (DesignErrors
        (DesignError (X 1) (Y 2) (Value 0.4) (Rule 0.6) (Type 0) (RuleType 2) (RuleLayer 1)
          (Layers 5 (pt "N") (pt "Y") (pt "N") (pt "N") (pt "Y"))
          (ObjectNetClass1 1) (ObjectNetClass2 53)
          (ObjectType1 4) (Object1 227) (SubObject1 1) (Point1 91)
          (ObjectType2 11) (Object2 227) (SubObject2 2))
        (DesignError (ObjectType1 0) (Object1 17) (SubObject1 91) (Point1 1)
          (ObjectType2 7) (Object2 60))
        (DesignError (ObjectType1 2) (Object1 93) (ExtObject1 0) (Point1 3)
          (ObjectType2 1) (Point2 1))
        (DesignError (ObjectType1 200) (Object1 -1) (SubObject1 7) (Point1 3)
          (ObjectType2 0) (Object2 17) (SubObject2 91) (Point2 77))
        (DesignError (ObjectType1 0) (Object1 0) (SubObject1 77) (Point1 77)))
      (Dimensions
        (Dimension (Enabled "Y") (Type 2) (Layer 15) (NonSignal 53) (Group 8)
          (Connected1 5) (Object1 19) (Point1 31)
          (Connected2 4) (Object2 60) (Point2 1))
        (Dimension (Enabled "Y") (Type 2) (Layer 13)
          (Connected1 1) (Object1 227) (SubObject1 1) (Point1 1)
          (Connected2 2) (Object2 227) (SubObject2 2) (Point2 0))
        (Dimension (Enabled "Y") (Type 2) (Layer 13)
          (Connected1 0) (Object1 227) (SubObject1 1) (Point1 4)
          (Connected2 6) (Point2 1))
        (Dimension (Enabled "Y") (Type 2) (Layer 13) (NonSignal 200)
          (Connected1 3) (Object1 17) (SubObject1 91) (Point1 1)
          (Connected2 8) (Object2 11) (SubObject2 12) (Point2 13))
        (Dimension (Enabled "Y") (Type 2) (Layer 13)
          (Connected1 7) (Object1 227)
          (Connected2 3) (Object2 17) (SubObject2 90) (Point2 0))
        (Dimension (Enabled "Y") (Type 3) (Layer 13) (Connected1 3) (Object1 17) (SubObject1 91) (Point1 0))))asc");
    const std::u16string_view dimension_name = u"(Dimension ";
    const std::u16string_view style = uR"asc((Locked "N") (X1 9) (Y1 0) (X2 14) (Y2 0) (XD 4) (YD 3)
      (ArrowSize 2) (Units 0) (VectorFont "Y") (FontName "Arial") (FontSize 2) (FontScale 1)
      (FontWidth -2) (ShowUnits "N") (Angle 0) (ExternalRadius -1) (PointerMode 0) (PointerText "") )asc";
    for (auto at = source.find(dimension_name); at != std::u16string::npos;
            at = source.find(dimension_name, at + dimension_name.size()))
        source.insert(at + dimension_name.size(), style);
    source.replace(source.find(u"(NonSignal \"Notes\" 81 0 2)"), std::u16string_view(u"(NonSignal \"Notes\" 81 0 2)").size(),
        u"(NonSignal \"Labels\" 9 3 2) (NonSignal \"Notes\" 81 53 2)");
    const std::u16string_view line = u"(Lines)";
    source.replace(source.find(line), line.size(), uR"asc(
      (Lines (Line (OldNumber 91)
        (ConnectMode1 -1) (Connect1 -1) (ConnectL1 -1) (ConnectP1 -1)
        (ConnectMode2 -1) (Connect2 -1) (ConnectL2 -1) (ConnectP2 -1)
        (Points (pt 1 0 0 0 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0)
                (pt 2 0 0 1 0.4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0)))))asc");
    ConversionReport report;
    const auto design = pcb::read_asc(source, {.diagnostics = Diagnostics{&report}});
    const auto board = design.root().child("Board"), dimensions = board.child("Dimensions");
    require(dimensions.child_count("Dimension") == 5, "invalid radius endpoint drops its dimension");
    const auto part = board.child("Components").child("Component"), pattern = part.child("Pattern");
    const auto layers = board.child("NonSignals"), drawings = board.child("Shapes"), nets = board.child("Nets");
    auto notes = layers.child("NonSignal", 1), shape = drawings.child("Shape"), net = nets.child("Net");
    const auto holes = pattern.child("Holes");
    auto hole = holes.child("Hole", 1);
    const auto first = dimensions.child("Dimension"), physical = dimensions.child("Dimension", 1);
    const auto pad_and_outline = dimensions.child("Dimension", 2), trace_and_panel = dimensions.child("Dimension", 3);
    const auto origin = dimensions.child("Dimension", 4);
    const auto checks = board.child("DesignErrors"), clearance = checks.child("DesignError"), route_check = checks.child("DesignError", 1);
    require(clearance.target("Target1") == pattern.child("Pads").child("Pad") && clearance.target("Target2") == hole
        && clearance.integer("Point1") == -1 && clearance.number("Value") == 0.4
        && clearance.target("NetClass1") == board.child("NetClasses").child("NetClass", 1)
        && std::holds_alternative<UnresolvedReference>(clearance.get("NetClass2"))
        && clearance.child("Layers").child("Layer", 1).integer("Index") == 4,
        "saved checks retain their measurement, physical objects and unavailable qualifications");
    require(route_check.target("Target1") == net.child("Traces").child("Trace").child("Points").child("Point", 1)
        && route_check.target("Target2") == board.child("CopperPours").child("CopperPour")
        && checks.child("DesignError", 2).target("Target1") == part
        && checks.child("DesignError", 2).target("Target2") == board.child("Points").child("pt", 1)
        && checks.child("DesignError", 3).integer("ObjectType1") == 24
        && checks.child("DesignError", 3).target("TargetScope2") == net.child("Traces").child("Trace")
        && std::holds_alternative<UnresolvedReference>(checks.child("DesignError", 4).get("Target1"))
        && !checks.child("DesignError", 4).target("TargetScope1"),
        "checks bind routed and graphic targets while preserving paused and scoped unavailable selections");
    require(first.target("NonSignalLayer") == notes && first.target("Group") == board.child("Groups").child("Group")
        && first.target("AttachmentContainer1") == shape
        && std::holds_alternative<UnresolvedReference>(first.get("Attachment1"))
        && first.target("Attachment2") == board.child("CopperPours").child("CopperPour").child("Points").child("pt", 1),
        "drawing and pour keys scope persistent endpoints and unavailable vertices");
    require(physical.target("Attachment1") == pattern.child("Shapes").child("Shape").child("Points_New").child("pt", 1)
        && physical.target("Attachment2") == hole && pad_and_outline.target("Attachment1") == pattern.child("Pads").child("Pad")
        && pad_and_outline.target("Attachment2") == board.child("Points").child("pt", 1),
        "board dimensions select footprint interiors and the current outline vertex");
    require(trace_and_panel.target("Attachment1") == net.child("Traces").child("Trace").child("Points").child("Point", 1)
        && trace_and_panel.integer("Connected2") == 8 && trace_and_panel.integer("SubObject2") == 12
        && std::holds_alternative<UnresolvedReference>(trace_and_panel.get("NonSignalLayer"))
        && origin.target("Attachment1") == part && !origin.target("Attachment2") && origin.number("X2") == 14.,
        "route, panel and placement targets survive stale endpoints and remembered custom layers");

    shape.move_to(drawings, "Shape", 1);
    notes.move_to(layers, "NonSignal", 0);
    hole.move_to(holes, "Hole", 0);
    net.move_to(nets, "Net", 1);
    auto edited_dimension = first;
    edited_dimension.set("PanelExclude", true);
    const auto output = pcb::write_asc(design);
    const auto first_dimension = std::u16string_view(output).substr(output.find(u"\n    (Dimension\n"));
    const auto fields = first_dimension.substr(0, first_dimension.find(u"\n    )"));
    std::size_t next = 0;
    for (const auto tag : {u"(Enabled ", u"(Locked ", u"(Type ", u"(Connected1 ", u"(Object1 ", u"(Point1 ",
            u"(Connected2 ", u"(Object2 ", u"(Point2 ", u"(Layer ", u"(X1 ", u"(Group ", u"(PanelExclude ", u"(NonSignal "}) {
        const auto position = fields.find(tag, next);
        require(position != fields.npos, "PCB ASC writes dimension references and display fields in editor order");
        next = position + 1;
    }
    const auto reopened = pcb::read_asc(output);
    const auto saved_board = reopened.root().child("Board"), saved = saved_board.child("Dimensions");
    const auto saved_hole = saved_board.child("Components").child("Component").child("Pattern").child("Holes").child("Hole");
    const auto saved_checks = saved_board.child("DesignErrors");
    require(saved.child("Dimension").integer("Object1") == 1 && saved.child("Dimension").integer("NonSignal") == 0
        && saved.child("Dimension", 1).target("Attachment2") == saved_hole && saved.child("Dimension", 3).integer("Object1") == 1,
        "ASC regenerates board positions and one-based footprint member positions");
    require(saved_checks.child("DesignError").target("Target2") == saved_hole
        && saved_checks.child("DesignError", 1).integer("Object1") == 1
        && saved_checks.child("DesignError", 3).integer("Object2") == 1
        && saved_checks.child("DesignError", 3).integer("Point2") == 77
        && std::holds_alternative<Null>(saved_checks.child("DesignError", 4).get("Target1")),
        "check targets and available scopes follow their current positions after edits");
    require(pcb::write_asc(reopened) == output, "board dimension repeat output is stable");
}

void board_tables() {
    auto source = change(u"(Components)", uR"asc(
      (AssemblyVariants (AssemblyVariant "Base") (AssemblyVariant "Pilot"))
      (Components
        (Component "First" U1 (Number 71) (Pattern "First"))
        (Component "Second" U2 (Number 88) (Pattern "Second")))
      (Tables
        (Table (Enabled "Y") (Layer 4) (NonSignal 0) (Group 8) (Name "Build list")
          (DocType 2) (DocUnits 3) (DocSettings_AssemblyVariant 1) (DocSettings_RowType 2)
          (DocSettings_PickOff_X 3.2) (DocSettings_PickOff_Y -0.6) (DocSettings_Header "Y") (DocSettings_Separator ".")
          (DocSettings_Columns 1 (DocSettings_Column (Type 1) (Align 2) (Width 5) (Name "Part")))
          (Row_Components 2 (RowCom 2 (pt 1) (pt 42)) (RowCom 1 (pt 0)))
          (ColWidths (pt 8) (pt 6))
          (RowHeights (pt 2) (pt 3))
          (Cells 2
            (Cell 2 0 0 0 0 8 2 (CellStyle) (Text "stale") (TextLines (TextLine "Hello") (TextLine "World") (TextLine " ")))
            (Cell 2 0 1 0 2 8 5 (CellStyle) (Text "Compatibility"))
            (Cell 2 1 0 8 0 14 2 (CellStyle) (Text "") (TextLines))
            (Cell 2 1 1 8 2 14 5 (CellStyle) (Text "Bottom right")))))
      )asc");
    constexpr std::u16string_view marker = u"(CellStyle)";
    constexpr std::u16string_view style = uR"asc(
      (FOrientation "N") (FontSize 3) (FontType 0) (Align 0) (FontColor 0) (LineSpacing 1.2)
      (FontName "Tahoma") (VectorFont "Y") (FontWidth -2) (FontScale 1))asc";
    for (auto at = source.find(marker); at != std::u16string::npos; at = source.find(marker))
        source.replace(at, marker.size(), style);
    ConversionReport imported;
    const auto design = pcb::read_asc(source, {.diagnostics = Diagnostics{&imported}});
    const auto board = design.root().child("Board"), table = board.child("Tables").child("Table");
    const auto components = board.child("Components"), variants = board.child("AssemblyVariants");
    auto component = components.child("Component", 1), variant = variants.child("AssemblyVariant", 1);
    const auto update = table.child("AutoUpdate"), members = table.child("RowComponents").child("Row");
    const auto cells = table.child("Cells");
    auto cell = cells.child("Cell");
    require(table.target("NonSignalLayer") == board.child("NonSignals").child("NonSignal")
        && table.target("Group") == board.child("Groups").child("Group") && update.target("Variant") == variant
        && update.number("PickOffY") == -0.6 && update.child("Columns").child("Column").integer("TextAlign") == 2,
        "board table settings bind their current custom layer, group and assembly variant");
    require(members.child("Item").target("Component") == component
        && std::holds_alternative<UnresolvedReference>(members.child("Item", 1).get("Component"))
        && cell.text("Text") == u"Hello\nWorld" && cells.child("Cell", 1).text("Text") == u"Compatibility"
        && cells.child("Cell", 3).integer("Column") == 1,
        "table rows use component positions and current cell text follows the column-major grid");
    require(std::ranges::any_of(imported.notices, [](const auto& n) { return n.rule == "unresolved-table-component"; }),
        "table import reports an unavailable component");

    component.move_to(components, "Component", 0);
    variant.move_to(variants, "AssemblyVariant", 0);
    cell.set("Text", u"Edited\n\nSecond line\n ");
    const auto output = pcb::write_asc(design);
    const auto reopened = pcb::read_asc(output);
    const auto saved = reopened.root().child("Board").child("Tables").child("Table");
    require(saved.child("AutoUpdate").integer("AssemblyVariant") == 0
        && saved.child("RowComponents").child("Row").child("Item").integer("ComponentIndex") == 0
        && saved.child("Cells").child("Cell").text("Text") == u"Edited\n\nSecond line",
        "table output projects current identity positions and the edited multiline text");
    require(pcb::write_asc(reopened) == output, "board table ASC output is stable");

    source.replace(source.find(u"(Cell 2 0 1"), std::u16string_view(u"(Cell 2 0 1").size(), u"(Cell 2 1 0");
    try {
        (void)pcb::read_asc(source);
        throw std::runtime_error("mismatched table coordinates were accepted");
    } catch (const asc::Error&) {}
}

void length_policies() {
    auto source = change(u"(Components)", uR"asc(
      (Components
        (Component "Source" P1 (Number 227) (Pattern "Input")
          (Pads (Pad 0 "" "" 0 0 (Number -1))
            (Pad 1 "1" "" 0 0 (Number 1) (NetNumber 17) (PadWidth 1) (PadHeight 1))
            (Pad 2 "2" "" 2 0 (Number 2) (NetNumber 7) (PadWidth 1) (PadHeight 1))
            (Pad 3 "" "" 0 0 (Number -1))))
        (Component "Receiver" P2 (Number 310) (Pattern "Output")
          (Pads (Pad 0 "" "" 0 0 (Number -1))
            (Pad 1 "1" "" 0 0 (Number 1) (NetNumber 17) (PadWidth 1) (PadHeight 1))
            (Pad 2 "" "" 0 0 (Number -1)))))
      (MainLengthRule "Working differential length policy" 26 1.25 "N" "N" 1 1
        (pt 7 227 2 -1 -1 18 "Y"))
      (LengthRules
        (LengthRule "Old snapshot" 99 9 "Y" "Y" 1 1 (pt 17 227 1 310 1 70 "Y"))
        (LengthRule "User" 55 4 "N" "N" -1 0 (pt -1 -1 -1 -1 -1 27.5 "Y"))
        (LengthRule "Inactive class" 88 3 "Y" "Y" 0 1 (pt 7 -1 -1 -1 -1 44 "Y"))
        (LengthRule "New snapshot" 66 6 "Y" "Y" 1 1
          (pt 17 227 1 310 1 14.25 "N")
          (pt 7 -1 -1 -1 -1 99 "Y")
          (pt 17 999 1 310 1 70 "Y")))
      (DesignErrors
        (DesignError (Value 14.25) (ObjectType1 18) (Object1 3) (SubObject1 0) (ObjectType2 18) (Object2 1) (SubObject2 0))
        (DesignError (Value 70) (ObjectType1 18) (Object1 0) (SubObject1 0)
          (ObjectType2 18) (Object2 3) (SubObject2 2)))
    )asc");
    const std::u16string_view net_class = uR"asc((NetClass "Sense")asc";
    source.insert(source.find(net_class) + net_class.size(), uR"asc( (CheckLength "Y") (FixedLength 60) (LengthDelta 2))asc");
    ConversionReport imported;
    const auto design = pcb::read_asc(source, {.diagnostics = Diagnostics{&imported}});
    auto board = design.root().child("Board");
    const auto classes = board.child("NetClasses"), net = board.child("Nets").child("Net");
    const auto sense = classes.child("NetClass", 1), main = board.child("MainLengthRule");
    const auto component = board.child("Components").child("Component"), pads = component.child("Pattern").child("Pads");
    auto first = pads.child("Pad");
    const auto result = sense.child("LengthResults"), class_rules = result.child("Rules");
    auto measured = class_rules.child("Rule");
    require(main.target("Class") == sense && main.text("Name") == u"Working differential length policy" && main.number("Delta") == 1.25
        && main.boolean("AnyError") && main.child("Rules").child("Rule").target("Pad1") == pads.child("Pad", 1),
        "working policy retains its own selection, limits and measurements");
    require(class_rules.child_count("Rule") == 1 && measured.target("Net") == net && measured.target("Pad1") == first
        && measured.number("Length") == 14.25 && !result.boolean("AnyError") && sense.number("FixedLength") == 60.
        && !classes.child("NetClass").child_count("LengthResults"),
        "only the most recent active class results survive and class limits stay authoritative");
    const auto user = board.child("LengthRules").child("LengthRule");
    require(user.text("Name") == u"User" && user.boolean("AnyError") && !user.child("Rules").child("Rule").target("Net"),
        "user length policies preserve independent free rows");
    for (const auto rule : {"obsolete-class-length-results", "stale-length-connections", "stale-class-length-connections"})
        require(std::ranges::any_of(imported.notices, [&](const auto& note) { return note.rule == rule; }),
            "obsolete length data reports its normalization");

    first.move_to(pads, "Pad", 1);
    board.set("DefaultClass", sense);
    measured.set("Error", true);
    ConversionReport exported;
    const auto output = pcb::write_asc(design, {.diagnostics = Diagnostics{&exported}});
    const auto reopened = pcb::read_asc(output);
    const auto saved = reopened.root().child("Board"), selected = saved.child("NetClasses").child("NetClass");
    const auto saved_result = selected.child("LengthResults");
    const auto saved_rule = saved_result.child("Rules").child("Rule");
    const auto checks = saved.child("DesignErrors"), length_check = checks.child("DesignError"), stale = checks.child("DesignError", 1);
    require(saved.child("MainLengthRule").target("Class") == selected && saved_result.boolean("AnyError")
        && saved_rule.target("Pad1") == saved.child("Components").child("Component").child("Pattern").child("Pads").child("Pad", 1),
        "length output regenerates live class and pad selectors and aggregate flags");
    require(length_check.target("Target1") == saved_rule
        && length_check.target("Target2") == saved.child("LengthRules").child("LengthRule").child("Rules").child("Rule")
        && !stale.target("Target1") && std::holds_alternative<Null>(stale.get("Target1"))
        && stale.target("TargetScope2") == saved_result && stale.integer("SubObject2") == 2
        && std::ranges::any_of(exported.notices, [](const auto& note) { return note.rule == "check-target-selector-collision"; }),
        "length checks project surviving source scopes without rebinding an obsolete snapshot");
    require(pcb::write_asc(reopened) == output, "PCB ASC length policy repeat output is stable");
}

void cache_directory() {
    const auto source = change(u"(Components)", uR"asc(
      (Settings (UnitsMIL "Y") (GridEnabled "Y"))
      (ProjectLibs_Name "Project Libraries") (ProjectLibs_Type 2)
      (ProjectLibs_Content 0) (ProjectLibs_Sorted "Y")
      (ProjectLibs_Folders 1 (Folder "parts") (Folder_Variable "$PARTS"))
      (ProjectLibs_Libs (Lib "parts/active.eli") (Lib_Variable "$PARTS/active.eli"))
      (DesignCache_Count 1)
      (DesignCache_Links 4 (Link 1) (Link 17) (Link 0) (Link -1))
      (CacheLib
        (cl_Categories 1 (cl_Category "Connector" 6 1 (cl_Type "Header" 28 1 (cl_SubType "Dual" 44))))
        (cl_Subfolders 1 (cl_Subfolder "Interfaces"))
        (cl_Components (cl_Component) (cl_Component))
        (Design_Cache_Specific
          (cl_pt "parts/first.eli" "$PARTS/first.eli")
          (cl_pt "parts/second.eli" "$PARTS/second.eli")))
      (Components))asc");
    ConversionReport imported;
    const auto design = pcb::read_asc(source, {.diagnostics = Diagnostics{&imported}});
    const auto board = design.root().child("Board"), cache = board.child("CacheLib"), slots = cache.child("Slots");
    const auto links = board.child("DesignCache_Links"), linked = links.child("Link"), missing = links.child("Link", 1);
    auto target = slots.child("Slot", 1);
    require(board.text("ProjectLibs_Name") == u"Project Libraries" && board.boolean("ProjectLibs_Sorted")
        && board.child("ProjectLibs_Folders").child("Folder").text("VariablePath") == u"$PARTS"
        && board.child("ProjectLibs_Libs").child("Lib").text("Path") == u"parts/active.eli"
        && cache.child("Subfolders").child("Folder").text("Name") == u"Interfaces"
        && cache.child("Categories").child("Category").child("Type").child("Subtype").integer("Index") == 44,
        "cache directory retains literal paths, variable expressions and authored catalogue keys");
    require(links.child_count("Link") == 2 && board.integer("DesignCache_Count") == 1 && linked.target("Slot") == target
        && std::holds_alternative<UnresolvedReference>(missing.get("Slot")) && missing.integer("SlotIndex") == 17
        && std::ranges::any_of(imported.notices, [](const auto& n) { return n.rule == "cache-selection-capacity"; }),
        "only the active prefix becomes editable and unavailable selections remain explicit");
    target.move_to(slots, "Slot", 0);
    auto edited_board = board;
    edited_board.set("ProjectLibs_Name", u"Board Libraries");
    const auto output = pcb::write_asc(design);
    require(output.find(u"\n  (CopperPours\n  )\n  (Tables") != std::u16string::npos,
        "the empty copper-pour section preserves the following project library settings in PCB Layout");
    std::size_t next = 0;
    for (const auto tag : {u"(Settings", u"(ProjectLibs_Name ", u"(ProjectLibs_Type ", u"(ProjectLibs_Content ",
            u"(ProjectLibs_Folders ", u"(ProjectLibs_Libs ", u"(ProjectLibs_Sorted ", u"(DesignCache_Count "}) {
        const auto position = output.find(tag, next);
        require(position != std::u16string::npos, "project-library settings surround their path lists after board settings");
        next = position + 1;
    }
    const auto reopened = pcb::read_asc(output);
    const auto saved_board = reopened.root().child("Board");
    const auto saved = saved_board.child("DesignCache_Links").child("Link");
    require(saved_board.text("ProjectLibs_Name") == u"Board Libraries", "an edited library directory name survives export");
    require(saved.integer("SlotIndex") == 0 && saved.target("Slot")->text("LibPath") == u"parts/second.eli"
        && saved.target("Slot")->text("VariablePath") == u"$PARTS/second.eli",
        "reordered cache slots carry their paths and active identity together");
    require(pcb::write_asc(reopened) == output, "PCB ASC cache directory repeat output is stable");
    for (const auto& [from, to] : {std::pair{u"(DesignCache_Count 1)", u"(DesignCache_Count 4)"},
            {uR"asc((cl_pt "parts/second.eli" "$PARTS/second.eli"))asc", u""},
            {u"(cl_Component)", u"(cl_Component (cl_Unknown))"}}) {
        auto invalid = source;
        invalid.replace(invalid.find(from), std::u16string_view(from).size(), to);
        try {
            (void)pcb::read_asc(invalid);
            throw std::runtime_error("invalid PCB ASC cache directory was accepted");
        } catch (const asc::Error&) {}
    }
}

void cache_definitions() {
    auto source = change(u"(Components)", uR"asc(
    (DesignCache_Count 0) (DesignCache_Links 1 (Link 0))
    (CacheLib (cl_Categories 0) (cl_Subfolders 0)
      (cl_Components (cl_Component
        (cl_Part "Dual gate" "U"
          PartFields (cl_PartType 0)
          (cl_Groups (cl_Group "Y" 0 20 30))
          (cl_Pins (cl_Pin 0 4 6 PinFields (cl_Enabled "Y") (cl_Locked "N") (cl_Name "A") (cl_Number 1) (cl_Group 0))
                   (cl_Pin 1 11 13 PinFields (cl_Enabled "N") (cl_Locked "Y") (cl_Name "Spare input") (cl_Number 901)))
          (cl_Shapes
            (cl_Shape 0 (cl_Type 10) (cl_Name "Legacy") (cl_Orientation 1.5) (cl_Width 0.4)
              (cl_Group 0) (cl_Points (cl_pt 1 2) (cl_pt 3 4)) (cl_TextLines (cl_TextLine "Label"))
              (cl_Enabled "Y") (cl_Locked "N") (cl_FontSize 4) (cl_FontColor 0) (cl_FontType 0)
              (cl_FontName "") (cl_VectorFont "Y") (cl_FontScale 1) (cl_FontWidth -2)
              (cl_TextHorz 0) (cl_TextVert 0) (cl_TextAlign 0) (cl_LineSpacing 1.2)))
          (cl_ModelBody "line 1" "" "line 3")
          (cl_UserFields (cl_UserField "Label" "Channel A" 0))
          (Suppliers (PartNumber "PART-1")))
        (cl_Part "Second gate" "U"
          PartFields (cl_PartType 0)
          (cl_Pins (cl_Pin 0 8 9 PinFields (cl_Enabled "Y") (cl_Locked "N") (cl_Name "B") (cl_Number 2))
                   (cl_Pin 1 8 6 PinFields (cl_Enabled "Y") (cl_Locked "N") (cl_Name "C") (cl_Number 15) (cl_Group 5))))
        (cl_Part "Supply pins" "U"
          PartFields (cl_PartType 1)
          (cl_Pins (cl_Pin 0 0 5 PinFields (cl_Enabled "Y") (cl_Locked "N") (cl_Name "Supply") (cl_Number 2))))
        (cl_Pattern "Body"
          (cl_Datasheet "datasheet.pdf")
          (cl_Width 44) (cl_Height 30) (cl_CategoryName "") (cl_CategoryIndex -1)
          (cl_Pattern_Groups (cl_Pattern_Group "Y" 0 10 21))
          (cl_Pads (cl_Pad 0 "" "" 0 0 (cl_Number -1))
                   (cl_Pad 1 "01" "A" 10 20 (cl_Number 1) (cl_Group 0) (cl_Point))
                   (cl_Pad 2 "02" "B" 20 30 (cl_Number 2) (cl_CustomSwell 0.5) (cl_CustomSwell_New 0.5)
                     (cl_PadMask_TopSegments (cl_pt 1 2 3 4))
                     (cl_Point (cl_pt 1 2) (cl_pt 3 4) (cl_pt 5 2)))
                   (cl_Pad 3 "" "" 0 0 (cl_Number -1)))
          (cl_Shapes
            (cl_Shape 0 "N" 0 0 0 0 0 0 0 "" "" "N" 0 0 0 0 0 0)
            (cl_Shape 7 "N" 0 0 0 0 0 0 0 "Footprint label" "" "Y" 2 1 -2 0 0.3 1)
            (cl_TextHorz 0) (cl_TextVert 0) (cl_TextAlign -1) (cl_LineSpacing 1.2) (cl_AllLayers "N")
            (cl_Group 0) (cl_Point (cl_pt 2 4))
            (cl_TextLines (cl_TextLine "Footprint label"))
            (cl_Shape 0 "N" 0 0 0 0 0 0 0 "" "" "N" 0 0 0 0 0 0))
          (cl_Holes (cl_Hole "N" "N" 0 0 0 0 -1)
                    (cl_Hole "Y" "N" 11 12 3 2 0)
                    (cl_Hole "N" "N" 0 0 0 0 -1))
          (cl_Dimensions
            (cl_Dimension (cl_Enabled "Y") (cl_Locked "N") (cl_Type 1) (cl_Layer 0)
              (cl_Connected1 2) (cl_Object1 0) (cl_SubObject1 1) (cl_Point1 0)
              (cl_Connected2 0) (cl_Object2 0) (cl_SubObject2 1) (cl_Point2 0)
              (cl_X1 11) (cl_Y1 12) (cl_X2 10) (cl_Y2 20) (cl_XD 2) (cl_YD 2) (cl_ArrowSize 1)
              (cl_Units 0) (cl_VectorFont "Y") (cl_FontName "") (cl_FontSize 2) (cl_FontScale 1) (cl_FontWidth -2)
              (cl_ShowUnits "Y") (cl_Angle 0) (cl_ExternalRadius 0) (cl_PointerMode 0) (cl_PointerText "") (cl_Group 0))
            (cl_Dimension (cl_Enabled "N") (cl_Locked "Y") (cl_Type 0) (cl_Layer 0)
              (cl_Connected1 0) (cl_SubObject1 1) (cl_Point1 0)
              (cl_Connected2 0) (cl_SubObject2 2) (cl_Point2 0)
              (cl_X1 10) (cl_Y1 20) (cl_X2 20) (cl_Y2 30) (cl_XD 11) (cl_YD 34)
              (cl_ArrowSize 1) (cl_Units 0) (cl_VectorFont "Y") (cl_FontName "")
              (cl_FontSize 2) (cl_FontScale 1) (cl_FontWidth -2) (cl_ShowUnits "Y") (cl_Angle 0) (cl_ExternalRadius 0)
              (cl_PointerMode 1) (cl_PointerText "Dormant measure") (cl_Group 0)))
          (cl_Model3D (cl_Model3DFile "body.step") (cl_Model3DFile_Variable "models/body.step")
            (cl_pt 0 0 45 0.75 0.15 0.25 1 1 1 "N" "N" 0))
          (cl_InternalConnections (cl_IntCon 1 2)))))
      (Design_Cache_Specific (cl_pt "" "")))
    (Components))asc");
    for (const auto& [marker, values] : {
            std::pair<std::u16string_view, std::u16string_view>{u"PartFields", uR"asc(
                (cl_Enabled "Y") (cl_PartName "") (cl_ShowNumbers 0) (cl_Type 1)
                (cl_Number1 0) (cl_Number2 0) (cl_Width 8) (cl_Height 7) (cl_LockProperties "N")
                (cl_OriginX 0) (cl_OriginY 0) (cl_ModelType 0) (cl_ModelString "")
                (cl_SubfolderIndex -1) (cl_CategoryName "") (cl_CategoryIndex -1)
                (cl_Verification "N" "N" "N" "N" "N" "N" "N"))asc"},
            {u"PinFields", uR"asc(
                (cl_ModelSig "") (cl_Type 0) (cl_Orientation 0) (cl_Length 2)
                (cl_StringNumber "") (cl_ShowName "Y") (cl_PinNumXShift 0) (cl_PinNumYShift 0)
                (cl_PinNamexShift 0) (cl_PinNameYShift 0) (cl_ElectricType 0)
                (cl_NameFontSize 4) (cl_NameFontWidth -2) (cl_NameFontScale 1) (cl_PinNameRotate 0) (cl_PinNumRotate 0))asc"}}) {
        for (auto position = source.find(marker); position != source.npos; position = source.find(marker, position + values.size()))
            source.replace(position, marker.size(), values);
    }
    auto design = pcb::read_asc(source);
    const auto slot = design.root().child("Board").child("CacheLib").child("Slots").child("Slot");
    const auto first = slot.child("Definition"), second = slot.child("Definition", 1);
    const auto part = first.child("Part"), pins = second.child("Part").child("Pins"), pattern = first.child("Pattern");
    const auto pads = pattern.child("Pads"), pad = pads.child("Pad"), other = pads.child("Pad", 1);
    const auto pin = part.child("Pins").child("Pin"), drawing = part.child("Shapes").child("Shape");
    require(pad.child_count("PadPoints_New") == 0 && other.child("PadPoints_New").child_count("pt") == 3
        && other.child("PadPoints_New").child("pt", 1).number("X") == 3.,
        "empty cached pad contours normalize while saved vertices remain ordered");
    require(pin.has("NameFontMono") && !pin.boolean("NameFontMono"),
        "ASC imports proportional cached pin naming");
    auto dimension_font = pattern.child("Dimensions").child("Dimension");
    require(dimension_font.has("FontMono") && !dimension_font.boolean("FontMono"),
        "ASC imports proportional cached dimension text");
    dimension_font.set("FontMono", true);
    const auto pair = pattern.child("InternalConnections").child("IntCon");
    require(slot.target("PinDefinition") == first && second.child_count("Pattern") == 0 && pads.child_count("Pad") == 2
        && pin.target("Pad") == pad && pins.child("Pin").target("Pad") == other
        && pair.target("Pad1") == pad && pair.target("Pad2") == other,
        "cache kinds bind each variant and internal connection to the same editable primary pads");
    require(part.text("Datasheet") == u"datasheet.pdf" && part.child("Suppliers").text("PartNumber") == u"PART-1"
        && part.child("ModelBody").child("Line", 1).text("Text").empty()
        && part.child("UserFields").child("UserField").integer("Show") == 0
        && drawing.number("TextAngle") == 1.5 && drawing.child("TextLine").child("pt").text("Text") == u"Label"
        && drawing.target("Group") == pin.target("Group") && pad.target("Group") == pattern.child("Pattern_Groups").child("pt"),
        "cached drawing, datasheet, model lines and local groups keep their current meanings");
    require(std::holds_alternative<UnresolvedReference>(pins.child("Pin", 1).get("Pad")),
        "missing cache assignment remains available for repair");
    const auto supply = slot.child("Definition", 2).child("Part").child("Pins").child("Pin");
    require(supply.integer("Number") == 2 && !supply.target("Pad"),
        "a part type without footprint assignments retains its independent pin number");
    auto moved_pad = other;
    moved_pad.move_to(pads, "Pad", 0);
    require(pins.child("Pin").integer("Number") == 1 && pin.integer("Number") == 2
        && pair.integer("X") == 2 && pair.integer("Y") == 1,
        "editing the shared physical pad list updates all cached symbol and connection selectors");
    auto missing_pin = pins.child("Pin", 1);
    missing_pin.set("Pad", UnresolvedReference{{{"Index", std::int64_t{2}}}});
    auto mono_pin = pin;
    mono_pin.set("NameFontMono", true);

    auto holes = pattern.child("Holes");
    (void)holes.add("Hole", {"LibraryHole", {{"Enabled", false}, {"Locked", false},
        {"X", 0.}, {"Y", 0.}, {"Diam", 0.}, {"HoleDiam", 0.}}, {}}, 0);
    ConversionReport report;
    const auto output = pcb::write_asc(design, {.diagnostics = Diagnostics{&report}});
    const auto ordered = [&](std::u16string_view start, std::u16string_view end,
                             std::initializer_list<std::u16string_view> names) {
        const auto first = output.find(start), last = output.find(end, first);
        if (first == output.npos || last == output.npos) return false;
        auto position = first;
        for (const auto name : names) {
            position = output.find(name, position);
            if (position >= last) return false;
            position += name.size();
        }
        return true;
    };
    require(ordered(u"(cl_Pins", u"(cl_Shapes", {u"(cl_Orientation ", u"(cl_Number ", u"(cl_Length ",
                u"(cl_NameFontScale ", u"(cl_Group ", u"(cl_PinNameRotate "})
        && ordered(u"(cl_Shapes", u"(cl_UserFields", {u"(cl_Orientation ", u"(cl_Type ", u"(cl_Name ",
                u"(cl_Width ", u"(cl_TextLines", u"(cl_Group ", u"(cl_Points"})
        && ordered(u"(cl_Pattern \"Body\"", u"(cl_Pads", {u"(cl_Type ", u"(cl_Datasheet ",
                u"(cl_PadTerminals", u"(cl_PadMask_TopSegments", u"(cl_PadMask_BotSegments",
                u"(cl_OriginX ", u"(cl_PadPoints", u"(cl_InternalConnections"})
        && ordered(u"(cl_Pad 0 ", u"(cl_Pad 1 ", {u"(cl_PadTerminals", u"(cl_PadMask_TopSegments",
                u"(cl_PadMask_BotSegments", u"(cl_CustomSwell ", u"(cl_Group ", u"(cl_Point"})
        && ordered(u"(cl_Model3D", u"(cl_Mounting", {u"(cl_Model3DFile ", u"(cl_Model3DFile_Variable ",
                u"(cl_pt ", u"(cl_IPC_X ", u"(cl_ModelType ", u"(KeepPins"}),
        "PCB ASC emits the cache fields and empty mask sections in editor order");
    const auto footprint_shapes = output.find(u"(cl_Shapes", output.find(u"(cl_Pattern \"Body\""));
    const auto empty_shape = output.find(u"(cl_Shape 0 ", footprint_shapes);
    const auto active_shape = output.find(u"(cl_Shape 7 ", empty_shape);
    require(footprint_shapes != output.npos && empty_shape != output.npos && active_shape != output.npos,
        "cached footprint emits the reserved slot before the active drawing");
    const auto reserved = std::u16string_view(output).substr(empty_shape, active_shape - empty_shape);
    require(reserved.find(u"(cl_LineSpacing 1.2)") != reserved.npos
        && reserved.find(u"(cl_TextLine \"\")") != reserved.npos
        && reserved.find(u"(cl_Group -1)") != reserved.npos
        && ordered(u"(cl_Shape 7 ", u"(cl_Shape 0 ", {u"(cl_LineSpacing ", u"(cl_TextLines", u"(cl_AllLayers ",
                u"(cl_Group ", u"(cl_Point"}),
        "cached footprint reserves neutral text and emits active drawing fields in editor order");
    const auto saved = pcb::read_asc(output);
    const auto recovered = saved.root().child("Board").child("CacheLib").child("Slots").child("Slot");
    const auto saved_primary = recovered.child("Definition"), saved_second = recovered.child("Definition", 1);
    const auto saved_pin = saved_primary.child("Part").child("Pins").child("Pin");
    const auto saved_spare = saved_primary.child("Part").child("Pins").child("Pin", 1);
    require(!saved_spare.boolean("Enabled") && saved_spare.boolean("Locked") && saved_spare.integer("Number") == 901
        && saved_spare.text("Name") == u"Spare input" && saved_spare.number("X") == 11. && !saved_spare.target("Pad"),
        "PCB ASC retains a disabled cached pin's editable fields and literal pad number");
    require(saved_pin.has("NameFontMono") && !saved_pin.boolean("NameFontMono") && mono_pin.boolean("NameFontMono")
        && std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "cached-pin-options" && notice.severity == Severity::warning;
        }), "ASC keeps the source monospacing choice and reports its omission");
    const auto primary_supplier = saved_primary.child("Part").child("Suppliers");
    const auto second_supplier = saved_second.child("Part").child("Suppliers");
    require(primary_supplier.text("PartNumber") == u"PART-1"
        && primary_supplier.has("Currency") && primary_supplier.text("Currency").empty()
        && second_supplier.field_names().size() == 5 && second_supplier.text("PartNumber").empty()
        && !part.child("Suppliers").has("Currency") && !second.child("Part").child_count("Suppliers")
        && std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "pcb-asc-cache-supplier-defaults" && notice.severity == Severity::info;
        }), "ASC adds the five cached supplier slots without replacing supplied data or editing the source");
    const auto saved_physical = saved_primary.child("Pattern"), saved_pads = saved_physical.child("Pads");
    const auto saved_model = saved_physical.child("Model3D");
    require(saved_model.text("Model3DFile") == u"body.step"
        && saved_model.text("Model3DFile_Variable") == u"models/body.step"
        && saved_model.child("Offset").number("X") == .75 && saved_model.child("Rotate").number("Z") == 45.,
        "cached 3D model paths and transform survive editor-order serialization");
    const auto saved_shapes = saved_physical.child("Shapes"), saved_drawing = saved_shapes.child("Shape");
    require(saved_shapes.child_count("Shape") == 1
        && saved_drawing.child("TextLine").child("pt").text("Text") == u"Footprint label"
        && saved_drawing.child("Points_New").child("pt").number("Y") == 4.
        && saved_drawing.target("Group") == saved_physical.child("Pattern_Groups").child("pt"),
        "cached drawing text, coordinates and group survive across reserved slots");
    const auto measure = saved_physical.child("Dimensions").child("Dimension");
    const auto saved_pair = saved_physical.child("InternalConnections").child("IntCon");
    require(saved_pads.child("Pad").child("PadPoints_New").child_count("pt") == 3
        && saved_pads.child("Pad").child("PadMask_TopSegments").child("pt").number("Y2") == 4.
        && saved_pads.child("Pad", 1).child_count("PadPoints_New") == 0,
        "cached pad contours and nonempty mask segments follow reordered pads");
    require(saved_pads.child_count("Pad") == 2 && saved_pads.child("Pad").text("StringNumber") == u"02"
        && saved_primary.child("Part").child("Pins").child("Pin").target("Pad") == saved_pads.child("Pad", 1)
        && saved_second.child("Part").child("Pins").child("Pin").target("Pad") == saved_pads.child("Pad")
        && std::holds_alternative<UnresolvedReference>(saved_second.child("Part").child("Pins").child("Pin", 1).get("Pad"))
        && saved_second.child("Part").child("Pins").child("Pin", 1).integer("Number") == 2
        && saved_second.child("Part").child("Pins").child("Pin", 1).integer("UnresolvedGroupId") == 5
        && saved_pair.target("Pad1") == saved_pads.child("Pad", 1) && saved_pair.target("Pad2") == saved_pads.child("Pad")
        && measure.target("Attachment1") == saved_physical.child("Holes").child("Hole")
        && measure.target("Attachment2") == saved_pads.child("Pad", 1)
        && holes.child_count("Hole") == 2 && saved_physical.child("Holes").child_count("Hole") == 1,
        "ASC export keeps active pad and dimension targets through reordered pads and compacted holes");
    require(measure.has("FontMono") && !measure.boolean("FontMono") && dimension_font.boolean("FontMono")
        && std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "dimension-font-monospace" && notice.severity == Severity::warning;
        }), "ASC reports dropping a cached monospace dimension font and reopens proportional text");
    require(pcb::write_asc(saved) == output, "populated PCB ASC cache export is repeat stable");

    const auto verify_cached_dimension = [](const Record& footprint) {
        const auto dimensions = footprint.child("Dimensions");
        const auto dormant = dimensions.child("Dimension", 1), pads = footprint.child("Pads");
        require(dimensions.child_count("Dimension") == 2 && dimensions.child("Dimension").boolean("Enabled")
            && !dormant.boolean("Enabled") && dormant.boolean("Locked") && dormant.number("YD") == 34.
            && dormant.text("PointerText") == u"Dormant measure"
            && dormant.target("Group") == footprint.child("Pattern_Groups").child("pt")
            && dormant.target("Attachment1") == pads.child("Pad", 1)
            && dormant.target("Attachment2") == pads.child("Pad"),
            "disabled cached dimensions keep editable geometry, settings and physical targets");
    };
    verify_cached_dimension(saved_physical);
    const auto binary = pcb::read_dip(pcb::write_dip(saved));
    verify_cached_dimension(binary.root().child("Board").child("CacheLib").child("Slots").child("Slot")
        .child("Definition").child("Pattern"));
    ConversionReport xml_report;
    const auto xml = pcb::write_dipxml(saved, {.diagnostics = Diagnostics{&xml_report}});
    require(xml.find("Dormant measure") == xml.npos && std::ranges::any_of(xml_report.notices, [](const auto& notice) {
        return notice.rule == "inactive-footprint-dimension" && notice.severity == Severity::warning;
    }), "PCB XML omits disabled cached dimensions with a warning");
    verify_cached_dimension(saved_physical);

    auto moved_symbol = second;
    moved_symbol.move_to(slot, "Definition", 0);
    auto new_primary = moved_symbol.child("Part");
    new_primary.set("Datasheet", u"selected.pdf");
    (void)pattern.copy_to(second, "Pattern");
    report.notices.clear();
    const auto reprojected = pcb::read_asc(pcb::write_asc(design, {.diagnostics = Diagnostics{&report}}))
        .root().child("Board").child("CacheLib").child("Slots").child("Slot");
    require(reprojected.target("PinDefinition") == reprojected.child("Definition")
        && reprojected.child("Definition").child("Part").text("Name") == u"Second gate"
        && reprojected.child("Definition").child("Part").text("Datasheet") == u"selected.pdf"
        && reprojected.child("Definition", 1).child_count("Pattern") == 0
        && slot.target("PinDefinition") == first && first.child_count("Pattern") == 1 && second.child_count("Pattern") == 1
        && std::ranges::any_of(report.notices, [](const auto& note) { return note.rule == "cached-secondary-patterns"; }),
        "ASC projects the selected footprint and first datasheet while preserving source symbol order and independent data");

    auto padless = source;
    const auto pad_start = padless.find(u"(cl_Pads");
    const auto hole_start = padless.find(u"(cl_Holes", pad_start);
    require(pad_start != padless.npos && hole_start != padless.npos, "padless fixture uses the cached footprint tables");
    padless.replace(pad_start, hole_start - pad_start, uR"asc(
        (cl_Pads (cl_Pad 0 "" "" 0 0 (cl_Number -1))
                 (cl_Pad 1 "Inactive" "" 0 0 (cl_Number -1))
                 (cl_Pad 2 "" "" 0 0 (cl_Number -1)))
        (cl_Shapes)
        )asc");
    const auto dimensions = padless.find(u"(cl_Dimensions");
    constexpr std::u16string_view connections = u"(cl_InternalConnections (cl_IntCon 1 2))";
    padless.replace(dimensions, padless.find(connections, dimensions) + connections.size() - dimensions,
                    u"(cl_Dimensions) (cl_InternalConnections)");
    const auto padless_identities = [](const Document& model) {
        const auto entry = model.root().child("Board").child("CacheLib").child("Slots").child("Slot");
        const auto a = entry.child("Definition").child("Part").child("Pins").child("Pin");
        const auto c = entry.child("Definition", 1).child("Part").child("Pins").child("Pin", 1);
        return !entry.target("PinDefinition") && a.integer("Number") == 1 && c.integer("Number") == 15
            && std::holds_alternative<Null>(a.get("Pad")) && std::holds_alternative<Null>(c.get("Pad"));
    };
    const auto literal = pcb::read_asc(padless);
    require(padless_identities(literal) && padless_identities(pcb::read_asc(pcb::write_asc(literal))),
        "padless PCB ASC cached symbols retain literal pin numbers through import and export");

    auto port = pcb::read_asc(padless);
    const auto port_slot = port.root().child("Board").child("CacheLib").child("Slots").child("Slot");
    port_slot.child("Definition", 2).erase();
    port_slot.child("Definition", 1).erase();
    const auto definition = port_slot.child("Definition");
    auto symbol = definition.child("Part"), body = definition.child("Pattern");
    symbol.set("PartType", std::int64_t{2});
    body.set("Name", u"");
    body.child("Holes").child("Hole").erase();
    const auto net_port = pcb::write_asc(port);
    require(net_port.find(u"(cl_Pad 0 ") == net_port.npos && net_port.find(u"(cl_Hole ") == net_port.npos
        && net_port.find(u"(cl_Pin 0 ") != net_port.npos && pcb::write_asc(pcb::read_asc(net_port)) == net_port,
        "symbol-only net ports retain their pins and write empty physical tables");
}

void placement_frames_stay_fixed() {
    for (const auto angle : {0., .3713}) {
        auto document = pcb::new_document();
        auto board = document.root().child("Board");
        auto placed = board.child("Components").add("Component", pcb::new_component(u"Asymmetric", u"U1"));
        placed.update({{"X", 40.8433}, {"Y", -12.3457}, {"Angle", angle},
                       {"RefDes_SilkAlign", std::int64_t{8}}, {"RefDes_SilkX", 1.125}, {"RefDes_SilkY", .25}});
        const auto footprint = placed.child("Pattern");
        auto pad = footprint.child("Pads").add("Pad", pcb::new_pad(u"1"));
        pad.update({{"PadWidth_New", 2.}, {"PadHeight_New", 2.}, {"SurfacePad", true}});
        auto line = footprint.child("Shapes").add("Shape", pcb::new_pattern_drawing(1));
        auto points = line.child("Points_New");
        (void)points.add("pt", {"Point", {{"X", -1.}, {"Y", 0.}}, {}});
        (void)points.add("pt", {"Point", {{"X", 1.0001}, {"Y", 0.}}, {}});

        auto bytes = pcb::write_asc(document);
        auto reopened = pcb::read_asc(bytes);
        const auto at = [](const Document& model) { return model.root().child("Board").child("Components").child("Component"); };
        const auto centered = at(reopened);
        require(std::abs(centered.child("Pattern").number("OriginX") + .00005) < 1e-12,
            "the off-grid midpoint remains precise in the editable footprint");
        const auto world = [](const Record& component, double x, double y) {
            return geometry::transform({x, y}, {component.number("X"), component.number("Y")}, component.number("Angle"));
        };
        const auto expected_marking = world(placed, placed.number("RefDes_SilkX"), placed.number("RefDes_SilkY"));
        ConversionReport report;
        bytes = pcb::write_asc(reopened, {.diagnostics = {&report}});
        require(std::ranges::any_of(report.notices, [](const auto& notice) { return notice.rule == "asc-footprint-frame"; }),
            "ASC compensates the placement before writing four-decimal coordinates");
        for (int cycle = 0; cycle < 5; ++cycle) {
            reopened = pcb::read_asc(bytes);
            const auto current = at(reopened);
            const auto marking = world(current, current.number("RefDes_SilkX"), current.number("RefDes_SilkY"));
            const auto physical_pad = current.child("Pattern").child("Pads").child("Pad");
            const auto pad_position = world(current, physical_pad.number("X"), physical_pad.number("Y"));
            require(std::hypot(marking.x - expected_marking.x, marking.y - expected_marking.y) < 1e-11
                && std::hypot(pad_position.x - 40.8433, pad_position.y + 12.3457) < 1e-11,
                "saved board coordinates and the fixed marking stay at the authored positions");
            const auto next = pcb::write_asc(reopened);
            require(next == bytes, "the compensated ASC frame is byte-stable on repeat saves");
        }
    }
}

void equivalent_asc_footprint_frame_keeps_its_origin() {
    auto document = pcb::new_document();
    const auto board = document.root().child("Board");
    auto placed = board.child("Components").add("Component", pcb::new_component(u"Diode", u"D1"));
    placed.update({{"X", 40.8433}, {"Y", -12.3457}, {"RefDes_SilkAlign", std::int64_t{8}},
                   {"RefDes_SilkX", 1.125}, {"RefDes_SilkY", .25}});
    auto pattern = placed.child("Pattern");
    pattern.set("OriginX", .6234);
    auto pad = pattern.child("Pads").add("Pad", pcb::new_pad(u"1"));
    pad.update({{"PadWidth_New", 2.}, {"PadHeight_New", 2.}, {"SurfacePad", true}});
    const auto line = pattern.child("Shapes").add("Shape", pcb::new_pattern_drawing(1));
    auto points = line.child("Points_New");
    (void)points.add("pt", {"Point", {{"X", -2.97685368}, {"Y", -.75}}, {}});
    (void)points.add("pt", {"Point", {{"X", 2.97685368}, {"Y", .75}}, {}});
    ConversionReport report;
    const auto options = pcb::AscOutputContext{.diagnostics = {&report}};
    const auto frame_reported = [&] {
        return std::ranges::any_of(report.notices, [](const auto& notice) { return notice.rule == "asc-footprint-frame"; });
    };
    const auto saved = pcb::write_asc(document, options);
    require(saved.find(u"(OriginX 0.6234)") != std::u16string::npos && !frame_reported(),
        "exact ASC grid translation keeps the authored footprint origin");
    const auto reopened = pcb::read_asc(saved);
    const auto current = reopened.root().child("Board").child("Components").child("Component");
    const auto footprint = current.child("Pattern");
    const auto vertex = footprint.child("Shapes").child("Shape").child("Points_New").child("pt");
    require(current.number("X") == 40.8433 && current.number("Y") == -12.3457
            && current.number("RefDes_SilkX") == 1.125 && current.number("RefDes_SilkY") == .25
            && footprint.child("Pads").child("Pad").number("X") == 0.
            && vertex.number("X") == -2.9769,
        "the retained origin preserves the placed pad, fixed marking and nearest drawing coordinates");
    const auto repeated = pcb::write_asc(reopened, options);
    require(repeated.find(u"(OriginX 0.6234)") != std::u16string::npos && !frame_reported(),
        "the equivalent ASC frame stays fixed after reopening");

    placed.set("Angle", .3713);
    (void)pcb::write_asc(document, options);
    require(frame_reported(), "a rotated displacement off the board grid still uses the compensated frame");

    report.notices.clear();
    placed.set("Angle", 0.);
    pattern.set("OriginX", .0001);
    points.child("pt").set("X", -.00015);
    (void)pcb::write_asc(document, options);
    require(frame_reported(), "moving a rounding midpoint across ticks can change the saved geometry");
}

void asc_rebase_compensates_at_the_written_angle() {
    auto document = pcb::new_document();
    const auto board = document.root().child("Board");
    auto placed = board.child("Components").add("Component", pcb::new_component(u"Connector", u"J1"));
    placed.update({{"X", -308.61}, {"Y", -671.34}, {"Angle", std::numbers::pi}});
    auto footprint = placed.child("Pattern");
    footprint.set("OriginY", -8.4);
    auto pad = footprint.child("Pads").add("Pad", pcb::new_pad(u"1"));
    pad.update({{"PadWidth_New", 2.}, {"PadHeight_New", 2.}, {"SurfacePad", true}});
    auto line = footprint.child("Shapes").add("Shape", pcb::new_pattern_drawing(1));
    auto points = line.child("Points_New");
    (void)points.add("pt", {"Point", {{"X", -1.00014}, {"Y", -1.}}, {}});
    (void)points.add("pt", {"Point", {{"X", 1.00014}, {"Y", 1.}}, {}});

    const auto saved = pcb::write_asc(document);
    const auto reopened = pcb::read_asc(saved);
    const auto current = reopened.root().child("Board").child("Components").child("Component");
    require(saved.find(u"(OriginY 0)") != saved.npos && current.number("Angle") == 3.1416
        && std::abs(current.number("X") - placed.number("X")) < .00005
        && std::abs(current.number("Y") - placed.number("Y")) < .00005,
        "rebasing uses the rounded ASC angle and preserves the pivot within half a coordinate tick");
    const auto second = pcb::write_asc(reopened);
    const auto repeated = pcb::read_asc(second);
    const auto next = repeated.root().child("Board").child("Components").child("Component");
    require(next.number("X") == current.number("X") && next.number("Y") == current.number("Y")
        && pcb::write_asc(repeated) == second, "rebasing at the stored angle adds no repeated displacement");
}

void centered_arc_preserves_the_saved_placement_grid() {
    auto document = pcb::new_document();
    auto components = document.root().child("Board").child("Components");
    auto placed = components.add("Component", pcb::new_component(u"Arc control", u"J1"));
    placed.update({{"X", 35.74}, {"Y", 19.8675}, {"Angle", .2631}});
    auto pattern = placed.child("Pattern");
    pattern.update({{"OriginX", -.13}, {"OriginY", .15}});
    auto pads = pattern.child("Pads");
    for (const auto& [number, x] : {std::pair{u"1", -.4}, std::pair{u"2", .65}}) {
        auto pad = pads.add("Pad", pcb::new_pad(number, u"", x, .2734));
        pad.update({{"PadWidth_New", .3}, {"PadHeight_New", .3}, {"SurfacePad", true}});
    }
    auto drawing = pattern.child("Shapes").add("Shape", pcb::new_pattern_drawing(6));
    auto vertices = drawing.child("Points_New");
    for (const auto& [x, y] : {geometry::Point{-2., -1.}, geometry::Point{.005, 1.}, geometry::Point{2., -1.}})
        (void)vertices.add("pt", {"Point", {{"X", x}, {"Y", y}}, {}});

    const auto world_anchors = [](const Document& board) {
        const auto component = board.root().child("Board").child("Components").child("Component");
        const auto footprint = component.child("Pattern");
        const geometry::Point pivot{component.number("X"), component.number("Y")};
        const auto transform = [&](double x, double y) {
            return geometry::transform({x, y}, pivot, component.number("Angle"));
        };
        std::vector points{transform(footprint.number("OriginX"), footprint.number("OriginY"))};
        for (const auto& pad : footprint.child("Pads").children("Pad"))
            points.push_back(transform(pad.number("X"), pad.number("Y")));
        for (const auto& vertex : footprint.child("Shapes").child("Shape").child("Points_New").children("pt"))
            points.push_back(transform(vertex.number("X"), vertex.number("Y")));
        return points;
    };
    const auto authored = world_anchors(document);
    const auto unchanged = [&](const Document& board) {
        const auto actual = world_anchors(board);
        return actual.size() == authored.size() && std::ranges::equal(actual, authored, [](auto a, auto b) {
            return std::abs(a.x - b.x) < 1e-12 && std::abs(a.y - b.y) < 1e-12;
        });
    };

    const auto first_asc = pcb::read_asc(pcb::write_asc(document));
    require(unchanged(first_asc), "the first ASC keeps the authored board anchors");
    const auto centered = first_asc.root().child("Board").child("Components").child("Component");
    require(centered.number("Y") != placed.number("Y"), "the test exercises an off-grid centered pivot");
    const auto second_asc = pcb::write_asc(first_asc);
    const auto reopened_asc = pcb::read_asc(second_asc);
    require(unchanged(reopened_asc) && pcb::write_asc(reopened_asc) == second_asc,
        "ASC restores the original grid and keeps every board anchor on repeated save");

    const auto first_xml = pcb::read_dipxml(pcb::write_dipxml(document));
    const auto binary = pcb::write_dip(first_xml);
    const auto reopened_binary = pcb::read_dip(binary);
    require(unchanged(reopened_binary) && pcb::write_dip(reopened_binary) == binary,
        "DIP also recovers the grid after a centered text import");
    const auto second_xml = pcb::read_dipxml(pcb::write_dipxml(reopened_binary));
    require(unchanged(second_xml), "returning to XML preserves the same pad centres, vertices and origin");
}

void placed_captions_are_generated_on_asc_export() {
    auto document = pcb::new_document();
    const auto board = document.root().child("Board");
    auto component = board.child("Components").add("Component", pcb::new_component(u"Connector", u"J1"));
    component.update({{"RefDes_SilkShow", std::int64_t{1}}, {"RefDes_SilkAlign", std::int64_t{8}},
                      {"RefDes_SilkX", 1.25}, {"RefDes_SilkY", -2.}, {"RefDes_SilkAngle", .375}});
    const auto pattern = component.child("Pattern");
    auto pad = pattern.child("Pads").add("Pad", pcb::new_pad(u"1"));
    pad.update({{"SurfacePad", true}, {"PadWidth_New", 2.}, {"PadHeight_New", 2.}});
    const auto ascii = pcb::write_asc(document);
    const auto saved = pcb::read_asc(ascii);
    const auto check_caption = [](const Document& model, double x = 1.25, bool generated = true) {
        const auto placed = model.root().child("Board").child("Components").child("Component");
        const auto shapes = placed.child("Pattern").child("Shapes");
        const auto caption = shapes.child("Shape");
        const auto point = caption.child("Points_New").child("pt");
        require(shapes.child_count("Shape") == 1 && caption.boolean("MarkingGenerated") == generated && caption.integer("TextShow") == 2
            && caption.child("TextLine").child("pt").text("Text") == u"J1"
            && point.number("X") == x && point.number("Y") == -2. && caption.number("TextAngle") == .375,
            "ASC keeps one calculated designator at its saved anchor");
    };
    check_caption(saved);
    check_caption(pcb::read_asc(pcb::write_asc(saved)));
    const auto replace = [](std::u16string text, std::u16string_view from, std::u16string_view to) {
        const auto start = text.find(from);
        require(start != std::u16string::npos, "the marking fixture contains the field to edit");
        text.replace(start, from.size(), to);
        return text;
    };
    const auto changed_point = replace(ascii, u"(pt 1.25 -2)", u"(pt 1.75 -2)");
    ConversionReport report;
    check_caption(pcb::read_asc(changed_point, {.diagnostics = Diagnostics{&report}}));
    require(std::ranges::any_of(report.notices, [](const auto& note) {
        return note.rule == "pcb-generated-refdes-position" && note.severity == Severity::info;
    }), "ASC reports a stale generated designator position as rebuilt geometry");
    const auto changed_setting = replace(ascii, u"(RefDes_SilkX 1.25)", u"(RefDes_SilkX 1.75)");
    check_caption(pcb::read_asc(changed_setting), 1.75);
    const auto authored = replace(changed_point, u"(Marking_Generated \"Y\")", u"(Marking_Generated \"N\")");
    const auto independent = pcb::read_asc(authored);
    check_caption(independent, 1.75, false);
    auto moved = pcb::read_asc(ascii);
    moved.root().child("Board").child("Components").child("Component").set("RefDes_SilkX", 1.75);
    auto aligned = moved.clone();
    aligned.root().child("Board").child("Components").child("Component").child("Pattern")
        .child("Shapes").child("Shape").child("Points_New").child("pt").set("X", 1.75);
    const auto reported_export = [](const ConversionReport& conversion) {
        return std::ranges::any_of(conversion.notices, [](const auto& note) {
            return note.rule == "pcb-generated-refdes-position" && note.severity == Severity::info
                && note.operation == Operation::export_ && note.paths.size() == 1;
        });
    };
    report.notices.clear();
    const auto moved_asc = pcb::write_asc(moved, {.diagnostics = Diagnostics{&report}});
    require(moved_asc == pcb::write_asc(aligned) && reported_export(report),
        "ASC writes the edited anchor in both fields on the first save");
    check_caption(pcb::read_asc(moved_asc), 1.75);
    for (const auto version : {54, 62}) {
        report.notices.clear();
        const auto moved_dip = pcb::write_dip(moved, {.version = version, .diagnostics = Diagnostics{&report}});
        require(moved_dip == pcb::write_dip(aligned, {.version = version}) && reported_export(report),
            "DIP writes the edited anchor in the compatibility body and current geometry");
        check_caption(pcb::read_dip(moved_dip), 1.75);
        check_caption(pcb::read_dip(pcb::write_dip(independent, {.version = version})), 1.75, false);
    }
    check_caption(moved);
    require(pattern.child("Shapes").child_count("Shape") == 0, "ASC caption generation leaves the source intact");
}

void component_text_precedes_its_marking_settings() {
    auto document = pcb::new_document();
    auto placed = document.root().child("Board").child("Components")
        .add("Component", pcb::new_component(u"Connector", u"J1"));
    placed.child("Pattern").set("Name", std::u16string{u"Small footprint"});
    placed.update({{"Value", std::u16string{u"100n"}}, {"Manufacturer", std::u16string{u"Maker"}},
        {"Datasheet", std::u16string{u"Product document"}},
        {"Value_SilkShow", std::int64_t{1}}, {"Value_SilkAlign", std::int64_t{8}},
        {"Value_AssyShow", std::int64_t{1}}, {"Value_AssyAlign", std::int64_t{8}},
        {"Manufacturer_SilkShow", std::int64_t{1}}, {"Manufacturer_SilkAlign", std::int64_t{8}},
        {"Manufacturer_AssyShow", std::int64_t{1}}, {"Manufacturer_AssyAlign", std::int64_t{8}},
        {"Pattern_SilkShow", std::int64_t{1}}, {"Pattern_SilkAlign", std::int64_t{8}},
        {"Pattern_AssyShow", std::int64_t{1}}, {"Pattern_AssyAlign", std::int64_t{8}},
        {"Datasheet_SilkShow", std::int64_t{1}}, {"Datasheet_SilkAlign", std::int64_t{8}},
        {"Datasheet_AssyShow", std::int64_t{1}}, {"Datasheet_AssyAlign", std::int64_t{8}}});

    const auto ascii = pcb::write_asc(document);
    const auto before_markings = [&](std::u16string_view text, std::u16string_view silk, std::u16string_view assembly) {
        const auto property = ascii.find(text);
        const auto silk_setting = ascii.find(silk);
        const auto assembly_setting = ascii.find(assembly);
        return property != std::u16string::npos && silk_setting != std::u16string::npos
            && assembly_setting != std::u16string::npos && property < silk_setting && property < assembly_setting;
    };
    require(before_markings(u"(Value \"100n\")", u"(Value_SilkShow 1)", u"(Value_AssyShow 1)"),
        "ASC defines the component value before its silk and assembly marking settings");
    require(before_markings(u"(Manufacturer \"Maker\")", u"(Manufacturer_SilkShow 1)", u"(Manufacturer_AssyShow 1)"),
        "ASC defines the manufacturer before its silk and assembly marking settings");
    require(before_markings(u"(Pattern \"Small footprint\")", u"(Pattern_SilkShow 1)", u"(Pattern_AssyShow 1)"),
        "ASC defines the pattern name before its silk and assembly marking settings");
    require(before_markings(u"(Datasheet \"Product document\")", u"(Datasheet_SilkShow 1)", u"(Datasheet_AssyShow 1)"),
        "ASC defines the datasheet before its silk and assembly marking settings");

    const auto reopened = pcb::read_asc(ascii);
    const auto saved = reopened.root().child("Board").child("Components").child("Component");
    require(saved.text("Value") == u"100n" && saved.text("Manufacturer") == u"Maker"
        && saved.text("Datasheet") == u"Product document" && saved.child("Pattern").text("Name") == u"Small footprint"
        && saved.integer("Value_SilkAlign") == 8 && saved.integer("Value_AssyAlign") == 8
        && saved.integer("Manufacturer_SilkAlign") == 8 && saved.integer("Manufacturer_AssyAlign") == 8
        && saved.integer("Pattern_SilkAlign") == 8 && saved.integer("Pattern_AssyAlign") == 8
        && saved.integer("Datasheet_SilkAlign") == 8 && saved.integer("Datasheet_AssyAlign") == 8,
        "ASC retains the named text and both marking alignments on reopen");
    const auto second = pcb::write_asc(reopened);
    require(pcb::write_asc(pcb::read_asc(second)) == second, "the reopened board stays stable on subsequent saves");
}

void fixed_reference_markings_follow_the_read_footprint() {
    auto document = pcb::new_document();
    auto board = document.root().child("Board");
    board.set("RefDes_Global_SilkAlign", std::int64_t{2});
    auto component = board.child("Components").add("Component", pcb::new_component(u"Connector", u"J1"));
    component.update({{"RefDes_SilkShow", std::int64_t{1}}, {"RefDes_SilkAlign", std::int64_t{0}}});
    auto pad = component.child("Pattern").child("Pads").add("Pad", pcb::new_pad(u"1"));
    pad.update({{"SurfacePad", true}, {"PadWidth_New", 4.}, {"PadHeight_New", 2.5}});

    const auto replace = [](std::u16string text, std::u16string_view from, std::u16string_view to) {
        const auto start = text.find(from);
        require(start != text.npos, "the footprint marking fixture contains the field to edit");
        text.replace(start, from.size(), to);
        return text;
    };
    const auto caption = [](const Document& model) {
        return model.root().child("Board").child("Components").child("Component").child("Pattern")
            .child("Shapes").child("Shape");
    };
    const auto read_point = [&](const Document& model) {
        const auto point = caption(model).child("Points_New").child("pt");
        return geometry::Point{point.number("X"), point.number("Y")};
    };
    const auto original = pcb::write_asc(document);
    const auto displaced = replace(original, u"(pt 0 -1.25)", u"(pt 0.125 -1.5)");
    ConversionReport report;
    const auto repaired = pcb::read_asc(displaced, {.diagnostics = Diagnostics{&report}});
    require(read_point(repaired) == geometry::Point{0., -1.25} && caption(repaired).boolean("MarkingGenerated"),
        "ASC restores the generated designator to the inherited upper edge");
    require(std::ranges::any_of(report.notices, [&](const auto& note) {
        return note.rule == "pcb-generated-refdes-edge-position" && note.operation == Operation::import_
            && note.severity == Severity::info && note.paths == std::vector{caption(repaired).path()};
    }), "ASC reports a rebuilt reference marking anchor");
    const auto authored = pcb::read_asc(replace(displaced, u"(Marking_Generated \"Y\")", u"(Marking_Generated \"N\")"));
    require(read_point(authored) == geometry::Point{.125, -1.5} && !caption(authored).boolean("MarkingGenerated"),
        "an authored marking retains its independent position");
    const auto first_asc = pcb::write_asc(repaired);
    require(pcb::write_asc(pcb::read_asc(first_asc)) == first_asc, "the restored ASC marking stays stable");
    const auto binary = pcb::write_dip(repaired, {.version = 62});
    const auto reopened = pcb::read_dip(binary);
    require(read_point(reopened) == geometry::Point{0., -1.25}
        && pcb::write_dip(reopened, {.version = 62}) == binary, "the restored marking stays stable in DIP");
}

void empty_copper_layers_are_initialized_for_asc_export() {
    const auto source = pcb::read_asc(uR"asc((Source "DipTrace-PCBN" 53) (Units "mm") (Board (Layers)))asc");
    const auto board = source.root().child("Board");
    ConversionReport report;
    pcb::AscOutputContext output;
    output.diagnostics.report = &report;
    const auto data = pcb::write_asc(source, output);
    const auto reopened = pcb::read_asc(data);
    const auto layers = reopened.root().child("Board").child("Layers");
    require(board.child("Layers").child_count("Layer") == 0, "Layer initialization must only affect the ASC projection");
    require(layers.child_count("Layer") == 2 && layers.child("Layer").text("Name") == u"Top"
        && layers.child("Layer", 1).text("Name") == u"Bottom", "PCB ASC includes two initial layers");
    require(std::ranges::any_of(report.notices, [](const auto& note) {
        return note.rule == "pcb-default-copper-layers" && note.severity == Severity::info;
    }), "ASC reports the reconstructed layer stack as information");
}
} // namespace

int main() {
    try {
        board_resources();
        document_settings();
        differential_class_routing_fallback();
        conventions_and_errors();
        placed_components();
        placement_frames_stay_fixed();
        equivalent_asc_footprint_frame_keeps_its_origin();
        asc_rebase_compensates_at_the_written_angle();
        centered_arc_preserves_the_saved_placement_grid();
        placed_captions_are_generated_on_asc_export();
        component_text_precedes_its_marking_settings();
        fixed_reference_markings_follow_the_read_footprint();
        empty_copper_layers_are_initialized_for_asc_export();
        differential_pairs();
        board_drawings();
        copper_pours();
        board_dimensions();
        board_tables();
        length_policies();
        cache_directory();
        cache_definitions();
        std::cout << "Native PCB ASC board resources and rule checks passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
