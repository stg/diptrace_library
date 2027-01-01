#include "schematic_xml_placement.hpp"
#include "schematic_xml_library.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;
using xml_symbol::choice;

constexpr auto quarter = std::numbers::pi / 2.;
constexpr auto full_turn = 4. * quarter;
constexpr std::string_view markings[]{"Common", "Center", "Top", "Bottom", "Left", "Right", "Corner", "Auto", "Position"};
constexpr std::string_view horizontal[]{"Center", "Right", "Left"}, vertical[]{"Center", "Bottom", "Top"};

UnresolvedReference missing(std::int64_t key) { return {{{"Index", key}}}; }

std::pair<int, double> placement(double radians, xml::Position at) {
    // Match the observed discrete XML import. Sub-quarter offsets below the
    // first step do not rotate geometry.
    if (radians <= .0001) return {0, radians * (90. / quarter)};
    auto normalized = std::fmod(radians, full_turn);
    if (normalized > full_turn - 1e-7) normalized -= full_turn;
    for (int turns = 0; turns < 4; ++turns)
        if (turns * quarter > normalized - .0001) return {turns, turns * 90.};
    throw xml::Error(at, "XML component angle has no terminating quarter turn");
}

geometry::Point rotate(geometry::Point p, int turns) {
    switch (turns) {
    case 1: return {p.y, -p.x};
    case 2: return {-p.x, -p.y};
    case 3: return {-p.y, p.x};
    default: return p;
    }
}

void copy_fields(LibraryImport& rows, std::vector<NamedValue>& values, std::string_view type, Node from,
        std::initializer_list<std::string_view> names) {
    for (const auto name : names) values.push_back({std::string(name), rows.get(type, from, name)});
}

Value group_number(LibraryImport& rows, Node source, std::string_view type) {
    if (const auto position = rows.assembler().target_ordinal(source, rows.field(type, "GroupRef")))
        return static_cast<std::int64_t>(*position);
    auto value = rows.get(type, source, "GroupRef");
    return std::holds_alternative<std::int64_t>(value) ? std::move(value) : Value{std::int64_t{-1}};
}

std::vector<NamedValue> marking_fields(XMLFields& fields, LengthScale units) {
    const auto p = units.from_xml({fields.number("X", 0.), fields.number("Y", 0.)});
    return {{"Show", choice(fields, "Show", xml_symbol::show)}, {"Align", choice(fields, "Align", markings)},
        {"Horz", choice(fields, "Horz", horizontal, horizontal[2])},
        {"Vert", choice(fields, "Vert", vertical, vertical[2])},
        {"X", p.x}, {"Y", p.y}, {"Angle", fields.number("Angle", 0.)}};
}
} // namespace

void SchematicXmlPlacement::open(xml::Position at) {
    const auto row = rows_.append("Part", collection_, "Part", {{"Sheet", missing(-1)}});
    entries_.push_back({row, rows_.append("ComponentUserFields", row, "UserFields"),
        rows_.append("Classifications", row, "Component_CategoryTypes"), at});
}

void SchematicXmlPlacement::close(XMLFields& fields) {
    auto& entry = entries_.back();
    const auto key = fields.required("Id").integer();
    if (!keys_.try_emplace(key, entries_.size() - 1).second) throw xml::Error(entry.at, "duplicate XML component Id");
    entry.style = fields.required("ComponentStyle").text();
    entry.variant = fields.integer("ComponentPart", 0);
    entry.sheet = fields.integer("Sheet", 0);
    entry.group = fields.integer("Group", -1);
    if (const auto block_id = fields.take("BlockId")) entry.block_id = block_id->integer();
    const auto [turns, degrees] = placement(fields.number("Angle", 0.), entry.at);
    entry.turns = turns;
    const auto p = units_.from_xml({fields.number("X", 0.), fields.number("Y", 0.)});
    const auto default_font = fields.number("MarkingFontSize", 6.);
    std::vector<NamedValue> values{{"X", p.x}, {"Y", p.y}, {"Angle", degrees},
        {"RefDes", fields.text("RefDes", u"")}, {"PartNumber", fields.integer("PartNumber", 0)},
        {"HiddenId", fields.integer("UpdateId", 0)},
        {"PartName", fields.text("PartName", u"")}, {"PartDescriptor", fields.text("PartRefDes", u"")},
        {"BaseName", fields.text("BaseName", u"")}, {"PartString", fields.text("PartString", u"")},
        {"MarkingFontSize", fields.number("MarkingFontSizeFloat", default_font)}};
    for (const auto name : {"AllowParts", "HorzFlip", "VertFlip", "ShowOrigin", "CustomMarkingFont", "MarkingFontAll",
                             "Selected", "Locked"})
        values.push_back({name, fields.boolean(name, std::string_view{name} == "AllowParts")});
    for (const auto name : {"Name", "Value", "Manufacturer", "Datasheet"})
        if (const auto value = fields.take(name)) values.push_back({name, value->text()});
        else entry.inherited.push_back(name);
    if (fields.has("ShowNumbers")) values.push_back({"ShowNumbers", choice(fields, "ShowNumbers", xml_symbol::show)});
    else entry.inherited.push_back("ShowNumbers");
    rows_.update("Part", entry.node, values);
}

