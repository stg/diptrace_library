#include "pcb_asc_routes.hpp"
#include "pcb_asc_settings.hpp"

#include "asc_field_output.hpp"
#include "pcb_dip_encoder.hpp"
#include "pcb_dip_wire.hpp"
#include "pcb_graphic_geometry.hpp"
#include "pcb_import.hpp"
#include "pcb_import_checks.hpp"
#include "pcb_markings.hpp"
#include "pcb_static_via.hpp"
#include "xml_catalog_output.hpp"

#include <diptrace/detail/numeric.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <tuple>

namespace diptrace::detail {
namespace {
#include "generated/pcb_asc_revisions.inc"
namespace settings = pcb_asc_settings;

bool check_target_would_rebind(const Record& board, const PcbOutputOrder& order, const PcbCheckOutput& endpoint,
        const std::optional<Record>& scope) {
    const auto [object, member, point, extended] = endpoint.keys;
    const auto at = [](const Record& owner, std::string_view collection, std::string_view kind, std::int64_t index) {
        if (!owner.valid() || index < 0 || !owner.child_count(collection)) return Record{};
        const auto rows = owner.child(collection);
        return static_cast<std::uint64_t>(index) < rows.child_count(kind) ? rows.child(kind, static_cast<std::size_t>(index)) : Record{};
    };
    const auto changed_scope = [&](const Record& owner) { return owner.valid() && (!scope || owner != *scope); };
    switch (pcb_check_domain(pcb_check_from_file(endpoint.type))) {
    case PcbCheckDomain::trace: {
        const auto net = at(board, "Nets", "Net", object);
        const auto trace = at(net, "Traces", "Trace", member);
        return trace.valid() ? point < 0 || at(trace, "Points", "Point", point).valid() || changed_scope(trace)
                             : changed_scope(net);
    }
    case PcbCheckDomain::outline: return point < 0 || at(board, "Points", "pt", point).valid();
    case PcbCheckDomain::drawing:
        return extended < 0 ? at(board, "Shapes", "Shape", object).valid() : at(board, "Components", "Component", extended).valid();
    case PcbCheckDomain::pour: return at(board, "CopperPours", "CopperPour", object).valid();
    case PcbCheckDomain::center: {
        const auto pair = at(board, "DifferentialPairs", "DifferentialPair", object);
        const auto segment = at(pair, "Segments", "Segment", member);
        return segment.valid() ? at(segment, "CenterPoints", "CenterPoint", point).valid() || changed_scope(segment)
                               : changed_scope(pair);
    }
    case PcbCheckDomain::teardrop:
        // ASC writes a teardrop collection for every exported net. An absent
        // member in a known collection is also detached on load.
        return at(board, "Nets", "Net", object).valid();
    case PcbCheckDomain::length: {
        const auto& classes = order.length_classes();
        if (object < 0) return false;
        if (static_cast<std::uint64_t>(object) < classes.size()) {
            const auto& owner = classes[static_cast<std::size_t>(object)];
            if (!owner.child_count("LengthResults")) return true; // The active class emits an empty result set.
            const auto results = owner.child("LengthResults");
            return at(results, "Rules", "Rule", member).valid() || changed_scope(results);
        }
        const auto policy = at(board, "LengthRules", "LengthRule", object - static_cast<std::int64_t>(classes.size()));
        return at(policy, "Rules", "Rule", member).valid() || changed_scope(policy);
    }
    default: return false;
    }
}

void check_sections(const Record& row, std::initializer_list<std::string_view> handled) {
    for (const auto& child : row.children()) {
        if (std::ranges::find(handled, child.kind()) != handled.end()) continue;
        if (child.child_count() || !child.field_names().empty())
            throw std::invalid_argument("populated PCB ASC section needs a mapping at " + child.path());
    }
}

class Output : pcb_asc::RoutingOutput {
public:
    Output(const pcb::AscOutputContext& context, std::ostream* stream)
        : RoutingOutput(context.encoding, context.diagnostics, stream), options_(context),
          legacy_picture_files_(context.legacy_picture_files) {}
    std::u16string encode(const Document&, int version);

private:
    void copper(const Record&);
    void resources(const Record&);
    void layer_stack(const Record&);
    void library_cache(const Record&);
    void layout(const Record&);
    void groups(const Record&);
    void panel(const Record&);
    void markings(const Record&);
    void document_settings(const Record&, const Record&, const PcbOutputOrder&, LengthUnit);
    void design_rule_tables(const Record&, const PcbOutputOrder&);
    void classes(const Record&, const PcbOutputOrder&);
    void matrix(const Record&, const PcbOutputOrder&);
    void nets(const Record&, const PcbOutputOrder&);
    void length_rules(const Record&, const PcbOutputOrder&);
    void design_checks(const Record&, const PcbOutputOrder&);
    void length_policy(const Record&, std::string_view saved_kind, const PcbOutputOrder&, bool class_policy = false);
    void drawings(const Record&);
    void drawing_vector(const Record&);
    void pours(const Record&);
    void dimensions(const Record&);
    void tables(const Record&);
    void table_grid(const Record&);
    void table_update(const Record&, std::size_t variant_count);
    void table_rows(const Record&, std::size_t component_count);
    void document_graphic_layer_link(const Record&, std::size_t non_signal_count);
    void fill_lines(const Record&, std::string_view name, bool spokes);
    void board_vertices(const Record&, std::string_view kind = "pt", bool bounding_box = false);
    void optional_fields(const Record&, std::initializer_list<std::string_view>);
    void mapped(const Record&, std::span<const settings::FieldName>);
    const pcb::AscOutputContext& options_;
    std::span<const std::u16string> legacy_picture_files_;
};

void Output::optional_fields(const Record& row, std::initializer_list<std::string_view> names) {
    for (const auto name : names) if (row.has(name)) field(row, name);
}

void Output::mapped(const Record& row, std::span<const settings::FieldName> names) {
    if (!row.valid()) return;
    for (const auto& [model, saved] : names) {
        if (model == "ProjectDir" && options_.project_dir)
            value(unicode::to_utf8(saved), *options_.project_dir, row);
        else if (row.has(model)) field(row, unicode::to_utf8(saved), model);
    }
}

std::u16string Output::encode(const Document& document, int version) {
    if (document.schema() != pcb::schema()) throw std::invalid_argument("PCB ASC requires a PCB document");
    document.validate();
    const auto root = document.root(), board = root.child("Board");
    check_sections(board, {"Points", "Layers", "NonSignals", "ViaStyles", "NetClasses", "ClassClearances", "Nets", "LayerStackItems",
        "Components", "Groups", "HierarchySheets", "Panel", "Settings", "SheetSettings", "DRC", "ConnectivityCheck",
        "Userfields_Global", "AssemblyVariants", "Ratlines", "DifferentialPairs", "RemovedDifferentialPairs", "Shapes", "CopperPours",
        "Dimensions", "Tables", "MainLengthRule", "LengthRules", "DesignErrors", "LastDRC", "ProjectLibs_Folders",
        "ProjectLibs_Libs", "DesignCache_Links", "CacheLib"});
    for (const auto name : board.field_names()) {
        constexpr std::string_view handled[]{"LayerStackName", "DefaultClass", "DesignCache_Count", "CompFontMono",
            "SchemNetClasses", "ShieldGroup"};
        const auto is_marking = [&] {
            for (const auto label : pcb_marking_labels) for (const auto side : pcb_marking_sides) {
                const auto prefix = pcb_marking_prefix(label, "_Global_", side);
                if (name == prefix + "Show" || name == prefix + "Align") return true;
            }
            return false;
        };
        const auto is_board_field = [name](auto fields) {
            return std::ranges::find(fields, name, &settings::FieldName::model) != fields.end();
        };
        if (std::ranges::find(handled, name) == std::end(handled) &&
            !std::ranges::any_of(settings::board, is_board_field) &&
            std::ranges::find(settings::project_library_header, name, &settings::FieldName::model) == std::end(settings::project_library_header) &&
            std::ranges::find(settings::project_library_sort, name, &settings::FieldName::model) == std::end(settings::project_library_sort) &&
            !is_marking() && !std::holds_alternative<Null>(board.get(name)))
            throw std::invalid_argument("PCB ASC board field needs a mapping: " + std::string(name));
    }
    begin("Source"); out.text(u"DipTrace-PCBN"); out.integer(version); out.end();
    const auto units = options_.units.value_or(length_unit(unicode::to_utf8(root.text("Units"))));
    if (options_.units) {
        const auto name = unit_name(units);
        value("Units", std::u16string(name.begin(), name.end()), root);
    } else field(root, "Units");
    begin("Scale"); out.number_four_decimals(optional_number(root, "Scale", 100.), true); out.end();
    for (const auto name : {"Xpos", "Ypos"}) if (root.has(name)) {
        const auto actual = root.number(name), rounded = round_integral(actual);
        value(name, rounded, root);
        if (actual != rounded) notices.add("viewport-position", "PCB ASC rounds the canvas position to whole units.", root,
            "Design coordinates are unchanged.", Severity::info);
    }
    begin("Board");
    mapped(board, settings::board_enabled);
    layout(board);
    panel(board);
    mapped(board, settings::board_project);
    if (board.child_count("SheetSettings")) mapped(board.child("SheetSettings"), settings::sheet_size);
    mapped(board, settings::board_marking_defaults);
    markings(board);
    mapped(board, settings::board_net_lock);
    copper(board);
    resources(board);
    const PcbOutputOrder order(board);
    classes(board, order);
    mapped(board, settings::board_class_matrix);
    matrix(board, order);
    pairs(board, order, false);
    pairs(board, order, true);
    design_checks(board, order);
    layer_stack(board);
    length_rules(board, order);
    placements(board, options_.text_layout.get());
    // PCB Layout reads Connections before Nets.
    ratlines(board);
    nets(board, order);
    drawings(board);
    // PCB Layout uses this section order to read copper pours.
    groups(board);
    pours(board);
    tables(board);
    dimensions(board);
    document_settings(root, board, order, units);
    library_cache(board);
    out.end();
    return finish_output();
}

void Output::library_cache(const Record& board) {
    // PCB Layout reads the project-library header and sort flag around the path lists.
    mapped(board, settings::project_library_header);
    for (const auto& [collection, name, variable] : {std::tuple{"ProjectLibs_Folders", "Folder", "Folder_Variable"},
            {"ProjectLibs_Libs", "Lib", "Lib_Variable"}}) {
        if (!board.child_count(collection)) continue;
        const auto rows = pcb_children(board, collection, name);
        begin(collection); count(rows.size());
        for (const auto& path : rows) {
            field(path, name, "Path");
            value(variable, path.get("VariablePath", u""), path);
        }
        out.end_section();
    }
    mapped(board, settings::project_library_sort);
    const auto cache = board.child_count("CacheLib") ? board.child("CacheLib") : Record{};
    const auto slots = pcb_children(cache, "Slots", "Slot");
    if (board.child_count("DesignCache_Links")) {
        const auto links = pcb_children(board, "DesignCache_Links", "Link");
        if (!links.empty() && (!cache.valid() || !cache.child_count("Slots")))
            throw ReferenceError("PCB ASC requires a library slot collection for active selections.");
        field(board, "DesignCache_Count");
        begin("DesignCache_Links"); count(links.size());
        for (const auto& link : links) {
            const auto saved = link.integer("SlotIndex");
            if (std::holds_alternative<UnresolvedReference>(link.get("Slot"))) {
                if (saved >= 0 && static_cast<std::uint64_t>(saved) < slots.size())
                    throw ReferenceError("PCB ASC might bind an unavailable cache link to an unrelated slot.");
                notices.add("unresolved-design-cache-slot", "Retained an unavailable active cache slot selection.", link,
                    "Assign a current slot to repair the link.");
            }
            value("Link", saved, link);
        }
        out.end_section();
    }
    if (!cache.valid()) return;

    begin("CacheLib");
    record_prefix = "cl_";
    categories(cache);
    const auto folders = pcb_children(cache, "Subfolders", "Folder");
    begin("Subfolders"); count(folders.size());
    for (const auto& folder : folders) field(folder, "Subfolder", "Name");
    out.end_section();
    const auto catalogue = cache.child_count("PatternCategories") ? cache.child("PatternCategories") : Record{};
    const bool check_catalogue = options_.diagnostics.report && catalogue.valid() && catalogue.child_count("Category");
    std::vector<Record> classified_footprints;
    begin("Components");
    for (const auto& slot : slots) {
        const auto footprint = cached_component(slot);
        if (check_catalogue && footprint.valid()) classified_footprints.push_back(footprint);
    }
    out.end();
    out.begin("Design_Cache_Specific");
    for (const auto& slot : slots) {
        begin("pt");
        text_value(slot.text("LibPath"), slot);
        text_value(std::get<std::u16string>(slot.get("VariablePath", u"")), slot);
        out.end();
    }
    out.end();
    record_prefix = {};
    out.end();
    for (const auto name : {"Patterns", "PadStyles"})
        if (cache.child_count(name) && cache.child(name).child_count())
            notices.add("independent-library-definitions", "PCB ASC omits independent library catalogue entries.", cache.child(name), {});
    if (check_catalogue) {
        for (const auto& row : pcb_children(board, "Components", "Component"))
            classified_footprints.push_back(row.child("Pattern"));
        if (reconstructs_pattern_catalogue(catalogue, classified_footprints, options_.encoding))
            notices.add("reconstructed-pattern-catalogue", "The pattern catalogue can be rebuilt from footprint classifications.",
                catalogue, "The category names, keys and order are retained.", Severity::info);
        else notices.add("independent-library-definitions", "PCB ASC omits independent library catalogue entries.", catalogue, {});
    }
}

void Output::design_checks(const Record& board, const PcbOutputOrder& order) {
    if (board.child_count("LastDRC")) {
        const auto previous = board.child("LastDRC");
        const bool same = board.child_count("DRC") && equal_pcb_drc_profiles(board.child("DRC"), previous, order);
        notices.add("last-design-rules", same ? "PCB ASC omits previous check rules identical to the current rules."
            : "PCB ASC omits the last-used design-rule snapshot.", previous,
            "Current rules and supplied measurements are expressible in ASC.", same ? Severity::info : Severity::warning);
    }
    if (!board.child_count("DesignErrors")) return;
    const Diagnostics quiet_diagnostics;
    const ExportNotices quiet(quiet_diagnostics, "asc");
    begin("DesignErrors");
    for (const auto& row : pcb_children(board, "DesignErrors", "DesignError")) {
        begin("DesignError");
        value("Enabled", optional_boolean(row, "Enabled", true), row);
        optional_fields(row, {"X", "Y", "Value", "Rule", "Type", "RuleType"});
        const auto rule_layer = row.integer("RuleLay");
        if (std::holds_alternative<UnresolvedReference>(row.get("RuleLayer"))) {
            if (rule_layer >= 0 && static_cast<std::uint64_t>(rule_layer) < order.layers().size())
                throw ReferenceError("PCB ASC check rule layer would resolve to a different layer at " + row.path());
            notices.add("unresolved-design-error-layer", "Retained the unavailable check rule layer.", row,
                "Assign a current layer to repair the check selection.");
        }
        value("RuleLayer", rule_layer, row);
        for (const std::string side : {"1", "2"}) {
            const bool unresolved = std::holds_alternative<UnresolvedReference>(row.get("Target" + side));
            auto endpoint = pcb_check_output(row, side == "1", order, unresolved ? quiet : notices, PcbCheckEncoding::binary);
            if (unresolved) {
                if (check_target_would_rebind(board, order, endpoint, row.target("TargetScope" + side))) {
                    endpoint.keys.fill(-1);
                    if (endpoint.type == 1) endpoint.type = -1;
                    notices.add("check-target-selector-collision", "Wrote a check measurement with its conflicting target detached.", row,
                        "Repair the source target before exporting to retain an attachment.");
                } else {
                    (void)pcb_check_output(row, side == "1", order, notices, PcbCheckEncoding::binary);
                }
            }
            value("ObjectType" + side, endpoint.type, row);
            std::size_t i = 0;
            for (const auto name : {"Object", "SubObject", "Point", "ExtObject"}) value(name + side, endpoint.keys[i++], row);
            const auto name = "NetClass" + side;
            std::int64_t selected;
            if (std::holds_alternative<UnresolvedReference>(row.get(name))) {
                selected = row.integer("ObjectNetClass" + side);
                if (selected >= 0 && static_cast<std::uint64_t>(selected) < order.classes().size())
                    throw ReferenceError("PCB ASC check class would resolve to a different class at " + row.path());
                notices.add("unresolved-design-error-class", "Retained the unavailable check class.", row,
                    "Assign a current class to repair the check selection.");
            } else selected = order.class_number(row.target(name));
            value("ObjectNetClass" + side, selected, row);
        }
        const auto mask = pcb_check_layer_mask(row, order.layers().size(), notices);
        begin("Layers"); count(mask.size());
        for (const bool active : mask) value("pt", active, row);
        out.end();
        out.end();
    }
    out.end();
}

void Output::length_policy(const Record& policy, std::string_view saved_kind, const PcbOutputOrder& order, bool class_policy) {
    const auto results = class_policy ? (policy.child_count("LengthResults") ? policy.child("LengthResults") : Record{}) : policy;
    const auto net_class = class_policy ? std::optional{policy} :
        saved_kind == "MainLengthRule" ? policy.target("Class") : std::nullopt;
    const bool any_error = results.valid() && results.boolean("AnyError");
    begin(saved_kind);
    text_value(std::get<std::u16string>(policy.get("Name", u"")), policy);
    real(optional_number(policy, "FixedLength", -1.));
    real(optional_number(policy, class_policy ? "LengthDelta" : "Delta", 7.62));
    out.boolean(any_error);
    out.boolean(any_error);
    out.integer(order.class_number(net_class));
    out.integer(net_class ? 1 : 0);
    for (const auto& row : pcb_children(results, "Rules", "Rule")) {
        begin("pt");
        out.integer(row.integer("NetId"));
        for (const std::string suffix : {"1", "2"}) {
            out.integer(row.integer("ComponentIndex" + suffix));
            const auto pad = row.target("Pad" + suffix);
            out.integer(pad ? static_cast<std::int64_t>(pad->ordinal()) + 1 : -1);
        }
        real(row.number("Length"));
        out.boolean(row.boolean("Error"));
        out.end();
    }
    out.end_section();
}

void Output::length_rules(const Record& board, const PcbOutputOrder& order) {
    if (board.child_count("MainLengthRule")) length_policy(board.child("MainLengthRule"), "MainLengthRule", order);
    for (const auto& owner : order.classes())
        if (owner.child_count("LengthResults") && !optional_boolean(owner, "CheckLength", false))
            notices.add("obsolete-class-length-results", "Omitted calculated results for a class with length checks disabled.",
                owner.child("LengthResults"), "Results can be recalculated when checks are enabled.", Severity::info);
    const auto rules = pcb_children(board, "LengthRules", "LengthRule");
    if (!board.child_count("LengthRules") && order.length_classes().empty()) return;
    begin("LengthRules");
    for (const auto& owner : order.length_classes()) length_policy(owner, "LengthRule", order, true);
    for (const auto& policy : rules) length_policy(policy, "LengthRule", order);
    out.end();
}

void Output::drawings(const Record& board) {
    begin("Shapes");
    for (const auto& drawing : pcb_children(board, "Shapes", "Shape")) {
        const auto layer = optional_integer(drawing, "Layer", 0);
        const auto kind = optional_integer(drawing, "Type", 0);
        if ((layer == copper_drawing_layer || layer == custom_drawing_layer) && !drawing.target("LayerTarget"))
            throw ReferenceError("PCB ASC requires a board drawing's copper or custom layer at " + drawing.path());
        auto filename = std::get<std::u16string>(drawing.get("Picture_File", u""));
        const auto variable = std::get<std::u16string>(drawing.get("Picture_File_Variable", u""));
        auto bitmap = kind == 7 && filename.empty() && variable.empty()
            ? optional_integer(drawing, "BitmapIndex", -1) : -1;
        if (bitmap >= 0 && static_cast<std::uint64_t>(bitmap) < legacy_picture_files_.size() &&
                !legacy_picture_files_[static_cast<std::size_t>(bitmap)].empty()) {
            filename = legacy_picture_files_[static_cast<std::size_t>(bitmap)];
            bitmap = -1;
        }
        if (bitmap >= 0) notices.add("unresolved-picture-reference", "PCB ASC retained an unresolved companion picture reference.",
            drawing, "Supply a picture filename or a legacy picture table.");
        begin("Shape");
        value("Enabled", optional_boolean(drawing, "Enabled", false), drawing);
        optional_fields(drawing, {"Selected"});
        const auto orientation = round_integral(optional_number(drawing, "TextAngle", 0.) / (std::numbers::pi / 2.));
        if (orientation < -0x1p63 || orientation >= 0x1p63) throw std::invalid_argument("PCB ASC drawing orientation is out of range");
        value("Orientation", static_cast<std::int64_t>(orientation), drawing);
        optional_fields(drawing, {"AllLayers"});
        value("Type", layer, drawing);
        field(drawing, "Layer", "LayId");
        value("ShapeType", kind, drawing);
        optional_fields(drawing, {"FontSize"});
        value("BitmapIndex", std::max(bitmap, std::int64_t{-1}), drawing);
        field(drawing, "Group", "GroupId");
        optional_fields(drawing, {"Color", "BrushColor", "FontColor"});
        const auto lines = pcb_children(drawing, "TextLine", "pt");
        const bool padding = pcb_board_geometric_drawing(kind) && lines.size() == 1 && lines.front().text("Text").empty();
        value("Name", lines.empty() ? std::u16string{} : lines.front().text("Text"), drawing);
        if (drawing.has("PictureRaster")) field(drawing, "Picture_Raster", "PictureRaster");
        value("Picture_File", filename, drawing);
        value("Picture_File_Variable", variable, drawing);
        value("RasterIndex", std::int64_t{-1}, drawing);
        if (drawing.has("PictureTransparent")) field(drawing, "Picture_Transparent", "PictureTransparent");
        optional_fields(drawing, {"TextAngle", "TextHorz", "TextVert", "TextAlign", "LineSpacing"});
        begin("TextLines");
        if (padding) {
            notices.add("pcb-geometric-empty-line", "PCB ASC omits an empty drawing compatibility line.", drawing,
                "The geometric drawing remains available.", Severity::info);
        } else {
            for (const auto& line : lines) field(line, "TextLine", "Text");
        }
        out.end();
        optional_fields(drawing, {"Inverted"});
        if (drawing.has("PictureWidth")) field(drawing, "Picture_Width", "PictureWidth");
        if (drawing.has("PictureHeight")) field(drawing, "Picture_Height", "PictureHeight");
        if (drawing.has("PictureProportions")) field(drawing, "Picture_Proportions", "PictureProportions");
        drawing_vector(drawing);
        if (pcb_board_filled_drawing(kind)) {
            value("PenWidth", -1., drawing);
            if (optional_number(drawing, "PenWidth", -1.) != -1.)
                notices.add("pcb-filled-drawing-stroke", "Cleared a filled board drawing's unused stroke width.",
                    drawing, "Drawing geometry remains.", Severity::info);
        } else optional_fields(drawing, {"PenWidth"});
        board_vertices(drawing, "pt", pcb_board_box(kind));
        optional_fields(drawing, {"FontName", "Locked"});
        field(drawing, "NetNumber");
        optional_fields(drawing, {"VectorFont", "FontWidth", "FontScale"});
        field(drawing, "OldNumber", "Id");
        optional_fields(drawing, {"PanelExclude"});
        out.end();
        if (optional_integer(drawing, "ShieldGroup", -1) != -1 || optional_boolean(drawing, "PictureFlipped", false) ||
                optional_boolean(drawing, "FontMono", false))
            notices.add("board-drawing-options", "PCB ASC omits some drawing options.", drawing,
                "Non-default shield group, flip and monospaced font settings remain on the source drawing.");
    }
    out.end();
}

void Output::drawing_vector(const Record& drawing) {
    const auto vector = drawing.child_count("PictureVector") ? drawing.child("PictureVector") : Record{};
    value("Vector_Width", vector.valid() ? vector.number("Width") : 0., drawing);
    value("Vector_Height", vector.valid() ? vector.number("Height") : 0., drawing);
    begin("Vector_Polygons");
    if (vector.valid()) for (const auto& polygon : pcb_children(vector, "Polygons", "Polygon")) {
        begin("Vector_Polygon");
        board_vertices(polygon, "Item");
        out.end();
    }
    out.end();
}

void Output::board_vertices(const Record& owner, std::string_view kind, bool bounding_box) {
    begin("Points");
    const auto points = pcb_children(owner, "Points", kind);
    const auto location = [](const Record& point) { return geometry::Point{point.number("X"), point.number("Y")}; };
    const auto emit = [&](geometry::Point point) {
        begin("pt"); real(point.x); real(point.y); out.end();
    };
    if (bounding_box && points.size() == 2) {
        for (const auto corner : ordered_box(location(points.front()), location(points.back()))) emit(corner);
    } else {
        for (const auto& point : points) emit(location(point));
    }
    out.end();
}

void Output::fill_lines(const Record& fill, std::string_view name, bool spokes) {
    begin(name);
    for (const auto& line : pcb_children(fill, name, "Line")) {
        begin("pt");
        for (const auto coordinate : {"X1", "Y1", "X2", "Y2"}) real(line.number(coordinate));
        if (spokes) real(line.number("Width"));
        out.integer(line.integer("RegionId"));
        out.end();
    }
    out.end();
}

void Output::pours(const Record& board) {
    // PCB Layout also needs this section on boards that have project
    // libraries and no copper pours.
    const auto pours = pcb_children(board, "CopperPours", "CopperPour");
    begin("CopperPours");
    for (const auto& pour : pours) {
        if (!pour.target("Layer")) throw ReferenceError("PCB ASC requires a layer for each copper pour at " + pour.path());
        begin("CopperPour");
        value("Enabled", optional_boolean(pour, "Enabled", false), pour);
        optional_fields(pour, {"Selected", "Poured", "LineWidth", "Clearance"});
        const auto area = optional_number(pour, "MinimumArea", 0.);
        if (area < 0.) throw std::invalid_argument("PCB ASC minimum pour area must be nonnegative");
        value("MinimumArea", std::sqrt(area), pour);
        field(pour, "Group", "GroupId");
        field(pour, "Layer", "Lay");
        field(pour, "NetNumber", "NetId");
        board_vertices(pour);

        const auto fill = pour.child_count("Fill") ? pour.child("Fill") : Record{};
        const bool classified = fill.valid() && fill.child_count("Regions") != 0;
        if (fill.valid()) {
            fill_lines(fill, "Lines", false);
            begin("Polygons");
            for (const auto& polygon : pcb_children(fill, "Polygons", "Poly")) {
                begin("Poly");
                out.integer(polygon.integer("RegionId"));
                for (const auto& point : pcb_children(polygon, "Points", "pt")) {
                    begin("pt"); real(point.number("X")); real(point.number("Y")); out.end();
                }
                out.end();
            }
            out.end();
            if (!classified && ((fill.child_count("Lines") && fill.child("Lines").child_count()) ||
                    (fill.child_count("SpokeLine") && fill.child("SpokeLine").child_count()) ||
                    (fill.child_count("Polygons") && fill.child("Polygons").child_count())))
                notices.add("pour-regions-unavailable", "Calculated pour classification remains unavailable.", fill,
                    "The supplied fill geometry remains.", Severity::info);
            if (classified) for (const auto& group : fill.child("Regions").children("Region"))
                if (group.incoming().empty())
                    notices.add("unused-pour-regions", "PCB ASC omits region labels without member geometry.", group,
                        "Available classification and assigned labels are retained.");
        }
        optional_fields(pour, {"Type", "Spoke", "LineSpacing", "SpokeWidth"});
        if (fill.valid()) fill_lines(fill, "SpokeLine", true);
        optional_fields(pour, {"UseNetClearance", "Locked", "SnapToBoard", "BoardClearance",
            "IslandRegion", "IslandInternal", "IslandConnection"});
        field(pour, "OldNumber", "Id");
        optional_fields(pour, {"ViaDirect", "SMD_Separate", "SMD_Spoke", "SMD_SpokeWidth", "PanelExclude"});
        value("Regions_Counted", classified, pour);
        optional_fields(pour, {"Priority"});
        out.end();
        if (optional_integer(pour, "RatlineMode", 0) != 0 || optional_integer(pour, "ShieldGroup", -1) != -1 ||
                optional_integer(pour, "TraceShieldGroup", -1) != -1)
            notices.add("copper-pour-options", "PCB ASC omits some copper pour options.", pour,
                "Non-default ratline or shielding choices remain on the source pour.");
    }
    out.end_section();
}

void Output::dimensions(const Record& board) {
    const auto rows = pcb_children(board, "Dimensions", "Dimension");
    const auto layers = board.child_count("NonSignals") ? board.child("NonSignals").child_count("NonSignal") : 0;
    begin("Dimensions");
    for (const auto& row : rows) {
        begin("Dimension");
        optional_fields(row, {"Enabled", "Locked", "Type"});
        bool unresolved = false;
        for (const std::string side : {"1", "2"}) {
            const auto mode = row.integer("Connected" + side);
            value("Connected" + side, mode, row);
            field(row, "Object" + side);
            value("SubObject" + side, pcb_dimension_stream_member(row, side, mode), row);
            field(row, "Point" + side);
            unresolved |= std::holds_alternative<UnresolvedReference>(row.get("Attachment" + side));
        }
        optional_fields(row, {"Layer", "X1", "Y1", "X2", "Y2", "XD", "YD", "ArrowSize", "Units", "VectorFont",
            "FontName", "FontSize", "FontScale", "FontWidth", "ShowUnits", "Angle", "ExternalRadius", "PointerMode", "PointerText"});
        field(row, "Group", "GroupId");
        optional_fields(row, {"PanelExclude"});
        document_graphic_layer_link(row, layers);
        if (unresolved) notices.add("unresolved-dimension-attachment", "PCB ASC retained an unavailable dimension selector.", row,
            "Assign a current dimension target to repair the selection.");
        if (optional_boolean(row, "Selected", false))
            notices.add("dimension-selection", "PCB ASC omits the dimension selection state.", row, {}, Severity::info);
        if (optional_boolean(row, "FontMono", false))
            notices.add("dimension-font-monospace", "PCB ASC omits the monospaced dimension font setting.", row, {});
        out.end();
    }
    out.end();
}

void Output::document_graphic_layer_link(const Record& row, std::size_t layers) {
    const auto saved = row.integer("NonSignal");
    if (std::holds_alternative<UnresolvedReference>(row.get("NonSignalLayer"))) {
        if (saved >= 0 && static_cast<std::uint64_t>(saved) < layers)
            throw ReferenceError("PCB ASC custom layer selector would resolve to a different layer at " + row.path());
        notices.add("unresolved-non-signal-layer", "PCB ASC retained an unavailable remembered custom layer.", row,
            "Assign NonSignalLayer to repair the selection.");
    }
    value("NonSignal", saved, row);
}

void Output::table_grid(const Record& table) {
    const auto axis = [&](std::string_view kind, std::string_view size) {
        const auto rows = pcb_children(table, kind, "pt");
        begin(kind);
        for (const auto& row : rows) field(row, "pt", size);
        out.end();
        return rows.size();
    };
    const auto width = axis("ColWidths", "Width"), height = axis("RowHeights", "Height");
    const auto cells = pcb_children(table, "Cells", "Cell");
    if (height ? cells.size() % height || cells.size() / height != width : !cells.empty())
        throw std::invalid_argument("PCB ASC table cells must fill their grid at " + table.path());
    begin("Cells"); count(width);
    std::size_t index = 0;
    for (const auto& cell : cells) {
        begin("Cell"); count(height); count(index / height); count(index % height);
        for (const auto name : {"X1", "Y1", "X2", "Y2"}) real(cell.number(name));
        fields(cell, {"FOrientation", "FontSize", "FontType", "Align", "FontColor", "LineSpacing"});
        grid_cell_text(cell, "TextLines", "TextLine");
        fields(cell, {"FontName", "VectorFont", "FontWidth", "FontScale"});
        out.end();
        if (optional_boolean(cell, "FontMono", false))
            notices.add("table-font-monospace", "PCB ASC omits the monospaced cell font setting.", cell, {});
        ++index;
    }
    out.end();
}

void Output::table_update(const Record& table, std::size_t variant_count) {
    const auto update = table.child_count("AutoUpdate") ? table.child("AutoUpdate") : Record{};
    const auto variant = update.valid() ? update.integer("AssemblyVariant") : (variant_count ? -1 : 0);
    if (update.valid() && std::holds_alternative<UnresolvedReference>(update.get("Variant"))) {
        if (variant >= 0 && static_cast<std::uint64_t>(variant) < variant_count)
            throw ReferenceError("PCB ASC table variant selector would resolve to a different variant at " + update.path());
        notices.add("unresolved-assembly-variant", "PCB ASC retained an unavailable table variant.", update,
            "Assign a current assembly variant to repair this selection.");
    }
    value("DocSettings_AssemblyVariant", std::int64_t{variant}, table);
    mapped(update, settings::table_update);
    const auto columns = pcb_children(update, "Columns", "Column");
    begin("DocSettings_Columns"); count(columns.size());
    for (const auto& column : columns) {
        begin("DocSettings_Column");
        optional_fields(column, {"Type", "Width", "Name"});
        if (column.has("TextAlign")) field(column, "Align", "TextAlign");
        if (column.has("Title") && !column.text("Title").empty())
            notices.add("table-column-title", "PCB ASC omits custom documentation-column titles.", column, {});
        out.end();
    }
    out.end();
}

void Output::table_rows(const Record& table, std::size_t component_count) {
    const auto rows = pcb_children(table, "RowComponents", "Row");
    begin("Row_Components"); count(rows.size());
    for (const auto& row : rows) {
        begin("RowCom"); count(row.child_count("Item"));
        for (const auto& item : row.children("Item")) {
            const auto selected = item.integer("ComponentIndex");
            if (std::holds_alternative<UnresolvedReference>(item.get("Component"))) {
                if (selected >= 0 && static_cast<std::uint64_t>(selected) < component_count)
                    throw ReferenceError("PCB ASC table selector would resolve to a different component at " + item.path());
                notices.add("unresolved-table-component", "PCB ASC retained an unavailable table component.", item,
                    "Assign a current component to repair the row.");
            }
            value("pt", selected, item);
        }
        out.end();
    }
    out.end();
}

void Output::tables(const Record& board) {
    const auto tables = pcb_children(board, "Tables", "Table");
    const auto children = [&](std::string_view owner, std::string_view kind) {
        return board.child_count(owner) ? board.child(owner).child_count(kind) : 0;
    };
    const auto layers = children("NonSignals", "NonSignal"), components = children("Components", "Component");
    const auto variants = children("AssemblyVariants", "AssemblyVariant");
    begin("Tables");
    for (const auto& table : tables) {
        begin("Table");
        value("Enabled", optional_boolean(table, "Enabled", false), table);
        optional_fields(table, {"Selected", "Locked", "DefVectorFont", "HideBorder", "PanelExclude", "Layer", "DefAlign",
            "Orientation", "DefFontColor", "DocType", "DocUnits", "DefFontSize", "DefCellWidth", "DefCellHeight",
            "X1", "Y1", "X2", "Y2", "DefFontWidth", "DefFontScale", "DefLineSpacing", "DefFontName", "Name", "Supplier"});
        field(table, "Group", "GroupId");
        document_graphic_layer_link(table, layers);
        table_update(table, variants);
        table_rows(table, components);
        table_grid(table);
        if (optional_boolean(table, "DefFontMono", false))
            notices.add("table-font-monospace", "PCB ASC omits the table's monospaced font setting.", table, {});
        out.end();
    }
    out.end();
}

void Output::panel(const Record& board) {
    const auto layout = board.child_count("Panel") ? board.child("Panel") : Record{};
    mapped(board, settings::board_panel);
    mapped(layout, settings::panel_mode);
    mapped(board, settings::board_rails);
    if (!layout.valid()) return;
    check_sections(layout, {"HorzTabsX", "VertTabsY"});
    mapped(layout, settings::panel_cutting);
    for (const auto& [model, saved] : settings::panel_tabs) if (layout.child_count(model)) {
        begin(unicode::to_utf8(saved));
        for (const auto& item : pcb_children(layout, model, "Item")) {
            begin("pt"); real(item.number("Position")); out.end();
        }
        out.end();
    }
    mapped(layout, settings::panel_edges);
    bool has_gaps = false, matches_copy_spacing = true, matches_current_default = true;
    for (const auto& [gap, spacing] : {std::pair{"LeftGap", "PanelDX"}, {"RightGap", "PanelDX"},
            {"TopGap", "PanelDY"}, {"BottomGap", "PanelDY"}}) if (layout.has(gap)) {
        has_gaps = true;
        const auto value = layout.number(gap);
        matches_copy_spacing &= value == optional_number(board, spacing, 0.);
        matches_current_default &= value == dip_current_panel_side_gap;
    }
    if (has_gaps) {
        const bool reconstructable = matches_copy_spacing || matches_current_default;
        notices.add("panel-gaps", "PCB ASC omits separate panel edge gaps.", layout,
            reconstructable ? "A matching DIP profile can reconstruct these gaps."
                            : "Use current DIP or DIPXML to retain the separate gaps.",
            reconstructable ? Severity::info : Severity::warning);
    }
}

void Output::markings(const Record& board) {
    for (const auto label : pcb_marking_labels) for (const auto side : pcb_marking_sides) {
        const auto prefix = pcb_marking_prefix(label, "_Global_", side);
        optional_fields(board, {prefix + "Show", prefix + "Align"});
    }
    for (const auto name : {"CompFontMono", "SchemNetClasses"}) if (board.has(name)) {
        const bool enabled = board.boolean(name);
        notices.add(name == std::string_view("CompFontMono") ? "board-compfontmono" : "board-schemnetclasses",
            "PCB ASC omits this board option.", board, "The source keeps the option.", enabled ? Severity::warning : Severity::info);
    }
    if (optional_integer(board, "ShieldGroup", -1) != -1)
        notices.add("board-shieldgroup", "PCB ASC omits the board outline shield-group assignment.", board,
            "The outline geometry is retained.");
    if (board.child_count("Userfields_Global")) {
        begin("Userfields_Global");
        for (const auto& row : pcb_children(board, "Userfields_Global", "UserField")) {
            begin("Userfield");
            optional_fields(row, {"Name", "SilkShow", "SilkAlign", "AssyShow", "AssyAlign"});
            field(row, "Value");
            out.end();
        }
        out.end();
    }
    if (board.child_count("AssemblyVariants")) {
        begin("AssemblyVariants");
        for (const auto& row : pcb_children(board, "AssemblyVariants", "AssemblyVariant")) {
            begin("AssemblyVariant"); text_value(row.text("Name"), row); out.end();
        }
        out.end();
    }
}

void Output::document_settings(const Record& root, const Record& board, const PcbOutputOrder& order, LengthUnit units) {
    const auto child = [](const Record& row, std::string_view name) {
        return row.valid() && row.child_count(name) ? row.child(name) : Record{};
    };
    const auto sheet = child(board, "SheetSettings"), display = child(board, "Settings");
    const auto routing = child(display, "Routing"), connectivity = child(board, "ConnectivityCheck"), drc = child(board, "DRC");
    if (sheet.valid()) {
        check_sections(sheet, {"BorderZones", "TitleBlocks"});
        if (const auto border = child(sheet, "BorderZones"); border.valid() && !border.field_names().empty()) {
            const pcb::DipOutputContext defaults;
            const bool configured = optional_boolean(border, "Visible", false) || optional_boolean(border, "Border", false)
                || optional_integer(border, "HorzZones", 0) != 0 || optional_integer(border, "VertZones", 0) != 0
                || optional_integer(border, "Standard", 0) != 0 || !std::get<std::u16string>(border.get("FontName", u"")).empty()
                || optional_number(border, "HorzBorderSize", 0.) != 0. || optional_number(border, "VertBorderSize", 0.) != 0.
                || optional_number(border, "FontSize", defaults.font_size) != defaults.font_size
                || optional_number(border, "FontLineWidth", defaults.line_width) != defaults.line_width;
            notices.add("sheet-border-zones", "PCB ASC omits sheet border-zone settings.", border,
                "The sheet dimensions and margins remain.", configured ? Severity::warning : Severity::info);
        }
        if (const auto titles = child(sheet, "TitleBlocks"); titles.valid() && titles.child_count()) {
            const bool authored = std::ranges::any_of(titles.children(), [](const Record& block) {
                return !std::get<std::u16string>(block.get("Name", u"")).empty() ||
                    optional_number(block, "Width", 0.) != 0. || optional_number(block, "Height", 0.) != 0. ||
                    std::ranges::any_of(block.children(), [](const Record& part) { return part.child_count() != 0; });
            });
            notices.add("sheet-title-blocks", "PCB ASC omits sheet title-block definitions.", titles,
                "The sheet dimensions and visibility remain.", authored ? Severity::warning : Severity::info);
        }
    }
    const bool sheet_display = sheet.valid() && std::ranges::any_of(settings::sheet_display,
        [&](const auto& name) { return sheet.has(name.model); });
    if (!sheet_display && !display.valid() && !connectivity.valid() && !drc.valid()) return;

    begin("Settings");
    if (display.valid()) check_sections(display, {"Routing", "LayerPanel"});
    mapped(display, settings::grid_display);
    mapped(sheet, settings::sheet_display);
    mapped(display, settings::layer_display);
    value("UnitsMM", units == LengthUnit::mm, root);
    value("UnitsMIL", units == LengthUnit::mil, root);
    value("UnitsINCH", units == LengthUnit::inch, root);
    const auto routing_fields = std::span{settings::routing};
    mapped(routing, routing_fields.first<1>());
    if (routing.valid()) for (const auto name : {"TraceWidth", "TraceClearance"}) {
        const auto current = routing.get(name, Null{});
        if (!std::holds_alternative<Null>(current)) value(name, current, routing);
    }
    mapped(routing, routing_fields.subspan<1>());
    mapped(drc, settings::drc_profile);
    design_rule_tables(drc, order);
    mapped(drc, settings::drc_results_display);
    mapped(connectivity, settings::connectivity);
    mapped(drc, settings::drc_status);
    mapped(display, settings::fabrication_display);
    mapped(drc, settings::drc_additional_checks);
    mapped(display, settings::fiducial_display);
    out.end();
}

void Output::design_rule_tables(const Record& rules, const PcbOutputOrder& order) {
    if (!rules.valid()) return;
    check_sections(rules, {"LayClearances", "LaySizes"});
    const auto uniform = optional_boolean(rules, "AllLayers", false);
    if (rules.child_count("LayClearances")) {
        begin("DRC_LayClearances");
        for (const auto& row : order.layer_rows(rules, "LayClearances", "LayClearance", uniform)) {
            begin("DRC_LayClearance");
            mapped(row, settings::drc_clearance);
            const auto details = row.child_count("ClearanceDetails") ? row.child("ClearanceDetails") : Record{};
            for (const auto& columns : drc_clearance_columns) {
                begin("pt");
                for (const auto name : columns) real(name.empty() ? -1. : optional_number(details, name, -1.));
                out.end();
            }
            out.end();
        }
        out.end();
    }
    if (rules.child_count("LaySizes")) {
        begin("DRC_LaySizes");
        for (const auto& row : order.layer_rows(rules, "LaySizes", "LaySize", uniform)) {
            begin("DRC_LaySize");
            for (const auto name : settings::drc_sizes) real(optional_number(row, name, -1.));
            out.end();
        }
        out.end();
    }
}

void Output::layout(const Record& board) {
    begin("Points");
    for (const auto& point : pcb_children(board, "Points", "pt")) {
        begin("pt"); real(point.number("X")); real(point.number("Y")); scalar(point.get("Arc", false), point); out.end();
    }
    out.end();
}

void Output::groups(const Record& board) {
    begin("Groups");
    for (const auto& group : pcb_children(board, "Groups", "Group")) {
        begin("Group"); count(group.ordinal()); real(optional_number(group, "X", 0.)); real(optional_number(group, "Y", 0.));
        out.boolean(optional_boolean(group, "Enabled", false)); out.boolean(optional_boolean(group, "Selected", false)); out.boolean(false); out.end();
    }
    out.end();
}

void Output::copper(const Record& board) {
    begin("Layers");
    for (const auto& layer : pcb_children(board, "Layers", "Layer")) {
        begin("Name");
        auto name = layer.text("Name");
        if (name.find(u'!') != std::u16string::npos)
            notices.add("layer-name-spelling", "ASC reads literal exclamation marks in copper-layer names as spaces.", layer,
                "The copper-layer identity and its connections remain.");
        bool sanitized = false;
        for (auto& c : name) {
            if (c == u' ') c = u'!';
            else if (c == u'(' || c == u')' || c == u'"' || c == u'\r' || c == u'\n' || c == u'\t') {
                c = u'!';
                sanitized = true;
            }
        }
        if (sanitized) notices.add("asc-token-sanitization", "Syntax and whitespace in the layer token become spaces when reopened.", layer,
            "The authored layer name remains in the source.");
        if (!name.empty()) out.bare_token(project(std::move(name), layer));
        optional_fields(layer, {"Enabled"});
        field(layer, "Number");
        optional_fields(layer, {"Color", "Type", "HoleType"});
        field(layer, "NetNumber");
        const auto radius = optional_number(layer, "HoleRing", 0.);
        value("HoleSize", radius * 2., layer); value("HoleRing", radius, layer);
        optional_fields(layer, {"Locked"});
        out.end();
    }
    out.end();
}

void Output::resources(const Record& board) {
    const auto custom = pcb_children(board, "NonSignals", "NonSignal");
    begin("NonSignals");
    for (const auto& layer : custom) {
        begin("NonSignal"); text_value(std::get<std::u16string>(layer.get("Name", u"")), layer);
        out.integer(optional_integer(layer, "Color", 0)); count(layer.ordinal()); out.integer(optional_integer(layer, "Side", 0)); out.end();
    }
    out.end();
    if (board.child_count("Settings")) {
        const auto display = board.child("Settings");
        if (display.child_count("LayerPanel")) mapped(display.child("LayerPanel"), settings::layer_panel);
    }
    if (std::ranges::any_of(custom, [](const Record& layer) { return layer.has("Visible"); })) {
        begin("LayerPanel_NonSignal");
        for (const auto& layer : custom) { begin("pt"); out.boolean(optional_boolean(layer, "Visible", true)); out.end(); }
        out.end();
    }
    begin("Hierarchy_Sheets");
    for (const auto& sheet : pcb_children(board, "HierarchySheets", "HSheet")) {
        begin("HSheet"); text_value(sheet.text("Name"), sheet); out.integer(sheet.integer("Number"));
        for (const auto& block : pcb_children(sheet, "UpdateIds", "UId")) {
            begin("pt"); out.integer(block.integer("Id")); text_value(block.text("Name"), block); out.end();
        }
        out.end();
    }
    out.end();
    const auto vias = pcb_children(board, "ViaStyles", "ViaStyle");
    begin("ViaStyles");
    if (vias.empty()) {
        begin("ViaStyle"); text_value(std::u16string{default_pcb_via_style_name}, board); out.boolean(true);
        real(0.); real(0.); out.integer(0);
        out.integer(static_cast<std::int64_t>(board.child("Layers").child_count("Layer")) - 1); out.end();
        notices.add("pcb-default-via-style", "PCB ASC initializes an empty through-via style when the board supplies none.",
            board, "Net class definitions and existing selections are retained.", Severity::info);
    }
    for (const auto& via : vias) {
        begin("ViaStyle"); text_value(via.text("Name"), via); out.boolean(via.boolean("Through"));
        real(via.number("Size")); real(via.number("HoleSize")); out.integer(via.integer("Lay1")); out.integer(via.integer("Lay2")); out.end();
    }
    out.end();
}

void Output::layer_stack(const Record& board) {
    if (board.child_count("LayerStackItems")) {
        const auto items = pcb_children(board, "LayerStackItems", "LayerStackItem");
        begin("LayerStack"); text_value(std::get<std::u16string>(board.get("LayerStackName", u"")), board); count(items.size());
        for (const auto& item : items) {
            const auto material = item.child("Material");
            begin("pt"); out.integer(item.integer("Lay")); text_value(material.text("Name"), material);
            out.integer(material.integer("Type")); out.boolean(optional_boolean(material, "VariableThickness", false));
            for (const auto name : {"Thickness", "Constant", "TraceWidth"}) real(optional_number(material, name, 0.));
            out.end();
        }
        out.end();
    }
}

void Output::classes(const Record& board, const PcbOutputOrder& order) {
    if (!std::ranges::equal(order.classes(), pcb_children(board, "NetClasses", "NetClass")))
        notices.add("default-class-order", "Placed the selected default class first.", board, "Class references follow the emitted order.", Severity::info);
    begin("NetClasses");
    for (const auto& rule : order.classes()) {
        check_sections(rule, {"LayProperties", "AllowedVias", "RouteLayers", "LengthResults"});
        begin("NetClass"); text_value(rule.text("Name"), rule);
        optional_fields(rule, {"Type", "AllLayers", "CheckLength", "AllVias", "PerformDRC", "Phase",
            "Phase_ErrorLength", "LengthDelta", "FixedLength"});
        begin("LayProperties");
        for (const auto& property : order.layer_rows(rule, "LayProperties", "LayProperty", optional_boolean(rule, "AllLayers", false))) {
            begin("LayProperty");
            optional_fields(property, {"Width"});
            if (property.has("MaxWidth")) field(property, "MinWidth", "MaxWidth");
            if (property.has("MinWidth")) field(property, "MaxWidth", "MinWidth");
            optional_fields(property, {"Clearance", "DifClearance", "Neck_Width", "Neck_DifClearance", "Neck_MaxLength"});
            if (property.child_count("ClearanceDetails")) {
                const auto details = property.child("ClearanceDetails");
                begin("ClearDetails");
                for (const auto& names : class_clearance_columns) {
                    begin("pt");
                    for (const auto name : names) real(name.empty() ? -1. : optional_number(details, name, -1.));
                    out.end();
                }
                out.end();
            }
            out.end();
        }
        out.end();
        begin("ViaStyle");
        for (const auto& via : pcb_children(rule, "AllowedVias", "ViaStyle")) {
            const auto target = via.target("Via");
            if (!target) throw ReferenceError("PCB ASC allowed via requires a style at " + via.path());
            begin("pt"); count(target->ordinal()); out.end();
        }
        out.end();
        if (rule.has("RoutePriority")) field(rule, "RouteParity", "RoutePriority");
        optional_fields(rule, {"RouteMaxVias", "RouteMaxIncorrectWay", "RouteAllLayers"});
        if (rule.has("PriorityValue")) field(rule, "ParityValue", "PriorityValue");
        optional_fields(rule, {"MaxViasValue", "MaxIncorrectWayValue", "MaxUncoupledLength", "Tolerance"});
        begin("RouteLayers");
        for (const auto& flag : order.layer_rows(rule, "RouteLayers", "Item")) {
            begin("pt"); out.boolean(optional_boolean(flag, "Enabled", true)); out.end();
        }
        out.end();
        optional_fields(rule, {"HiddenID"});
        out.end();
    }
    out.end();
}

void Output::matrix(const Record& board, const PcbOutputOrder& order) {
    // PCB Layout expects the matrix section even for zero class pairs.
    std::map<std::pair<std::int64_t, std::int64_t>, Record> rules;
    std::int64_t dimension = 0;
    for (const auto& cell : pcb_children(board, "ClassClearances", "Cell")) {
        const auto first = order.class_number(cell.target("Class1")), second = order.class_number(cell.target("Class2"));
        if (first < 0 || second < 0 || !rules.emplace(std::pair{std::min(first, second), std::max(first, second)}, cell).second)
            throw ReferenceError("PCB ASC clearance needs a unique pair of classes at " + cell.path());
        const auto uniform = cell.boolean("AllLayers");
        if (uniform && cell.child_count("LayerClearances")) throw ReferenceError("uniform clearance has layer-specific data");
        if (!uniform && !std::holds_alternative<Null>(cell.get("Clearance", Null{})))
            throw ReferenceError("layer-specific clearance has a uniform value");
        dimension = std::max(dimension, std::max(first, second) + 1);
    }
    begin("CTC_Cells"); out.integer(dimension);
    const auto clearance = [&](const Record& row) {
        const auto selected = row.valid() ? row.get("Clearance", Null{}) : Value{Null{}};
        begin("pt"); scalar(std::holds_alternative<Null>(selected) ? Value{-1.} : selected, board); out.end();
    };
    for (std::int64_t i = 0; i < dimension; ++i) for (std::int64_t j = 0; j < dimension; ++j) {
        const auto found = rules.find({std::min(i, j), std::max(i, j)});
        const auto cell = found == rules.end() ? Record{} : found->second;
        const bool uniform = !cell.valid() || cell.boolean("AllLayers");
        begin("Cell"); out.integer(i); out.integer(j); out.boolean(uniform);
        if (uniform) clearance(cell);
        else for (const auto& layer : order.layer_rows(cell, "LayerClearances", "LayerClearance")) clearance(layer);
        out.end();
    }
    out.end_section();
}

void Output::nets(const Record& board, const PcbOutputOrder& order) {
    const auto styles = pcb_children(board, "ViaStyles", "ViaStyle");
    const auto style = styles.empty() ? Record{} : styles.front();
    const auto via = style.valid() ? style.number("Size") : 0.;
    const auto hole = style.valid() ? style.number("HoleSize") : 0.;
    begin("Nets");
    for (const auto& net : board.child("Nets").children("Net")) {
        check_sections(net, {"Pads", "TeardropParams", "Traces", "Teardrops"});
        begin("Net"); text_value(net.text("Name"), net);
        optional_fields(net, {"Enabled", "ActivePoint", "ActiveLine"});
        field(net, "Number");
        optional_fields(net, {"RouteMode", "Width", "Clearance"});
        value("ViaSize", via, net);
        value("ViaRing", (via - hole) / 2., net);
        value("ThroughVia", style.valid() && style.boolean("Through"), net);
        if (net.has("HideRatlines")) field(net, "HideConnections", "HideRatlines");
        optional_fields(net, {"Locked", "ShowLength", "CustomColor", "TraceColor"});
        value("NetClass", order.class_number(net.target("Class")), net);
        optional_fields(net, {"Highlighted"});
        if (optional_integer(net, "HiddenId", -1) != -1)
            notices.add("net-update-key", "PCB ASC omits the persistent net key.", net, "Current net relationships remain.");
        if (optional_boolean(net, "AllowLoops", false))
            notices.add("net-loop-setting", "PCB ASC omits the net's loop permission.", net, "Current net relationships remain.");
        begin("Component");
        for (const auto& member : pcb_children(net, "Pads", "Item")) {
            const auto pad = member.target("Pad");
            if (!pad) throw ReferenceError("PCB ASC net member requires a placed pad");
            begin("pt"); out.integer(member.integer("ComponentIndex")); count(pad->ordinal() + 1); out.end();
        }
        out.end();
        optional_fields(net, {"MeanderGap"});
        teardrops(net);
        routes(net);
        out.end();
    }
    out.end();
}

} // namespace
} // namespace diptrace::detail

