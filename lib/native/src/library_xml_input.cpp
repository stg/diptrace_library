#include <diptrace/detail/library_xml_input.hpp>
#include "xml_pad_mask.hpp"
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/text_model.hpp>
#include <diptrace/unicode.hpp>
#include <algorithm>
#include <array>
#include <list>
#include <set>

namespace diptrace::detail {
namespace {
#include "generated/physical_xml_vocabulary.inc"
using Node = LibraryImport::Node;
Node catalogue(LibraryImport& builder, Node library, std::string_view kind) {
    if (const auto node = builder.child(library, kind)) {
        if (!builder.children(*node).empty()) throw std::logic_error("XML import requires an empty catalogue");
        return *node;
    }
    return builder.append("Categories", library, kind);
}
constexpr std::string_view style_names[]{
    "PadWidth", "PadHeight", "PadHole", "PadHoleH", "PadShape_X", "PadShape_Y", "PadCorner", "PadShape", "PadHoleType",
    "PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide", "CustomSwell_New", "CustomShrink_New",
    "TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State", "SurfacePad", "Sided"};
void put(RecordInit& target, std::string name, Value value) {
    for (auto& item : target.values) if (item.name == name) { item.value = std::move(value); return; }
    target.values.push_back({std::move(name), std::move(value)});
}
RecordInit& collection(RecordInit& owner, std::string_view name, std::string_view type) {
    for (auto& item : owner.children) if (item.name == name) return item.record;
    owner.children.push_back({std::string(name), {std::string(type), {}, {}}}); return owner.children.back().record;
}
double real(const Value& value) {
    if (const auto* number = std::get_if<double>(&value)) return *number;
    if (const auto* integer = std::get_if<std::int64_t>(&value)) return static_cast<double>(*integer);
    throw std::logic_error("style dimension is not numeric");
}

double length_with_default(double displayed, LengthScale scale, double default_length) {
    // Both an omitted dimension and an explicit wire value for that default
    // describe the same length, even when divide then multiply shifts a bit.
    return displayed == scale.from_shared(default_length) ? default_length : scale.to_shared(displayed);
}

void scale_supplied(RecordInit& record, LibraryImport& output, const LengthScale& scale) {
    for (auto& item : record.values) {
        if (output.definition(record.type, item.name).unit != "shared length") continue;
        const auto displayed = real(item.value);
        const auto segment = std::ranges::find(xml_pad_segment_lengths, item.name, &XmlPadSegmentLength::field);
        if (segment != std::end(xml_pad_segment_lengths))
            item.value = length_with_default(displayed, scale, segment->default_length);
        else if (item.name == "PadHole" || item.name == "PadHoleH")
            item.value = length_with_default(displayed, scale, -1.);
        else item.value = scale.to_shared(displayed);
    }
    for (auto& item : record.children) scale_supplied(item.record, output, scale);
}
void overlay(RecordInit& target, RecordInit source) {
    for (auto& item : source.values) put(target, std::move(item.name), std::move(item.value));
    for (auto& item : source.children) {
        if (item.name == "PadTerminal") { target.children.push_back(std::move(item)); continue; }
        auto found = std::find_if(target.children.begin(), target.children.end(), [&](const auto& row) { return row.name == item.name; });
        if (found == target.children.end()) target.children.push_back(std::move(item)); else found->record = std::move(item.record);
    }
}
std::string folded(std::string_view value) {
    std::string result(value);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c+('a'-'A'));
    return result;
}
std::int64_t shape(XMLValue value, bool terminal) {
    if (value.raw().empty()) return terminal ? -1 : 5;
    const auto name = folded(value.raw());
    if (terminal && name == "none") return -1;
    for (const auto& [code, label] : pad_shapes)
        if (!(terminal && code == 20) && name == folded(label)) return code;
    return value.choice({});
}
std::int64_t choice(XMLFields& source, std::string_view name, std::span<const std::string_view> labels, std::int64_t fallback) {
    const auto value = source.take(name); return value ? value->choice(labels) : fallback;
}
enum class Part { root, scalar, categories, category, types, type, subtypes, subtype,
                  styles, style, main, terminals, terminal, mask, points, point, segments, segment };
struct RawStyle { std::u16string name; RecordInit record; bool main = false; };
struct Frame {
    Part part;
    std::string tag;
    XMLFields fields;
    xml::Position position;
    std::string text;
    std::optional<Node> node;
    RecordInit* target = nullptr;
    RawStyle* style = nullptr;
    std::int64_t ordinal = 0;
    std::set<std::int64_t> keys;
    Frame(Part kind, std::string_view name, std::span<const xml::Attribute> attributes,
          const XMLVocabulary& vocabulary, xml::Position at)
        : part(kind), tag(name), fields(attributes, vocabulary, name, at), position(at) {}
};
class Resources final : public xml::Events {
    LibraryImport& output;
    const LibraryXMLGrammar& grammar;
    RecordInit defaults;
    LibraryXMLResources result;
    std::vector<Frame> frames;
    std::list<RawStyle> styles;
    unsigned skipped = 0;
    bool root = false;
    [[noreturn]] static void error(xml::Position at, std::string message) { throw xml::Error(at, std::move(message)); }
    Frame& push(Part part, std::string_view name, std::span<const xml::Attribute> attrs, xml::Position at) {
        frames.emplace_back(part, name, attrs, grammar.vocabulary, at); return frames.back();
    }
    void singleton(Frame& parent, std::string_view name, xml::Position at) { parent.fields.claim(name, at); }
    void scalar(std::string_view name, std::span<const xml::Attribute> attrs, xml::Position at) {
        (void)push(Part::scalar, name, attrs, at);
    }
    void catalogue_row(Part part, std::string_view name, std::span<const xml::Attribute> attrs,
                       xml::Position at, Node parent, std::string_view kind, std::string_view type) {
        const auto ordinal = output.children(parent, kind).size();
        const auto node = output.append(type, parent, kind, {{"Name", u""}, {"Index", static_cast<std::int64_t>(ordinal)}});
        auto& current = push(part, name, attrs, at); current.node = node; current.ordinal = static_cast<std::int64_t>(ordinal);
    }
    void stack(Frame& frame, bool terminal) {
        auto& target = *frame.target; auto& fields = frame.fields;
        const auto label = fields.take("Shape");
        if (label && label->raw().empty() && grammar.diagnostics.report)
            grammar.diagnostics.report->notices.push_back({"empty-pad-shape", std::string(grammar.format),
                "Loaded an unnamed XML pad shape.", {}, "The empty label does not identify a previous numeric code.",
                Severity::info, Operation::import_, grammar.diagnostics.file, grammar.diagnostics.label});
        const auto code = label ? shape(*label, terminal) : std::int64_t{0};
        const auto width = fields.number("Width", 0);
        put(target, terminal ? "Type" : "PadShape", code);
        put(target, terminal ? "ShapeWidth" : "PadWidth", width);
        // A circular fiducial can be written with a single copper diameter.
        put(target, terminal ? "ShapeHeight" : "PadHeight", fields.number("Height", !terminal && code == 20 ? width : 0));
        put(target, terminal ? "ShapeCorner" : "PadCorner", fields.number("Corner", 0));
        if (!terminal) {
            put(target, "PadShape_X", fields.number("XOff", 0)); put(target, "PadShape_Y", -fields.number("YOff", 0));
        }
        (void)collection(target, terminal ? "ShapePoints" : "PadPoints", "Points");
    }
    void finish_catalogue(Frame& frame, Frame& parent) {
        auto& fields = frame.fields;
        const auto alternate = fields.take("Index");
        const auto preferred = fields.take("Number");
        const auto index = preferred ? preferred->integer() : alternate ? alternate->integer() : frame.ordinal;
        if (preferred && alternate && alternate->integer() != index) error(frame.position, "conflicting catalogue keys");
        if (!parent.keys.insert(index).second) error(frame.position, "duplicate catalogue key");
        const auto type = frame.part == Part::category ? "CatalogCategory" : frame.part == Part::type ? "CatalogType" : "CatalogSubtype";
        output.update(type, *frame.node, {{"Name", fields.text("Name", u"")}, {"Index", index}});
    }
public:
    Resources(LibraryImport& builder, Node library, RecordInit seed, const LibraryXMLGrammar& dialect,
              LibraryXMLHeader inherited = {}, std::string_view categories = "Categories")
        : output(builder), grammar(dialect), defaults(std::move(seed)),
          result{std::move(inherited), catalogue(builder, library, categories), {}} {
        std::erase_if(defaults.values, [](const auto& row) { return std::find(std::begin(style_names), std::end(style_names), row.name) == std::end(style_names); });
        std::erase_if(defaults.children, [](const auto& row) { return row.name != "PadPoints" && row.name != "PadMask_TopSegments" && row.name != "PadMask_BotSegments"; });
    }
    void start(std::string_view name, std::span<const xml::Attribute> attrs, xml::Position at) override {
        if (skipped) { ++skipped; return; }
        if (frames.empty()) {
            if (root || name != "Library") error(at, "expected one Library root");
            root = true; (void)push(Part::root, name, attrs, at); return;
        }
        auto& parent = frames.back();
        if (parent.part == Part::scalar) error(at, "unexpected nested scalar content");
        if (parent.part == Part::root) {
            if (name == "Categories" || name == "PadStyles") {
                singleton(parent, name, at); auto& current = push(name == "Categories" ? Part::categories : Part::styles, name, attrs, at);
                if (name == "Categories") current.node = result.categories;
            } else if (std::find(grammar.deferred_collections.begin(), grammar.deferred_collections.end(), name) != grammar.deferred_collections.end()) {
                singleton(parent, name, at); skipped = 1;
            } else scalar(name, attrs, at);
        } else if (parent.part == Part::categories && name == "Category") {
            catalogue_row(Part::category, name, attrs, at, *parent.node, "Category", "CatalogCategory");
        } else if (parent.part == Part::types && name == "Type") {
            catalogue_row(Part::type, name, attrs, at, *parent.node, "Type", "CatalogType");
        } else if (parent.part == Part::subtypes && name == "SubType") {
            catalogue_row(Part::subtype, name, attrs, at, *parent.node, "Subtype", "CatalogSubtype");
        } else if ((parent.part == Part::category && name == "Types") || (parent.part == Part::type && name == "SubTypes")) {
            const auto node = parent.node; singleton(parent, name, at);
            push(name == "Types" ? Part::types : Part::subtypes, name, attrs, at).node = node;
        } else if (parent.part == Part::category || parent.part == Part::type || parent.part == Part::subtype) {
            scalar(name, attrs, at);
        } else if (parent.part == Part::styles && name == "PadStyle") {
            styles.push_back({{}, {defaults.type, {}, {}}, false});
            auto& current = push(Part::style, name, attrs, at); current.style = &styles.back(); current.target = &styles.back().record;
        } else if (parent.part == Part::style && (name == "MainStack" || name == "Terminals" || name == "MaskPaste")) {
            const auto target = parent.target; const auto style = parent.style; singleton(parent, name, at);
            const auto part = name == "MainStack" ? Part::main : name == "Terminals" ? Part::terminals : Part::mask;
            auto& current = push(part, name, attrs, at); current.target = target; current.style = style;
            if (part == Part::main) style->main = true;
        } else if (parent.part == Part::terminals && name == "Terminal") {
            auto* owner = parent.target;
            owner->children.push_back({"PadTerminal", {"PadTerminal", {}, {}}});
            auto& current = push(Part::terminal, name, attrs, at); current.target = &owner->children.back().record;
        } else if ((parent.part == Part::main || parent.part == Part::terminal) && name == "Points") {
            auto* target = &collection(*parent.target, parent.part == Part::main ? "PadPoints" : "ShapePoints", "Points");
            singleton(parent, name, at); push(Part::points, name, attrs, at).target = target;
        } else if (parent.part == Part::points && (name == "Item" || name == "Point")) {
            const auto target = parent.target; push(Part::point, name, attrs, at).target = target;
        } else if (parent.part == Part::mask && (name == "TopSegments" || name == "BotSegments")) {
            auto* target = &collection(*parent.target, name == "TopSegments" ? "PadMask_TopSegments" : "PadMask_BotSegments", "PasteSegments");
            singleton(parent, name, at); push(Part::segments, name, attrs, at).target = target;
        } else if (parent.part == Part::segments && name == "Item") {
            const auto target = parent.target; push(Part::segment, name, attrs, at).target = target;
        } else if (parent.part == Part::style || parent.part == Part::main || parent.part == Part::terminal || parent.part == Part::mask
                   || parent.part == Part::point || parent.part == Part::segment) scalar(name, attrs, at);
        else error(at, "unexpected XML resource record: "+std::string(name));
    }
    void end(std::string_view, xml::Position at) override {
        if (skipped) { --skipped; return; }
        auto& current = frames.back(); auto& fields = current.fields;
        if (current.part == Part::scalar) {
            fields.finish();
            auto& parent = frames[frames.size()-2];
            parent.fields.insert(current.tag, std::move(current.text),
                xml_content_role(grammar.vocabulary, parent.tag, current.tag), current.position);
        } else if (current.part == Part::root) {
            const auto type = unicode::from_utf8(grammar.source_type);
            const auto declared = grammar.implicit_type ? fields.text("Type", type) : fields.required("Type").text();
            if (declared != type) error(at, "unexpected library type");
            result.header.name = fields.text("Name", u""); result.header.hint = fields.text("Hint", u"");
            if (const auto version = fields.take("Version")) result.header.version = unicode::to_utf8(version->text());
            if (const auto selected = fields.take("Units")) {
                const auto units = selected->text();
                if (units != u"mm" && units != u"mil" && units != u"inch") error(at, "XML length units must be mm, mil or inch");
                result.header.units = length_unit(unicode::to_utf8(units));
            }
            if (const auto token = fields.take("UID32")) (void)token->integer();
        } else if (current.part == Part::category || current.part == Part::type || current.part == Part::subtype) {
            finish_catalogue(current, frames[frames.size()-2]);
        } else if (current.part == Part::style) {
            current.style->name = fields.required("Name").text();
            if (!current.style->main) error(at, "pad style requires MainStack");
            constexpr std::string_view types[]{"Surface", "Through"}, sides[]{"Top", "Bottom"}, holes[]{"Round", "Obround"};
            const auto type = choice(fields, "Type", types, 1), side = choice(fields, "Side", sides, 0);
            if ((type != 0 && type != 1) || (side != 0 && side != 1)) error(at, "unsupported pad type or side");
            auto& target = *current.target;
            put(target, "SurfacePad", type == 0); put(target, "Sided", side == 1);
            put(target, "PadHoleType", choice(fields, "HoleType", holes, 0));
            const auto hole = fields.take("Hole");
            const auto height = fields.take("HoleH");
            if (hole) put(target, "PadHole", hole->number());
            if (height || hole) put(target, "PadHoleH", height ? height->number() : hole->number());
        } else if (current.part == Part::main) stack(current, false);
        else if (current.part == Part::terminal) {
            auto& target = *current.target;
            put(target, "X", fields.number("X", 0)); put(target, "Y", -fields.number("Y", 0)); put(target, "Angle", fields.number("Angle", 0));
            stack(current, true);
        } else if (current.part == Part::point) {
            current.target->children.push_back({"pt", {"Point", {{"X", fields.required("X").number()}, {"Y", -fields.required("Y").number()}}, {}}});
        } else if (current.part == Part::segment) {
            current.target->children.push_back({"pt", {"PasteSegment", {{"X1", fields.required("X1").number()}, {"Y1", -fields.required("Y1").number()},
                {"X2", fields.required("X2").number()}, {"Y2", -fields.required("Y2").number()}}, {}}});
        } else if (current.part == Part::mask) {
            for (auto& item : read_xml_pad_mask(fields)) put(*current.target, std::move(item.name), std::move(item.value));
        }
        if (current.part != Part::scalar) fields.finish();
        frames.pop_back();
    }
    void text(std::string_view content, xml::Position at) override {
        if (skipped || frames.empty()) return;
        if (frames.back().part == Part::scalar) frames.back().text.append(content);
        else if (!std::all_of(content.begin(), content.end(), [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }))
            error(at, "unexpected XML resource text");
    }
    void comment(std::string_view, xml::Position at) override { if (!skipped && !frames.empty()) error(at, "unsupported comment inside an XML resource"); }
    void instruction(std::string_view, std::string_view, xml::Position at) override { if (!skipped && !frames.empty()) error(at, "unsupported instruction inside an XML resource"); }
    LibraryXMLResources finish() {
        const LengthScale scale(result.header.units);
        for (auto& source : styles) {
            scale_supplied(source.record, output, scale);
            auto current = defaults;
            const auto surface = std::ranges::find(source.record.values, "SurfacePad", &NamedValue::name);
            const auto shape = std::ranges::find(source.record.values, "PadShape", &NamedValue::name);
            // The diameter is active for a fiducial even on a surface style.
            const bool inactive = grammar.format == "dchxml" && std::get<bool>(surface->value)
                && std::get<std::int64_t>(shape->value) != 20;
            const auto drill = inactive ? -1. : 0.;
            put(current, "PadHole", drill);
            put(current, "PadHoleH", drill);
            overlay(current, std::move(source.record));
            result.pad_style_order.push_back(source.name);
            if (!result.pad_styles.emplace(std::move(source.name), std::move(current)).second)
                throw std::invalid_argument("duplicate pad style name");
        }
        return std::move(result);
    }
};

constexpr std::string_view embedded_path[]{"Library", "Library"};
struct LibraryResourceBoundary {};

class EmbeddedLibrary final : public xml::Events {
    xml::Events& decoder_;
    xml::Events* observer_;
    std::span<const std::string_view> path_;
    bool stop_at_boundary_;
    std::size_t depth_ = 0, matched_ = 0;
    bool inside_ = false;
public:
    bool found = false;
    explicit EmbeddedLibrary(xml::Events& decoder, xml::Events* observer = nullptr,
            std::span<const std::string_view> path = embedded_path, bool stop_at_boundary = false)
        : decoder_(decoder), observer_(observer), path_(path), stop_at_boundary_(stop_at_boundary) {
        if (path_.empty()) throw std::invalid_argument("an XML library path must include the document root");
    }
    void start(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) override {
        ++depth_;
        if (depth_ == 1 && name != path_.front()) throw xml::Error(at, "unexpected enclosing XML root");
        if (depth_ == matched_ + 1 && depth_ <= path_.size() && name == path_[matched_]) {
            ++matched_;
            if (matched_ == path_.size()) {
                if (found) throw xml::Error(at, "duplicate embedded Library");
                found = true;
                inside_ = true;
            }
        }
        if (inside_) {
            decoder_.start(name, attributes, at);
            if (observer_) observer_->start(name, attributes, at);
        }
    }
    void end(std::string_view name, xml::Position at) override {
        if (inside_) {
            decoder_.end(name, at);
            if (observer_) observer_->end(name, at);
        }
        if (depth_ == matched_) {
            if (matched_ == path_.size()) {
                if (stop_at_boundary_) throw LibraryResourceBoundary{};
                inside_ = false;
            }
            --matched_;
        }
        --depth_;
    }
    void text(std::string_view text, xml::Position at) override {
        if (inside_) {
            decoder_.text(text, at);
            if (observer_) observer_->text(text, at);
        }
    }
    void comment(std::string_view text, xml::Position at) override {
        if (inside_) {
            decoder_.comment(text, at);
            if (observer_) observer_->comment(text, at);
        }
    }
    void instruction(std::string_view target, std::string_view text, xml::Position at) override {
        if (inside_) {
            decoder_.instruction(target, text, at);
            if (observer_) observer_->instruction(target, text, at);
        }
    }
};
}
LibraryXMLResources read_library_xml_resources(XmlSource input, LibraryImport& output,
        Node library, RecordInit defaults, const LibraryXMLGrammar& grammar) {
    try {
        Resources decoder(output, library, std::move(defaults), grammar);
        input.parse(decoder);
        return decoder.finish();
    }
    catch (...) { output.assembler().abort(); throw; }
}
bool parse_embedded_xml_library(XmlSource input, xml::Events& events) {
    EmbeddedLibrary selected(events);
    input.parse(selected);
    return selected.found;
}
std::optional<LibraryXMLResources> read_xml_library_resources_at(XmlSource input,
        LibraryImport& output, Node library, RecordInit defaults, const LibraryXMLGrammar& grammar,
        const LibraryXMLHeader& inherited, std::span<const std::string_view> path, std::string_view categories) {
    try {
        Resources decoder(output, library, std::move(defaults), grammar, inherited, categories);
        EmbeddedLibrary selected(decoder, nullptr, path, true);
        try { input.parse(selected); }
        catch (const LibraryResourceBoundary&) {} // The selected subtree is closed.
        if (!selected.found) return {};
        return decoder.finish();
    } catch (...) { output.assembler().abort(); throw; }
}
std::optional<LibraryXMLResources> read_embedded_library_xml_resources(XmlSource input,
        LibraryImport& output, Node library, RecordInit defaults, const LibraryXMLGrammar& grammar,
        const LibraryXMLHeader& inherited, xml::Events* observer) {
    try {
        Resources decoder(output, library, std::move(defaults), grammar, inherited);
        EmbeddedLibrary selected(decoder, observer);
        input.parse(selected);
        if (!selected.found) return {};
        return decoder.finish();
    } catch (...) { output.assembler().abort(); throw; }
}
namespace {
void negate_style_value(RecordInit& row, std::string_view name) {
    const auto value = std::ranges::find(row.values, name, &NamedValue::name);
    if (value != row.values.end()) std::get<double>(value->value) *= -1.;
}

void reflect_pad_style(RecordInit& style) {
    negate_style_value(style, "PadShape_X");
    for (auto& value : style.values) {
        if (value.name == "TopMask_State") value.name = "BotMask_State";
        else if (value.name == "BotMask_State") value.name = "TopMask_State";
        else if (value.name == "TopPaste_State") value.name = "BotPaste_State";
        else if (value.name == "BotPaste_State") value.name = "TopPaste_State";
    }
    for (auto& child : style.children) {
        auto& row = child.record;
        if (child.name == "PadPoints") {
            for (auto& point : row.children) negate_style_value(point.record, "X");
        } else if (child.name == "PadTerminal") {
            negate_style_value(row, "X");
            negate_style_value(row, "Angle");
            for (auto& contour : row.children) if (contour.name == "ShapePoints")
                for (auto& point : contour.record.children) negate_style_value(point.record, "X");
        } else if (child.name == "PadMask_TopSegments" || child.name == "PadMask_BotSegments") {
            child.name = child.name == "PadMask_TopSegments" ? "PadMask_BotSegments" : "PadMask_TopSegments";
            for (auto& segment : row.children) for (auto& value : segment.record.values) {
                if (value.name != "X1" && value.name != "X2") continue;
                value.name = value.name == "X1" ? "X2" : "X1";
                std::get<double>(value.value) *= -1.;
            }
        }
    }
}
} // namespace