void SchematicXmlPlacement::path(XMLFields& fields) {
    auto actual = fields.text("Path", u"");
    auto variable = fields.text("Var", actual);
    rows_.update("Part", entries_.back().node, {{"LibPath", std::move(actual)}, {"LibPath_Variable", std::move(variable)}});
}

void SchematicXmlPlacement::marking(std::string_view field, XMLFields& fields) {
    const auto name = field.substr(0, field.size() - std::string_view{"Marking"}.size());
    const auto values = marking_fields(fields, units_);
    Tuple tuple{values.front().value};
    if (name == "Name" || name == "RefDes") tuple.push_back(choice(fields, "ShowPart", xml_symbol::show));
    for (std::size_t i = 1; i < values.size(); ++i) tuple.push_back(values[i].value);
    rows_.update("Part", entries_.back().node, {{"Show" + std::string(name), std::move(tuple)}});
}

void SchematicXmlPlacement::user_field(XMLFields& fields) {
    constexpr std::string_view types[]{"Text", "Link"};
    auto values = marking_fields(fields, units_);
    values.push_back({"Name", fields.text("Name", u"")});
    values.push_back({"Value", fields.text("Text", u"")});
    values.push_back({"Type", choice(fields, "Type", types)});
    (void)rows_.append("ComponentUserField", entries_.back().users, "UserField", values);
}

void SchematicXmlPlacement::category(XMLFields& fields) {
    rows_.update("Part", entries_.back().node,
        {{"Component_CategoryName", fields.text("Name", u"")}, {"Component_CategoryIndex", fields.integer("Index", -1)}});
}

void SchematicXmlPlacement::classification(XMLClassification value) {
    (void)rows_.append("CategoryType", entries_.back().categories, "CategoryType", {{"Type", std::move(value.name)},
        {"SubType", std::move(value.subtype)}, {"TypeIndex", value.key}, {"SubTypeIndex", value.subkey}});
}

void SchematicXmlPlacement::pin_override(XMLFields& fields) {
    auto& pins = entries_.back().overrides;
    (void)fields.integer("Id", static_cast<std::int64_t>(pins.size()));
    pins.push_back({fields.integer("NetId", -1), fields.boolean("NotConnected", false)});
}

void SchematicXmlPlacement::instantiate(Entry& entry, Node definition, std::optional<Node> primary_pattern) {
    const auto symbol = rows_.child(definition, "Part").value();
    std::vector<NamedValue> values;
    copy_fields(rows_, values, "CachedPart", symbol,
        {"PartType", "Type", "HierarchyPage", "Number2", "LockProperties", "ModelType", "ModelString"});
    const auto block = rows_.integer("CachedPart", symbol, "PartType") == 4;
    values.push_back({"PageHiddenId", entry.block_id.value_or(block ? 0 : -1)});
    for (const auto name : entry.inherited) values.push_back({std::string(name), rows_.get("CachedPart", symbol, name)});
    const auto swap = entry.turns % 2;
    values.push_back({"Width", rows_.get("CachedPart", symbol, swap ? "Height" : "Width")});
    values.push_back({"Height", rows_.get("CachedPart", symbol, swap ? "Width" : "Height")});
    const auto origin = rotate({rows_.number("CachedPart", symbol, "Origin_X"), rows_.number("CachedPart", symbol, "Origin_Y")},
        entry.turns);
    values.push_back({"Origin_X", origin.x});
    values.push_back({"Origin_Y", origin.y});
    rows_.update("Part", entry.node, values);
    if (current_defaults_ && rows_.get("Part", entry.node, "BaseName") == Value{u""}) {
        const auto label = rows_.get("Part", entry.node, "Name");
        if (label != Value{u""}) rows_.update("Part", entry.node, {{"BaseName", label}});
    }

    auto& assembler = rows_.assembler();
    (void)assembler.copy_subtree(rows_.child(symbol, "ModelBody").value(), entry.node, "ModelBody");
    const auto supplier = assembler.copy_subtree(rows_.child(symbol, "Suppliers").value(), entry.node, "Suppliers");
    (void)rows_.append("Prices", supplier, "Prices");
    const auto pattern = primary_pattern ? *primary_pattern : rows_.child(definition, "Pattern").value();
    const auto footprint = assembler.copy_subtree(pattern, entry.node, "Pattern");
    const auto pad_table = rows_.child(footprint, "Pads").value();
    const auto pad_targets = rows_.children(pad_table, "Pad");
    // An unattached secondary cache variant has no pad rows. A placement
    // without an inherited footprint still gets the ordinary boundary slots.
    if (pad_targets.empty()) {
        append_unattached_schematic_pad_slots(rows_, pad_table);
        if (current_defaults_)
            rows_.update("Pattern", footprint, {{"RecoveryCode_Generator", true}, {"RecoveryCode_Model", true}});
    }
    instantiate_pins(entry, symbol, pad_targets, primary_pattern.has_value());
    instantiate_drawings(entry, symbol);
    normalize_placed_user_field_names(rows_, entry.node);
    normalize_placed_caption_text(rows_, entry.node);
}