namespace diptrace::pcb {

std::span<const int> asc_write_versions() noexcept { return detail::pcb_asc_output_versions; }
int asc_default_write_version() noexcept { return detail::pcb_asc_default_output_version; }

static std::u16string render_asc(const Document& document, const AscOutputContext& context, std::ostream* stream) {
    try {
        const auto version = context.version.value_or(asc_default_write_version());
        if (!std::ranges::binary_search(asc_write_versions(), version))
            throw UnsupportedFileError("unsupported PCB ASC output revision", "pcb", "asc", version, "version");
        if (document.schema() == pcb::schema()) {
            const auto board = document.root().child("Board");
            if (!board.child_count("Layers") || !board.child("Layers").child_count("Layer")) {
                auto projected = document.clone();
                auto target = projected.root().child("Board");
                auto layers = target.child_count("Layers") ? target.child("Layers")
                    : target.add("Layers", {"PcbCopperLayers", {}, {}});
                (void)layers.add("Layer", new_layer(u"Top"));
                (void)layers.add("Layer", new_layer(u"Bottom"));
                const auto& diagnostics = context.diagnostics;
                if (diagnostics.report) diagnostics.report->notices.push_back({"pcb-default-copper-layers", "asc",
                    "Initialized Top and Bottom copper layers for the PCB ASC export.", {board.path()}, {},
                    Severity::info, Operation::export_, diagnostics.file, diagnostics.label});
                return detail::Output(context, stream).encode(projected, version);
            }
        }
        return detail::Output(context, stream).encode(document, version);
    } catch (const std::exception& error) {
        const auto& diagnostics = context.diagnostics;
        if (diagnostics.report) diagnostics.report->notices.push_back({"export-failed", "asc", error.what(), {},
            {}, Severity::error, Operation::export_, diagnostics.file, diagnostics.label});
        throw;
    }
}
std::u16string write_asc(const Document& document, const AscOutputContext& context) {
    return render_asc(document, context, nullptr);
}
void write_asc_to(std::ostream& stream, const Document& document, const AscOutputContext& context) {
    (void)render_asc(document, context, &stream);
}

} // namespace diptrace::pcb