void apply_library_pad_style(LibraryImport& output, Node owner, bool individual, const RecordInit& source,
                            std::string_view pad_type, bool keep_empty_contour, bool reflect) {
    try {
        auto reflected = reflect ? source : RecordInit{};
        if (reflect) reflect_pad_style(reflected);
        const auto& style = reflect ? reflected : source;
        const auto mapped = [&](std::string_view name) -> std::string_view {
            if (!individual) return name;
            for (const auto [own, placed] : {std::pair{"PadWidth", "PadWidth_New"}, {"PadHeight", "PadHeight_New"}, {"PadShape", "PadShape_New"},
                    {"TopMask_State", "DisableTopMask"}, {"BotMask_State", "DisableBottomMask"}, {"TopPaste_State", "DisableTopPaste"}, {"BotPaste_State", "DisableBottomPaste"},
                    {"PadPoints", "PadPoints_New"}}) if (name == own) return placed;
            return name;
        };
        for (const auto& child : style.children) {
            const auto kind = mapped(child.name);
            if (child.name == "PadTerminal") {
                if (!output.children(owner, kind).empty()) throw std::logic_error("style application requires an empty terminal collection");
            } else if (const auto existing = output.child(owner, kind); existing && !output.children(*existing).empty())
                throw std::logic_error("style application requires empty geometry collections");
        }
        std::vector<NamedValue> values; values.reserve(style.values.size());
        for (const auto& value : style.values) values.push_back({std::string(mapped(value.name)), value.value});
        output.update(individual ? pad_type : "Pattern", owner, values);
        for (const auto& child : style.children) {
            const auto kind = mapped(child.name);
            if (child.name == "PadTerminal") (void)output.append_tree(child.record, owner, kind);
            else if (const auto existing = output.child(owner, kind)) {
                for (const auto& row : child.record.children) (void)output.append_tree(row.record, *existing, row.name);
            } else if (keep_empty_contour || kind != "PadPoints_New" || !child.record.children.empty())
                (void)output.append_tree(child.record, owner, kind);
        }
    } catch (...) { output.assembler().abort(); throw; }
}
XMLCatalogueAdaptation bind_xml_catalogue(LibraryImport& build, std::optional<Node> owner, std::string_view owner_type,
        Node categories, std::u16string name, std::int64_t key,
        std::optional<Node> rows, std::span<const XMLClassification> classifications, bool by_name) {
    if (by_name && name.empty()) {
        if (rows && std::ranges::any_of(classifications, [](const auto& selection) {
            return selection.key >= 0 || !selection.name.empty() || selection.subkey >= 0 || !selection.subtype.empty();
        })) return XMLCatalogueAdaptation::omitted_unnamed_classifications;
        return key != -1 || (rows && !classifications.empty())
            ? XMLCatalogueAdaptation::normalized : XMLCatalogueAdaptation::unchanged;
    }
    bool changed = false;
    const auto select = [&](std::optional<Node> source, std::string_view role, std::optional<Node> scope,
            std::string_view kind, std::string_view type, const std::u16string& label, std::int64_t index) -> std::optional<Node> {
        if (by_name && scope && !label.empty()) {
            std::optional<Node> match;
            std::set<std::int64_t> used;
            bool ambiguous = false;
            for (const auto node : build.children(*scope, kind)) {
                used.insert(build.integer(type, node, "Index"));
                if (std::get<std::u16string>(build.get(type, node, "Name")) == label) {
                    ambiguous |= match.has_value();
                    match = node;
                }
            }
            if (!ambiguous) {
                if (!match) {
                    std::int64_t first_free = 0;
                    while (used.contains(first_free)) ++first_free;
                    match = build.append(type, *scope, kind, {{"Name", label}, {"Index", first_free}});
                    changed = true;
                }
                changed |= build.integer(type, *match, "Index") != index;
                if (source) build.resolve(*source, role, *match);
                return match;
            }
        }
        return source ? select_catalogue_entry(build, *source, role, scope, kind, index, label, owner_type) : std::nullopt;
    };
    if (name.empty() && key < 0) key = -1;
    const auto category = select(owner, "Category", categories, "Category", "CatalogCategory", name, key);
    for (const auto& row : classifications) {
        const auto node = rows ? std::optional{build.append("LibraryClassification", rows, "CategoryType")} : std::nullopt;
        const auto type = select(node, "TypeDefinition", category, "Type", "CatalogType", row.name, row.key);
        (void)select(node, "SubTypeDefinition", type, "Subtype", "CatalogSubtype", row.subtype, row.subkey);
    }
    return changed ? XMLCatalogueAdaptation::normalized : XMLCatalogueAdaptation::unchanged;
}