void SchematicXmlPlacement::instantiate_pins(Entry& entry, Node symbol, const std::vector<Node>& pads, bool shared_pattern) {
    const auto source = rows_.children(rows_.child(symbol, "Pins").value(), "Pin");
    if (source.size() != entry.overrides.size()) throw xml::Error(entry.at, "XML instance pin count differs from its symbol definition");
    const auto collection = rows_.append("Pins", entry.node, "Pins");
    const auto pad_field = rows_.field("CachedPin", "Pad");
    KeyMap pad_keys;
    if (shared_pattern && rows_.integer("CachedPart", symbol, "PartType") == 0) {
        const auto id = rows_.field("Pad", "Id");
        for (const auto pad : pads)
            if (rows_.assembler().has(pad, id)) pad_keys.emplace(rows_.integer("Pad", pad, "Id"), pad);
    }
    entry.pins.reserve(source.size());
    std::vector<NamedValue> values;
    for (std::size_t index = 0; index < source.size(); ++index) {
        const auto from = source[index];
        values.clear();
        copy_fields(rows_, values, "CachedPin", from, {"Enabled", "Type", "Length", "Name", "StringNumber", "ShowName",
            "PinNumXShift", "PinNumYShift", "PinNameXShift", "PinNameYShift", "ElectricType", "Locked",
            "ModelSig", "SignalDelay", "NameFontSize", "NameFontWidth", "NameFontScale", "PinNameRotate",
            "PinNumRotate", "NameFontMono"});
        const auto p = rotate({rows_.number("CachedPin", from, "X"), rows_.number("CachedPin", from, "Y")}, entry.turns);
        const auto orientation = rows_.integer("CachedPin", from, "Orientation");
        const auto pad = rows_.assembler().target_ordinal(from, pad_field);
        values.insert(values.end(), {{"X", p.x}, {"Y", p.y}, {"Orientation", (orientation % 4 + 4 - entry.turns) % 4},
            {"Group", group_number(rows_, from, "CachedPin")}, {"NoConnect", entry.overrides[index].no_connect}});
        std::optional<Node> target;
        if (pad) target = pads.at(*pad);
        else {
            auto selector = rows_.get("CachedPin", from, "Pad");
            if (const auto* key = std::get_if<std::int64_t>(&selector); key && *key >= 0 && !pad_keys.empty()) {
                if (const auto resolved = pad_keys.find(*key); resolved != pad_keys.end()) target = resolved->second;
                else selector = missing(*key);
            }
            if (!target) values.push_back({"Pad", std::move(selector)});
        }
        const auto pin = rows_.append("Pin", collection, "Pin", values);
        if (target) rows_.resolve(pin, "Pad", *target);
        entry.pins.push_back({pin, entry.overrides[index].net_key});
    }
}

