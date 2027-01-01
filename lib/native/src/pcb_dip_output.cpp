#include "pcb_dip_encoder.hpp"
#include "pcb_dip_wire.hpp"
#include "pcb_routing_priority.hpp"
#include "pcb_static_via.hpp"

#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/library_output.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/pcb.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace diptrace::detail {

std::vector<Record> pcb_children(const Record& owner, std::string_view collection, std::string_view kind) {
    return owner.valid() && owner.child_count(collection) ? owner.child(collection).children(kind) : std::vector<Record>{};
}

namespace {

Record output_root(const Document& document) {
    if (document.schema() != pcb::schema()) throw std::invalid_argument("DIP output requires a PCB document");
    document.validate();
    return document.root();
}

int output_version(std::optional<int> requested) {
    const auto version = requested.value_or(dip_default_output_version);
    if (!std::ranges::binary_search(dip_output_versions, version))
        throw UnsupportedFileError("unsupported PCB binary output revision", "pcb", "dip", version, "version");
    return version;
}

double clearance(const Record& row) {
    return std::holds_alternative<Null>(row.get("Clearance", Null{})) ? -1. : row.number("Clearance");
}

std::int64_t picture_key(const Record& drawing) {
    const auto index = optional_integer(drawing, "BitmapIndex", -1);
    if (index < 0) return -1;
    for (const auto* name : {"Picture_File", "Picture_File_Variable"})
        if (drawing.has(name) && !drawing.text(name).empty()) return -1;
    return index;
}

} // namespace

PcbOutputOrder::PcbOutputOrder(const Record& board)
    : layers_(pcb_children(board, "Layers", "Layer")), classes_(pcb_children(board, "NetClasses", "NetClass")) {
    if (classes_.empty()) return;
    class_list_ = board.child("NetClasses");
    const auto selected = board.target("DefaultClass");
    if (!selected || selected->parent() != class_list_)
        throw ReferenceError("DIP output requires a default net class in this board");
    default_class_ = selected->ordinal();
    std::rotate(classes_.begin(), classes_.begin() + default_class_, classes_.begin() + default_class_ + 1);
    for (const auto& row : classes_)
        if (optional_boolean(row, "CheckLength", false)) length_classes_.push_back(row);
}

std::int64_t PcbOutputOrder::class_number(const std::optional<Record>& target) const {
    if (!target) return -1;
    if (!class_list_ || target->parent() != class_list_ || target->kind() != "NetClass")
        throw ReferenceError("net class is outside the output class list");
    const auto position = target->ordinal();
    if (position == default_class_) return 0;
    return static_cast<std::int64_t>(position + (position < default_class_));
}

std::int64_t PcbOutputOrder::length_policy_number(Record target) const {
    if (target.type() == "PcbClassLengthResults") target = *target.parent();
    const auto policy = std::ranges::find(length_classes_, target);
    if (policy != length_classes_.end()) return policy - length_classes_.begin();
    if (target.kind() == "LengthRule") return static_cast<std::int64_t>(length_classes_.size() + target.ordinal());
    throw ReferenceError("check length policy is outside the output policy list");
}

std::vector<Record> PcbOutputOrder::layer_rows(const Record& owner, std::string_view collection,
                                              std::string_view kind, bool uniform) const {
    auto supplied = pcb_children(owner, collection, kind);
    if (supplied.empty()) return supplied;
    if (uniform) {
        if (supplied.size() != 1 || !std::holds_alternative<Null>(supplied.front().get("Layer")))
            throw ReferenceError("uniform PCB rules require one unscoped row");
        return supplied;
    }
    if (supplied.size() != layers_.size())
        throw ReferenceError("layer-scoped PCB rules require one row per copper layer");
    std::vector<Record> ordered(layers_.size());
    for (auto& row : supplied) {
        const auto layer = row.target("Layer");
        if (!layer) throw ReferenceError("PCB rule has no live layer selection");
        const auto position = layer->ordinal();
        if (position >= ordered.size() || layers_[position] != *layer || ordered[position].valid())
            throw ReferenceError("PCB rule layer is outside the table or appears twice");
        ordered[position] = std::move(row);
    }
    return ordered;
}