namespace {
struct CatalogueOrder {
    std::u16string prefix, suffix;

    explicit CatalogueOrder(std::u16string_view name) : prefix(lowercase_text(name)) {
        std::erase(prefix, u' ');
        const auto last = prefix.find_last_not_of(u"0123456789");
        const auto first = last == std::u16string::npos ? 0 : last + 1;
        const auto significant = prefix.find_first_not_of(u'0', first);
        if (significant != std::u16string::npos) suffix = prefix.substr(significant);
        prefix.resize(first);
    }

    bool operator<(const CatalogueOrder& other) const {
        if (prefix != other.prefix) return prefix < other.prefix;
        if (suffix.size() != other.suffix.size()) return suffix.size() < other.suffix.size();
        return suffix < other.suffix;
    }
};

void normalize_catalogue_scope(LibraryImport& build, Node scope, std::size_t level, std::vector<std::string>& changed) {
    constexpr std::string_view kinds[]{"Category", "Type", "Subtype"};
    constexpr std::string_view types[]{"CatalogCategory", "CatalogType", "CatalogSubtype"};
    const auto rows = build.children(scope, kinds[level]);
    struct Definition { Node row; std::size_t ordinal; CatalogueOrder order; };
    std::vector<Definition> definitions;
    definitions.reserve(rows.size());
    std::set<std::u16string> names;
    bool named = true;
    for (const auto row : rows) {
        auto name = std::get<std::u16string>(build.get(types[level], row, "Name"));
        definitions.push_back({row, definitions.size(), CatalogueOrder(name)});
        named &= !name.empty() && names.insert(std::move(name)).second;
    }
    // XML name resolution cannot uniquely identify a blank or duplicated name.
    // Preserve its scoped keys and ordering so exact key/name targets stay available.
    if (named) {
        std::stable_sort(definitions.begin(), definitions.end(), [](const auto& a, const auto& b) { return a.order < b.order; });
        std::vector<Node> order;
        order.reserve(rows.size());
        bool reordered = false, rekeyed = false;
        for (const auto& entry : definitions) {
            const auto key = static_cast<std::int64_t>(order.size());
            reordered |= entry.ordinal != order.size();
            order.push_back(entry.row);
            if (build.integer(types[level], entry.row, "Index") != key) {
                build.update(types[level], entry.row, {{"Index", key}});
                rekeyed = true;
            }
        }
        if (reordered) build.assembler().reorder_children(scope, order);
        if (reordered || rekeyed) changed.push_back(build.assembler().path(scope));
    }
    if (level + 1 < std::size(kinds))
        for (const auto& entry : definitions) normalize_catalogue_scope(build, entry.row, level + 1, changed);
}
} // namespace