void SchematicXmlPlacement::instantiate_drawings(Entry& entry, Node symbol) {
    const auto collection = rows_.append("SymbolDrawings", entry.node, "Shapes");
    auto& assembler = rows_.assembler();
    std::vector<NamedValue> values;
    for (const auto source : rows_.children(rows_.child(symbol, "Shapes").value(), "Shape")) {
        values.clear();
        copy_fields(rows_, values, "SymbolDrawing", source, {"Enabled", "Type", "FontSize", "FontColor", "FontName",
            "PenWidth", "TextHorz", "TextVert", "TextAlign", "LineSpacing", "ShowPart", "MarkingGenerated", "Locked",
            "VectorFont", "FontWidth", "FontScale", "FontMono"});
        auto angle = rows_.number("SymbolDrawing", source, "TextAngle");
        if (entry.turns) {
            angle = std::fmod(angle + entry.turns * quarter, full_turn);
            if (angle < 0.) angle += full_turn;
        }
        const auto user = assembler.target_ordinal(source, rows_.field("SymbolDrawing", "UserField"));
        values.push_back({"UserField", user ? Value{first_symbol_user_field + static_cast<std::int64_t>(*user)}
                                           : rows_.get("SymbolDrawing", source, "UserField")});
        values.push_back({"GroupRef", group_number(rows_, source, "SymbolDrawing")});
        values.push_back({"TextAngle", angle});
        const auto target = rows_.append("SymbolDrawing", collection, "Shape", values);
        const auto points = assembler.copy_subtree(rows_.child(source, "Points_New").value(), target, "Points_New");
        (void)assembler.copy_subtree(rows_.child(source, "TextLine").value(), target, "TextLine");
        if (!entry.turns) continue;
        const auto vertices = rows_.children(points, "pt");
        const auto position = [&](Node point) {
            return rotate({rows_.number("Point", point, "X"), rows_.number("Point", point, "Y")}, entry.turns);
        };
        const auto kind = rows_.integer("SymbolDrawing", source, "Type");
        if (vertices.size() == 2 && kind >= 4 && kind <= 7) {
            const auto a = position(vertices[0]), b = position(vertices[1]);
            rows_.update("Point", vertices[0], {{"X", std::min(a.x, b.x)}, {"Y", std::min(a.y, b.y)}});
            rows_.update("Point", vertices[1], {{"X", std::max(a.x, b.x)}, {"Y", std::max(a.y, b.y)}});
        } else for (const auto vertex : vertices) {
            const auto p = position(vertex);
            rows_.update("Point", vertex, {{"X", p.x}, {"Y", p.y}});
        }
    }
}

void SchematicXmlPlacement::bind(SchematicXmlLibrary* library, const KeyMap& sheets, const KeyMap& groups,
        std::span<const Node> pages, std::size_t cache_count) {
    for (auto& entry : entries_) {
        const auto definition = library ? library->definition(entry.style, entry.variant) : std::nullopt;
        if (!definition) throw xml::Error(entry.at, "unresolved XML component style or variant");
        const auto sheet = sheets.find(entry.sheet);
        if (sheet == sheets.end()) throw xml::Error(entry.at, "unresolved XML component sheet");
        rows_.resolve(entry.node, "Sheet", sheet->second);
        if (entry.group >= 0) {
            const auto group = groups.find(entry.group);
            if (group == groups.end()) throw xml::Error(entry.at, "unresolved XML component group");
            rows_.resolve(entry.node, "GroupRef", group->second);
        }
        instantiate(entry, definition->definition, definition->primary_pattern);
        library->record_placement(*definition, entry.node, cache_count);
    }
    const auto lookup = [this](std::int64_t key) { return part(key); };
    for (const auto& entry : entries_) bind_imported_hierarchy_block(rows_, entry.node, false, pages, lookup);
    if (library) library->bind_hierarchy(pages, lookup);
}

void SchematicXmlPlacement::bind_nets(const SavedRouteCollection& nets) {
    for (const auto& entry : entries_) for (const auto& pin : entry.pins) {
        if (pin.net_key < 0) continue;
        const auto target = nets.keys.find(pin.net_key);
        if (!target) rows_.update("Pin", pin.node, {{"UnconfirmedNet", missing(pin.net_key)}});
        else if (pin.membership.multiple || pin.membership.first_net != target)
            rows_.resolve(pin.node, "UnconfirmedNet", nets.owners[*target].object);
    }
}

std::optional<SchematicXmlPlacement::Node> SchematicXmlPlacement::part(std::int64_t key) const {
    const auto found = keys_.find(key);
    return found == keys_.end() ? std::nullopt : std::optional{entries_[found->second].node};
}

SchematicXmlPlacement::Pin* SchematicXmlPlacement::pin(std::int64_t part_key, std::int64_t index) {
    const auto found = keys_.find(part_key);
    if (found == keys_.end()) return nullptr;
    auto& pins = entries_[found->second].pins;
    return index >= 0 && static_cast<std::uint64_t>(index) < pins.size() ? &pins[static_cast<std::size_t>(index)] : nullptr;
}

} // namespace diptrace::detail