std::vector<Record> PcbOutputOrder::class_layer_rows(const Record& net_class) const {
    const auto uniform = optional_boolean(net_class, "AllLayers", false);
    auto rows = layer_rows(net_class, "LayProperties", "LayProperty", uniform);
    // DIP requires a rule row even where every value is inherited.
    if (rows.empty()) rows.resize(uniform ? 1 : layers_.size());
    return rows;
}

DipEncoder::DipEncoder(const Document& document, const pcb::DipOutputContext& options, std::ostream* stream)
    : version_(output_version(options.version)), root_(output_root(document)), board_(root_.child("Board")), order_(board_),
      options_(options), project_dir_(options.project_dir ? *options.project_dir :
          std::get<std::u16string>(board_.get("ProjectDir", u""))), notices_(options_.diagnostics, "dip"), out_(stream) {
    const auto positive = [](double value) { return std::isfinite(value) && value > 0.; };
    if (!positive(options_.font_size) || !positive(options_.grid_size) || !positive(options_.sheet_size.x)
            || !positive(options_.sheet_size.y) || !std::isfinite(options_.line_width) || options_.line_width < 0.)
        throw std::invalid_argument("invalid PCB output font, grid, line or sheet size");
    if (options_.units) (void)unit_name(*options_.units);
}

void DipEncoder::integer(std::int64_t value) {
    if (value < -1'000'000 || value > 1'000'000)
        throw std::invalid_argument("DIP integer exceeds its wire range");
    out_.integer(static_cast<std::int32_t>(value));
}

void DipEncoder::count(std::size_t size) {
    if (size > 1'000'000) throw std::length_error("DIP record array exceeds its wire range");
    out_.integer(static_cast<std::int32_t>(size));
}

void DipEncoder::integers(const Record& row, std::initializer_list<std::string_view> fields, std::int64_t fallback) {
    for (const auto field : fields) integer(row.valid() ? optional_integer(row, field, fallback) : fallback);
}

void DipEncoder::flags(const Record& row, std::initializer_list<std::string_view> fields, bool fallback) {
    for (const auto field : fields) out_.boolean(row.valid() ? optional_boolean(row, field, fallback) : fallback);
}

void DipEncoder::numbers(const Record& row, std::initializer_list<std::string_view> fields, double fallback) {
    for (const auto field : fields) out_.number(row.valid() ? optional_number(row, field, fallback) : fallback);
}

void DipEncoder::texts(const Record& row, std::initializer_list<std::string_view> fields) {
    for (const auto field : fields) {
        if (row.valid() && row.has(field)) out_.text(row.text(field));
        else out_.text(u"");
    }
}

void DipEncoder::color(const Record& row, std::string_view field) {
    const auto value = optional_integer(row, field, 0);
    const auto rgb = binary_rgb(value);
    if (value != rgb && options_.diagnostics.report)
        notices_.add("color-rgb-range", "Binary RGB output projects the extended color " + std::string(field) + ".", row,
        "Negative and sign-bit colors become black. Other colors retain their low RGB bytes.");
    out_.color(rgb);
}

void DipEncoder::rounded_integer(double value) {
    const auto rounded = round_integral(value);
    if (rounded < -1'000'000. || rounded > 1'000'000.)
        throw std::invalid_argument("DIP rounded integer exceeds its wire range");
    integer(static_cast<std::int64_t>(rounded));
}

void DipEncoder::integral_number(const Record& row, std::string_view field) {
    const auto value = row.number(field);
    if (value < -1'000'000. || value > 1'000'000. || value != round_integral(value))
        throw std::invalid_argument("DIP requires an integral value for " + std::string(field));
    integer(static_cast<std::int64_t>(value));
}