void normalize_library_xml_catalogue(LibraryImport& build, Node categories, const Diagnostics& diagnostics, std::string_view format) {
    std::vector<std::string> changed;
    normalize_catalogue_scope(build, categories, 0, changed);
    if (!changed.empty() && diagnostics.report)
        diagnostics.report->notices.push_back({"standalone-xml-catalogue-order", std::string(format),
            "Ordered XML catalogue names and allocated consecutive keys within each category scope.", std::move(changed),
            "Catalogue references keep their selected definitions.", Severity::info, Operation::import_,
            diagnostics.file, diagnostics.label});
}

void read_xml_classifications(LibraryImport& build, Node owner, std::string_view owner_type,
        LibraryImport& catalogue, Node categories, std::u16string name, std::int64_t key,
        Node classifications, std::span<XMLClassification> selections, bool resolve_missing_labels) {
    const auto find_key = [&](Node scope, std::string_view kind, std::string_view type, std::int64_t index) -> std::optional<Node> {
        for (const auto node : catalogue.children(scope, kind))
            if (catalogue.integer(type, node, "Index") == index) return node;
        return {};
    };
    const auto label = [&](std::string_view type, Node node) {
        return std::get<std::u16string>(catalogue.get(type, node, "Name"));
    };
    const auto category = resolve_missing_labels ? find_key(categories, "Category", "CatalogCategory", key) : std::nullopt;
    if (category && name.empty()) name = label("CatalogCategory", *category);
    const bool pattern = owner_type == "Pattern";
    build.update(owner_type, owner, {{pattern ? "Pattern_CategoryName" : "Component_CategoryName", std::move(name)},
        {pattern ? "Pattern_CategoryIndex" : "Component_CategoryIndex", key}});
    for (auto& row : selections) {
        const auto type = category ? find_key(*category, "Type", "CatalogType", row.key) : std::nullopt;
        if (type) {
            if (row.name.empty()) row.name = label("CatalogType", *type);
            if (row.subtype.empty())
                if (const auto sub = find_key(*type, "Subtype", "CatalogSubtype", row.subkey))
                    row.subtype = label("CatalogSubtype", *sub);
        }
        (void)build.append("CategoryType", classifications, "CategoryType", {{"Type", std::move(row.name)},
            {"SubType", std::move(row.subtype)}, {"TypeIndex", row.key}, {"SubTypeIndex", row.subkey}});
    }
}

