#include "xml_cached_symbol.hpp"
#include "pcb_cached_group.hpp"

#include <diptrace/component.hpp>
#include <diptrace/unicode.hpp>

namespace diptrace::detail {
namespace {
using namespace xml_symbol;

constexpr std::string_view part_type = "CachedPart";

LibraryImport::Node append_part(LibraryImport& rows, LibraryImport::Node definition, bool pcb) {
    std::vector<NamedValue> values{{"Enabled", true}, {"PartType", 0}, {"PartName", u""}, {"ShowNumbers", 0}, {"Type", 0}, {"Number2", 0},
        {"Width", 0.}, {"Height", 0.}, {"Value", u""}, {"LockProperties", false}, {"Origin_X", 0.}, {"Origin_Y", 0.},
        {"ModelType", 0}, {"ModelString", u""}, {"SubfolderIndex", -1}, {"Manufacturer", u""},
        {"Component_CategoryName", u""}, {"Component_CategoryIndex", -1}, {"Datasheet", u""},
        {"Name", u""}, {"RefDes", u""}, {"Verification", Tuple(7, Value{false})}};
    if (pcb) values.push_back({"Number1", 0});
    else values.push_back({"HierarchyPage", 0});
    return rows.append(part_type, definition, "Part", values);
}

geometry::Point offset(XMLFields& fields, LengthScale units) {
    return units.from_xml({fields.number("X", 0.), fields.number("Y", 0.)});
}
} // namespace

XmlCachedSymbol::XmlCachedSymbol(LibraryImport& rows, Node definition, Node categories, LengthScale units,
        bool physical_width, const Diagnostics& diagnostics, xml::Position at, XmlSymbolTarget target)
    : rows_(rows), catalogue_(categories), units_(units), physical_width_(physical_width),
      pcb_(target == XmlSymbolTarget::pcb_cache), diagnostics_(diagnostics), pin_type_(pcb_ ? "LibraryPin" : "CachedPin"),
      drawing_type_(pcb_ ? "LibrarySymbolDrawing" : "SymbolDrawing"), group_field_(pcb_ ? "Group" : "GroupRef"),
      variant_{definition, append_part(rows_, definition, pcb_), {}, {}, at},
      pins_(rows_.append(pcb_ ? "LibraryPins" : "CachedPins", variant_.part, "Pins")),
      drawings_(rows_.append(pcb_ ? "LibrarySymbolDrawings" : "SymbolDrawings", variant_.part, "Shapes")),
      groups_(rows_.append(pcb_ ? "PcbLocalGroups" : "LocalGroups", variant_.part, "Groups")),
      model_(rows_.append("ModelBody", variant_.part, "ModelBody")),
      users_(rows_.append("ComponentUserFields", variant_.part, "UserFields")),
      supplier_([&]() -> std::optional<Node> {
          if (pcb_) return std::nullopt;
          return rows_.append("Suppliers", variant_.part, "Suppliers", {{"PartNumber", u""}, {"Manufacturer", u""},
              {"Pattern", u""}, {"Supplier", u""}, {"Currency", u""}, {"SourceLocator", u""}});
      }()),
      categories_(rows_.append("Classifications", variant_.part, "Component_CategoryTypes")) {}

void XmlCachedSymbol::notice(std::string rule, std::string message, Severity severity) const {
    const auto& d = diagnostics_;
    if (d.report) d.report->notices.push_back({std::move(rule), pcb_ ? "dipxml" : "dchxml", std::move(message), {},
        "active symbol geometry and references retained", severity, Operation::import_, d.file, d.label});
}

void XmlCachedSymbol::start(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) {
    const auto child = frames_.empty() ? Element::part : symbol_child(frames_.back(), name, at, true);
    if (child == Element::classification) classification_ = {};
    if (child == Element::pin) pin_font_ = {};
    if (child == Element::drawing) {
        points_.clear();
        lines_.clear();
    }
    frames_.emplace_back(child, name, attributes, at);
}

void XmlCachedSymbol::end(std::string_view, xml::Position) {
    auto frame = std::move(frames_.back());
    frames_.pop_back();
    auto& f = frame.fields;
    switch (frame.element) {
    case Element::scalar: {
        auto& parent = frames_.back();
        const auto role = xml_content_role(vocabulary, parent.tag, frame.tag);
        parent.fields.insert(std::move(frame.tag), std::move(frame.text), role, frame.at);
        break;
    }
    case Element::part: finish_part(f); break;
    case Element::origin: {
        const auto p = offset(f, units_);
        rows_.update(part_type, variant_.part, {{"Origin_X", p.x}, {"Origin_Y", p.y}});
        break;
    }
    case Element::spice:
        rows_.update(part_type, variant_.part, {{"ModelType", choice(f, "Type", spice_types)}, {"ModelString", f.text("Model", u"")}});
        break;
    case Element::model_line:
        (void)rows_.append("ModelLine", model_, "Line", {{"Text", unicode::from_utf8(frame.text)}});
        break;
    case Element::category:
        category_name_ = f.text("Name", u"");
        category_key_ = f.integer("Index", -1);
        break;
    case Element::classification:
        if (!f.has("Type")) throw xml::Error(frame.at, "classification requires Type");
        classifications_.push_back(std::move(classification_));
        break;
    case Element::type_name:
        classification_.name = unicode::from_utf8(frame.text);
        classification_.key = f.integer("Index", -1);
        break;
    case Element::subtype_name:
        classification_.subtype = unicode::from_utf8(frame.text);
        classification_.subkey = f.integer("Index", -1);
        break;
    case Element::suppliers: {
        std::vector<NamedValue> supplier;
        bool assigned = false;
        for (const auto name : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"}) {
            auto value = f.text(name, u"");
            assigned |= !value.empty();
            supplier.push_back({name, std::move(value)});
        }
        if (supplier_) rows_.update("Suppliers", *supplier_, supplier);
        else if (assigned) {
            supplier.push_back({"SourceLocator", u""});
            (void)rows_.append("Suppliers", variant_.part, "Suppliers", supplier);
        }
        break;
    }
    case Element::user: {
        constexpr std::string_view types[]{"Text", "Link"};
        std::vector<NamedValue> values{{"Name", f.text("Name", u"")}, {"Value", f.text("Text", u"")}, {"Type", choice(f, "Type", types)}};
        if (pcb_) values.insert(values.end(), {{"Show", 0}, {"Align", 0}, {"Horz", 0}, {"Vert", 0}, {"X", 0.}, {"Y", 0.}, {"Angle", 0.}});
        (void)rows_.append("ComponentUserField", users_, "UserField", values);
        break;
    }
    case Element::library_path: {
        auto path = f.text("Path", u"");
        auto variable = f.text("Var", path);
        variant_.library_path.emplace(std::move(path), std::move(variable));
        break;
    }
    case Element::group: group(frame); break;
    case Element::pin: pin(f); break;
    case Element::pin_font: pin_font_ = read_pin_font(f, units_, physical_width_); break;
    case Element::drawing: drawing(frame); break;
    case Element::point: points_.push_back(required_point(f, units_)); break;
    case Element::line: lines_.push_back(unicode::from_utf8(frame.text)); break;
    case Element::attachment: variant_.pattern_style = f.required("Style").text(); break;
    case Element::connection:
        variant_.pad_connections.push_back({f.required("X").integer(), f.required("Y").integer()});
        break;
    default: break;
    }
    f.finish();
}

void XmlCachedSymbol::text(std::string_view value, xml::Position at) {
    collect_text(frames_.back(), value, at);
}

void XmlCachedSymbol::finish_part(XMLFields& f) {
    (void)f.integer("Id", 0);
    rows_.update(part_type, variant_.part, {{"Name", f.text("Name", u"")}, {"RefDes", f.text("RefDes", u"")},
        {"PartName", f.text("PartName", u"")}, {"PartType", choice(f, "PartType", part_types)},
        {"Type", choice(f, "Type", symbol_types)}, {"ShowNumbers", choice(f, "ShowNumbers", show)},
        {pcb_ ? "Number1" : "HierarchyPage", f.integer("Int1", 0)}, {"Number2", f.integer("Int2", 0)},
        {"Width", units_.to_shared(f.number("Width", 0.))}, {"Height", units_.to_shared(f.number("Height", 0.))},
        {"LockProperties", f.boolean("LockTypeChange", false)}, {"Value", f.text("Value", u"")},
        {"Manufacturer", f.text("Manufacturer", u"")}, {"Datasheet", f.text("Datasheet", u"")},
        {"SubfolderIndex", f.integer("SubFolderIndex", -1)}});
    read_xml_classifications(rows_, variant_.part, part_type, rows_, catalogue_, std::move(category_name_),
        category_key_, categories_, classifications_);
    for (const auto& use : group_uses_) {
        const auto found = group_keys_.find(use.key);
        if (found == group_keys_.end()) {
            rows_.update(use.type, use.source, {{std::string(group_field_), UnresolvedReference{{{"Index", use.key}}}}});
            if (empty_cached_symbol_group(pcb_, group_count_, use.key))
                notice("empty-cached-symbol-group", "Retained group zero for a symbol with no groups.", Severity::info);
            else notice("unresolved-local-reference", "A symbol group is unavailable.", Severity::warning);
        } else if (found->second) rows_.resolve(use.source, group_field_, *found->second);
    }
}

void XmlCachedSymbol::group(Frame& frame) {
    auto& f = frame.fields;
    const auto key = group_key(f, group_count_++, frame.at);
    const auto p = offset(f, units_);
    auto [entry, inserted] = group_keys_.try_emplace(key);
    if (!inserted) throw xml::Error(frame.at, "duplicate group Id");
    if (!f.boolean("Enabled", true)) {
        notice("local-group-normalization", "Removed an inactive local group; members remain ungrouped.", Severity::info);
        return;
    }
    if (pcb_) entry->second = rows_.append("PcbLocalGroup", groups_, "pt", {{"Enabled", true}, {"X", p.x}, {"Y", p.y}});
    else entry->second = rows_.append("LocalGroup", groups_, "pt", {{"Enabled", true}, {"Id", active_group_count_++}, {"X", p.x}, {"Y", p.y}});
}

void XmlCachedSymbol::pin(XMLFields& f) {
    (void)f.integer("Id", pin_count_++);
    auto values = read_pin_fields(f, units_, pin_font_);
    values.push_back({"Enabled", true});
    values.push_back({"Pad", f.integer("PadId", -1)});
    const auto node = rows_.append(pin_type_, pins_, "Pin", values);
    const auto group_key = f.integer("Group", -1);
    if (group_key >= 0) group_uses_.push_back({node, pin_type_, group_key});
}

void XmlCachedSymbol::drawing(Frame& frame) {
    auto& f = frame.fields;
    (void)f.integer("Id", drawing_count_++);
    const auto kind = choice(f, "Type", drawing_types);
    std::vector<NamedValue> values;
    if (pcb_) {
        values = component::new_drawing(10).values;
        values.insert(values.end(), {{"ShowPart", false}, {"MarkingGenerated", false}});
    }
    values.insert(values.end(), {{"Type", kind}, {"Locked", f.boolean("Locked", false)}, {"PenWidth", units_.to_shared(f.number("LineWidth", 0.))}});
    const auto node = rows_.append(drawing_type_, drawings_, "Shape", values);
    const auto vertices = rows_.append("Points", node, "Points_New");
    for (const auto p : points_) (void)rows_.append("Point", vertices, "pt", {{"X", p.x}, {"Y", p.y}});
    const auto lines = rows_.append("TextLines", node, "TextLine");
    if (kind == 10) {
        auto style = text_fields(f, units_, physical_width_);
        if (pcb_) for (auto& item : style) if (item.name == "UserField") item.name = "FontType";
        rows_.update(drawing_type_, node, style);
        for (auto& line : lines_) (void)rows_.append("TextLine", lines, "pt", {{"Text", std::move(line)}});
    } else if (f.has("Lines")) throw xml::Error(frame.at, "only symbol text can contain text lines");
    const auto group_key = f.integer("Group", -1);
    if (group_key >= 0) group_uses_.push_back({node, drawing_type_, group_key});
}

} // namespace diptrace::detail