void DipEncoder::prefix() {
    write_binary_header(out_, Format::dip, version_);
    out_.number(binary_viewport_factor(optional_number(root_, "Scale", 100.)));
    for (const auto field : {"Xpos", "Ypos"}) rounded_integer(optional_number(root_, field, 0.));
    texts(board_, {"RelSchem"});
    outline();
    flags(board_, {"Locked", "Toplock", "Bottomlock"});

    count(order_.layers().size());
    for (const auto& layer : order_.layers()) {
        flags(layer, {"Enabled"}, true);
        count(layer.ordinal());
        color(layer, "Color");
        texts(layer, {"Name"});
        integers(layer, {"Type", "HoleType"});
        integer(layer.integer("NetNumber"));
        numbers(layer, {"HoleRing"});
        flags(layer, {"Locked"});
    }

    std::int64_t picture = -1;
    for (const auto& drawing : pcb_children(board_, "Shapes", "Shape")) picture = std::max(picture, picture_key(drawing));
    if (picture >= 1'000'000) throw std::invalid_argument("DIP picture index exceeds its wire range");
    integer(picture + 1);
    for (const auto value : {0, 6, 0, 6}) integer(value); // Current marking choices are written in a later section.
    rounded_integer(optional_number(board_, "CompFontSize", options_.font_size));
    texts(board_, {"CompFontName"});
    numbers(board_, {"OriginX", "OriginY"});
    flags(board_, {"PatternFontVector"}, options_.vector_font);
    numbers(board_, {"PatternFontWidth"}, -1.);
    numbers(board_, {"PatternFontScale"}, 1.);
    flags(board_, {"AssyObjSilk", "AssyObjBorders", "AssyObjMarking", "AssyObjBoard", "AssyObjPads"});
    texts(board_, {"UserField1", "UserField2"});
    flags(board_, {"LockNetStructure"});
    hierarchy();
    routing_rules();
    class_clearances();
    count(board_.child("Components").child_count("Component"));
}

void DipEncoder::outline() {
    flags(board_, {"Enabled"});
    const auto points = pcb_children(board_, "Points", "pt");
    std::array<double, 4> bounds{};
    if (!points.empty()) {
        const auto x = points.front().number("X"), y = points.front().number("Y");
        bounds = {x, y, x, y};
    }
    for (const auto& point : points) {
        const auto x = point.number("X"), y = point.number("Y");
        bounds = {std::min(bounds[0], x), std::min(bounds[1], y), std::max(bounds[2], x), std::max(bounds[3], y)};
    }
    for (const auto value : bounds) out_.number(value);
    count(points.size());
    for (const auto& point : points) {
        numbers(point, {"X", "Y"});
        flags(point, {"Arc"});
    }
    flags(board_, {"PanelExclude"});
    integers(board_, {"PanelX", "PanelY"}, 1);
    numbers(board_, {"PanelDX", "PanelDY"});
    flags(board_, {"RailShow"});
    numbers(board_, {"RailLeft", "RailRight", "RailTop", "RailBottom"});
}

void DipEncoder::hierarchy() {
    const auto non_signals = pcb_children(board_, "NonSignals", "NonSignal");
    count(non_signals.size());
    for (const auto& layer : non_signals) {
        texts(layer, {"Name"});
        color(layer, "Color");
        count(layer.ordinal());
        integers(layer, {"Side"});
    }
    const auto sheets = pcb_children(board_, "HierarchySheets", "HSheet");
    count(sheets.size());
    for (const auto& sheet : sheets) {
        texts(sheet, {"Name"});
        integer(sheet.integer("Number"));
        const auto blocks = pcb_children(sheet, "UpdateIds", "UId");
        count(blocks.size());
        for (const auto& block : blocks) {
            integer(block.integer("Id"));
            texts(block, {"Name"});
        }
    }
}