double xml_font_stroke(double width, LengthScale units, bool physical) {
    if (width >= 0) return physical ? units.to_shared(width) : width;
    if (physical || width == -1 || width == -2 || width == -3) return width;
    return round_integral(std::clamp(units.to_shared(width), -3., -1.));
}

std::vector<NamedValue> read_xml_pad_mask(XMLFields& fields, std::optional<LengthScale> units) {
    struct State { const char* name; const char* style; const char* pad; std::span<const std::string_view> labels; };
    constexpr State states[]{{"TopMask", "TopMask_State", "DisableTopMask", mask_states},
        {"BotMask", "BotMask_State", "DisableBottomMask", mask_states}, {"TopPaste", "TopPaste_State", "DisableTopPaste", paste_states},
        {"BotPaste", "BotPaste_State", "DisableBottomPaste", paste_states}};
    std::vector<NamedValue> result;
    for (const auto& field : states) {
        if (const auto item = fields.take(field.name)) result.push_back({units ? field.pad : field.style, item->choice(field.labels)});
        else if (!units) result.push_back({field.style, std::int64_t{0}});
    }
    if (const auto percent = fields.take("Segment_Percent")) result.push_back({"PadMask_Percent", percent->number()});
    else if (!units) result.push_back({"PadMask_Percent", 50.});
    for (const auto& [name, own, default_length] : xml_pad_segment_lengths) {
        if (const auto item = fields.take(name)) {
            const auto length = item->number();
            result.push_back({std::string(own), units ? length_with_default(length, *units, default_length) : length});
        }
    }
    for (const auto& [name, own] : {std::pair{"CustomSwell", "CustomSwell_New"}, {"CustomShrink", "CustomShrink_New"}}) {
        if (const auto item = fields.take(name)) {
            const auto length = item->number();
            result.push_back({own, units ? units->to_shared(length) : length});
        } else if (units) result.push_back({own, -1000.});
    }
    return result;
}
} // namespace diptrace::detail