void DipEncoder::routing_rules() {
    const auto vias = pcb_children(board_, "ViaStyles", "ViaStyle");
    count(std::max<std::size_t>(1, vias.size()));
    if (vias.empty()) {
        // A saved board needs a style table even when no object uses one.
        out_.text(default_pcb_via_style_name);
        out_.boolean(true);
        out_.number(0.);
        out_.number(0.);
        integer(0);
        integer(static_cast<std::int64_t>(order_.layers().size()) - 1);
        notices_.add("pcb-default-via-style", "DIP initializes an empty through-via style when the board supplies none.",
            board_, "Existing pad and trace selections are retained.", Severity::info);
    }
    for (const auto& via : vias) {
        texts(via, {"Name"});
        flags(via, {"Through"});
        numbers(via, {"Size", "HoleSize"});
        integers(via, {"Lay1", "Lay2"});
    }
    count(order_.classes().size());
    for (const auto& net_class : order_.classes()) {
        texts(net_class, {"Name"});
        integers(net_class, {"Type"});
        flags(net_class, {"AllLayers", "CheckLength", "AllVias", "PerformDRC"});
        const auto properties = order_.class_layer_rows(net_class);
        if (!properties.empty() && !properties.front().valid())
            notices_.add("net-class-inherited-layer-rules", "DIP writes inherited layer rules for this net class.",
                net_class, "The source uses inherited rules.", Severity::info);
        count(properties.size());
        for (const auto& row : properties) {
            numbers(row, {"Width", "MinWidth", "MaxWidth", "Clearance", "DifClearance"}, -1.);
            const auto details = row.valid() && row.child_count("ClearanceDetails") ? row.child("ClearanceDetails") : Record{};
            for (const auto& columns : class_clearance_columns)
                for (const auto field : columns)
                    out_.number(!field.empty() && details.valid() ? optional_number(details, field, -1.) : -1.);
        }
        const auto length = optional_number(net_class, "FixedLength", -1.);
        const auto half_delta = optional_number(net_class, "LengthDelta", 7.62) / 2.;
        out_.number(length >= 0. ? length - half_delta : 0.);
        out_.number(length >= 0. ? length + half_delta : 0.);
        const auto allowed = pcb_children(net_class, "AllowedVias", "ViaStyle");
        count(allowed.size());
        for (const auto& item : allowed) {
            const auto via = item.target("Via");
            if (!via) throw ReferenceError("allowed via row has no live via style");
            count(via->ordinal());
        }
        flags(net_class, {"RoutePriority", "RouteMaxVias", "RouteMaxIncorrectWay", "RouteAllLayers"});
        integer(projected_pcb_routing_priority(net_class, version_ >= dip_minimum_priority_revision, notices_));
        integers(net_class, {"MaxViasValue"});
        numbers(net_class, {"MaxIncorrectWayValue", "MaxUncoupledLength", "Tolerance"});
        const auto route_layers = order_.layer_rows(net_class, "RouteLayers", "Item");
        count(route_layers.size());
        for (const auto& row : route_layers) flags(row, {"Enabled"}, true);
        integers(net_class, {"HiddenID"});
    }
}

void DipEncoder::class_clearances() {
    struct Cell { bool uniform = true; std::vector<double> values{-1.}; };
    std::map<std::pair<std::int64_t, std::int64_t>, Cell> present;
    std::int64_t extent = 0;
    for (const auto& row : pcb_children(board_, "ClassClearances", "Cell")) {
        auto first = order_.class_number(row.target("Class1")), second = order_.class_number(row.target("Class2"));
        if (first < 0 || second < 0) throw ReferenceError("class clearance requires two selected net classes");
        if (first > second) std::swap(first, second);
        const bool uniform = optional_boolean(row, "AllLayers", true);
        Cell cell;
        cell.uniform = uniform;
        if (uniform) {
            if (row.child_count("LayerClearances")) throw ReferenceError("uniform clearance has layer-specific data");
            cell.values.front() = clearance(row);
        } else {
            if (!std::holds_alternative<Null>(row.get("Clearance", Null{})))
                throw ReferenceError("layer-specific clearance has a uniform value");
            cell.values.clear();
            for (const auto& item : order_.layer_rows(row, "LayerClearances", "LayerClearance"))
                cell.values.push_back(clearance(item));
        }
        if (!present.emplace(std::pair{first, second}, std::move(cell)).second)
            throw ReferenceError("duplicate PCB class clearance for one unordered class pair");
        extent = std::max(extent, second + 1);
    }
    flags(board_, {"ClassToClass"});
    integer(extent);
    const Cell empty;
    for (std::int64_t first = 0; first < extent; ++first) {
        integer(extent);
        for (std::int64_t second = 0; second < extent; ++second) {
            const auto found = present.find(std::minmax(first, second));
            const auto& cell = found == present.end() ? empty : found->second;
            out_.boolean(cell.uniform);
            count(cell.values.size());
            for (const auto value : cell.values) out_.number(value);
        }
    }
}

} // namespace diptrace::detail
