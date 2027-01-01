#include "component_xml_resources.hpp"
#include "component_input.hpp"
#include "xml_footprint_input.hpp"

#include <diptrace/component.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/pattern.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <set>

namespace diptrace::detail {
namespace {
#include "generated/component_revisions.inc"

using Node = LibraryImport::Node;
using Owners = std::map<std::u16string_view, std::vector<ComponentXmlAttachment*>, std::less<>>;

bool component_xml_legacy_group_positions(std::string_view declaration) {
    const auto application = xml_application(declaration, component_xml_input_families,
        component_xml_default_input, "component", "elixml");
    return application.parts[0] == "4" && application.parts[1] == "9";
}

void notice(const Diagnostics& diagnostics, std::string rule, std::string message) {
    if (diagnostics.report) diagnostics.report->notices.push_back({std::move(rule), "elixml", std::move(message), {},
        "attached footprint definitions and pad properties are retained", Severity::info, Operation::import_,
        diagnostics.file, diagnostics.label});
}

struct FootprintDefinition {
    std::u16string key;
    bool occupied;
};

bool has_saved_footprint_settings(LibraryImport& build, Node pattern) {
    if (const auto shapes = build.child(pattern, "Shapes"); shapes && !build.children(*shapes, "Shape").empty())
        return true;
    // Measure authored fields after reading the definition. This uses the
    // same coordinate conversion, style selection and defaults as named
    // attachments. Compatibility extents and catalogue indices are excluded.
    constexpr std::string_view fields[]{
        "Type", "PatternOrientation", "LockProperties", "Number1", "Number2", "Spacing1", "Spacing2", "Spacing3",
        "OriginX", "OriginY", "OriginCross", "OriginCircle", "OriginCommon", "OriginCourtyard",
        "PadWidth", "PadHeight", "PadShape", "PadHole", "PadHoleH", "PadHoleType", "SurfacePad", "PadCorner",
        "PadShape_X", "PadShape_Y", "Sided", "TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State",
        "CustomSwell_New", "CustomShrink_New"
    };
    const auto& blank = blank_component_footprint();
    if (std::ranges::any_of(fields, [&](auto field) { return build.get("Pattern", pattern, field) != blank.get(field); }))
        return true;
    const auto model = build.child(pattern, "Model3D");
    return model && has_footprint_model_settings(build, *model);
}

class PatternIndex final : public xml::Events {
    enum class Scalar { none, key, name, drawing_type, path };
    enum class Collection { none, pads, drawings, holes, dimensions, fields, model, groups, possible_names, category };
    std::size_t depth_ = 0;
    bool in_patterns_ = false, occupied_ = false, drawing_ = false, filename_ = false;
    Collection collection_ = Collection::none;
    Scalar scalar_ = Scalar::none;
    std::size_t scalar_depth_ = 0;
    std::optional<std::u16string> key_;
    std::string content_;
    void track(Scalar scalar) {
        scalar_ = scalar;
        scalar_depth_ = depth_;
        content_.clear();
    }
    static std::optional<std::string_view> attribute(std::span<const xml::Attribute> attrs, std::string_view name) {
        for (const auto& item : attrs) if (item.name == name) return item.value;
        return {};
    }
    static bool active_drawing(std::string_view type, xml::Position at) {
        return xml_pattern_drawing_type(XMLValue(type, XMLRole::text, at)) > 0;
    }
    static constexpr std::string_view metadata[] = {"Name", "Name_Description", "Name_Unique", "Manufacturer"};
public:
    std::vector<FootprintDefinition> definitions;
    void start(std::string_view name, std::span<const xml::Attribute> attrs, xml::Position at) override {
        ++depth_;
        if (depth_ == 2) in_patterns_ = name == "Patterns";
        if (!in_patterns_) return;
        if (depth_ == 3) {
            if (name != "Pattern") throw xml::Error(at, "expected an embedded Pattern");
            key_.reset();
            occupied_ = std::ranges::any_of(metadata, [&](auto field) { return !attribute(attrs, field).value_or("").empty(); });
            if (const auto key = attribute(attrs, "PatternStyle")) key_ = unicode::from_utf8(*key);
        } else if (depth_ == 4) {
            if (name == "PatternStyle") {
                if (key_) throw xml::Error(at, "duplicate PatternStyle");
                track(Scalar::key);
            }
            if (occupied_) return;
            if (std::ranges::find(metadata, name) != std::ranges::end(metadata)) track(Scalar::name);
            else if (name == "RecoveryCode") {
                occupied_ = attribute(attrs, "Generator") == "N" || attribute(attrs, "Model") == "N";
                if (!occupied_) track(Scalar::name);
            } else if (name == "Category") {
                occupied_ = !attribute(attrs, "Name").value_or("").empty();
                collection_ = Collection::category;
            } else if (name == "Pads") collection_ = Collection::pads;
            else if (name == "Shapes") collection_ = Collection::drawings;
            else if (name == "Holes") collection_ = Collection::holes;
            else if (name == "Dimensions") collection_ = Collection::dimensions;
            else if (name == "AddFields") collection_ = Collection::fields;
            else if (name == "Model3D") collection_ = Collection::model;
            else if (name == "Groups") collection_ = Collection::groups;
            else if (name == "PossibleNames") collection_ = Collection::possible_names;
        } else if (!occupied_ && depth_ == 5) {
            occupied_ = (collection_ == Collection::pads && name == "Pad")
                || (collection_ == Collection::holes && name == "Hole")
                || (collection_ == Collection::dimensions && name == "Dimension")
                || (collection_ == Collection::fields && name == "AddField")
                || (collection_ == Collection::possible_names && name == "PossibleName");
            drawing_ = collection_ == Collection::drawings && name == "Shape";
            filename_ = collection_ == Collection::model && name == "Filename";
            if (drawing_) occupied_ = active_drawing(attribute(attrs, "Type").value_or("None"), at);
            if (filename_) occupied_ = !attribute(attrs, "Path").value_or("").empty();
            if (collection_ == Collection::groups && (name == "Group" || name == "Item"))
                occupied_ = XMLValue(attribute(attrs, "Enabled").value_or("Y"), XMLRole::boolean, at).boolean();
            if (collection_ == Collection::category && name == "Name") track(Scalar::name);
        } else if (!occupied_ && depth_ == 6) {
            if (drawing_ && name == "Type") track(Scalar::drawing_type);
            if (filename_ && name == "Path") track(Scalar::path);
        }
    }
    void end(std::string_view, xml::Position at) override {
        if (scalar_ != Scalar::none && depth_ == scalar_depth_) {
            switch (scalar_) {
            case Scalar::key: key_ = unicode::from_utf8(content_); break;
            case Scalar::name: case Scalar::path: occupied_ |= !content_.empty(); break;
            case Scalar::drawing_type: occupied_ |= active_drawing(content_, at); break;
            case Scalar::none: break;
            }
            scalar_ = Scalar::none;
        } else if (in_patterns_ && depth_ == 3) {
            if (!key_) throw xml::Error(at, "missing PatternStyle");
            definitions.push_back({std::move(*key_), occupied_});
        }
        if (depth_ == 5) drawing_ = filename_ = false;
        if (depth_ == 4) collection_ = Collection::none;
        if (depth_ == 2) in_patterns_ = false;
        --depth_;
    }
    void text(std::string_view value, xml::Position) override {
        if (scalar_ != Scalar::none) content_.append(value);
    }
};

class FootprintRows final : public xml::Events {
    LibraryImport& build_;
    LibraryImport& catalogue_;
    const LibraryXMLResources& resources_;
    const std::vector<FootprintDefinition>& definitions_;
    const Owners& owners_;
    const Diagnostics& diagnostics_;
    const bool physical_width_;
    const bool derive_missing_group_axes_;
    std::set<std::u16string> used_styles_;
    std::size_t depth_ = 0, ordinal_ = 0;
    bool in_patterns_ = false;
    struct Reader {
        std::unique_ptr<XmlFootprintInput> input;
        ComponentXmlAttachment* attachment;
        std::optional<Node> candidate{};
    };
    std::vector<Reader> current_;
    std::vector<Node> empty_attachments_;
    std::unique_ptr<LibraryImport> inactive_;

    void begin_unused() {
        inactive_ = std::make_unique<LibraryImport>(component::schema(), component_import_prototype);
        const auto doc = inactive_->append("ComponentDocument");
        const auto library = inactive_->append("ComponentLibrary", doc, "Library", {{"Name", u""}, {"Hint", u""}});
        const auto entries = inactive_->append("LibraryComponents", library, "Components");
        const auto owner = inactive_->append_tree(component::new_component(), entries, "Component");
        const auto pattern = inactive_->append_tree(component::new_pattern(), owner, "Pattern");
        current_.push_back({std::make_unique<XmlFootprintInput>(*inactive_, pattern, resources_, physical_width_,
            diagnostics_, "elixml", used_styles_, &catalogue_, XmlFootprintTarget::library, derive_missing_group_axes_), nullptr});
    }

    void add_readers() {
        const auto& definition = definitions_.at(ordinal_);
        const auto found = owners_.find(definition.key);
        if (found == owners_.end()) { begin_unused(); return; }
        for (auto* request : found->second) {
            const auto pattern = build_.append_tree(component::new_pattern(), request->owner, "Pattern");
            const auto candidate = definition.occupied || request->connected ? std::nullopt : std::optional{pattern};
            current_.push_back({std::make_unique<XmlFootprintInput>(build_, pattern, resources_, physical_width_,
                diagnostics_, "elixml", used_styles_, &catalogue_, XmlFootprintTarget::library, derive_missing_group_axes_),
                request, candidate});
        }
    }

public:
    FootprintRows(LibraryImport& build, LibraryImport& catalogue, const LibraryXMLResources& resources,
                  const std::vector<FootprintDefinition>& definitions, const Owners& owners, const Diagnostics& diagnostics,
                  bool derive_missing_group_axes)
        : build_(build), catalogue_(catalogue), resources_(resources), definitions_(definitions), owners_(owners), diagnostics_(diagnostics),
          physical_width_(component_xml_profile(resources.header.version.value_or("")).physical_font_width),
          derive_missing_group_axes_(derive_missing_group_axes) {}

    void start(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) override {
        ++depth_;
        if (depth_ == 2 && name == "Patterns") {
            XMLFields(attributes, xml_physical_vocabulary(), name, at).finish();
            in_patterns_ = true;
        } else if (depth_ == 3 && in_patterns_) {
            if (name != "Pattern") throw xml::Error(at, "expected an embedded Pattern");
            add_readers();
        }
        for (const auto& item : current_) item.input->start(name, attributes, at);
    }

    void end(std::string_view name, xml::Position at) override {
        for (const auto& item : current_) item.input->end(name, at);
        if (in_patterns_ && depth_ == 3) {
            const auto& key = definitions_.at(ordinal_).key;
            for (const auto& item : current_) {
                if (item.input->key() != key) throw xml::Error(at, "inconsistent PatternStyle");
                if (item.candidate && !has_saved_footprint_settings(build_, *item.candidate)) {
                    empty_attachments_.push_back(*item.candidate);
                    continue;
                }
                if (item.attachment)
                    for (auto& [pad_key, target] : item.attachment->pads) target = item.input->pad_by_key(pad_key);
            }
            ++ordinal_;
            current_.clear();
            if (inactive_) {
                (void)inactive_->finish();
                inactive_.reset();
                if (!owners_.contains(key))
                    notice(diagnostics_, "unused-component-pattern", "Consumed an unused XML footprint resource.");
            }
        }
        if (depth_ == 2) in_patterns_ = false;
        --depth_;
    }

    void text(std::string_view value, xml::Position at) override {
        for (const auto& item : current_) item.input->text(value, at);
        if (in_patterns_ && current_.empty() && value.find_first_not_of(" \r\n\t") != std::string_view::npos)
            throw xml::Error(at, "unexpected XML pattern-list text");
    }
    void comment(std::string_view value, xml::Position at) override {
        for (const auto& item : current_) item.input->comment(value, at);
        if (in_patterns_ && current_.empty()) throw xml::Error(at, "unsupported comment in XML pattern list");
    }
    void instruction(std::string_view target, std::string_view value, xml::Position at) override {
        for (const auto& item : current_) item.input->instruction(target, value, at);
        if (in_patterns_ && current_.empty()) throw xml::Error(at, "unsupported instruction in XML pattern list");
    }
    void unused_styles() const {
        if (used_styles_.size() != resources_.pad_styles.size())
            notice(diagnostics_, "unused-pad-styles", "Consumed unused XML pad-style declarations.");
    }
    void discard_empty_attachments() { build_.assembler().erase_closed_subtrees(empty_attachments_); }
};
} // namespace

std::span<const std::array<int, 2>> component_xml_input_families_query() { return component_xml_input_families; }

LibraryXMLProfile component_xml_profile(std::string_view declaration) {
    return library_xml_profile(declaration, component_xml_input_families_query(),
        component_xml_default_input, component_xml_physical_width_since, "component", "elixml");
}

bool read_component_xml_attachments(XmlSource input, LibraryImport& build, const LibraryXMLHeader& outer,
        std::span<ComponentXmlAttachment> attachments, std::span<const std::u16string> inactive_selections,
        const Diagnostics& diagnostics) {
    LibraryImport physical_catalogue(pattern::schema(), pattern_import_prototype);
    const auto root = physical_catalogue.append("PatternDocument");
    const auto library = physical_catalogue.append("PatternLibrary", root, "Library", {{"Name", u""}, {"Hint", u""}});
    constexpr std::string_view deferred[]{"Patterns"};
    PatternIndex index;
    const auto resources = read_embedded_library_xml_resources(input, physical_catalogue, library, pattern::new_pattern(),
        {"DipTrace-PatternLibrary", "elixml", deferred, xml_physical_vocabulary(), diagnostics, true}, outer, &index);
    std::set<std::u16string_view> declared;
    for (const auto& definition : index.definitions)
        if (!declared.insert(definition.key).second) throw std::invalid_argument("duplicate XML pattern style");
    const auto validate_key = [&](std::u16string_view key) {
        if (!declared.contains(key)) throw std::invalid_argument("unavailable XML pattern style");
    };
    Owners owners;
    for (auto& attachment : attachments) {
        validate_key(attachment.style);
        owners[attachment.style].push_back(&attachment);
    }
    for (const auto& inactive : inactive_selections) validate_key(inactive);
    if (!resources) return false;
    const bool derive_missing_group_axes = component_xml_legacy_group_positions(resources->header.version.value_or(""));
    FootprintRows rows(build, physical_catalogue, *resources, index.definitions, owners, diagnostics, derive_missing_group_axes);
    (void)parse_embedded_xml_library(input, rows);
    rows.discard_empty_attachments();
    rows.unused_styles();
    if (!physical_catalogue.children(resources->categories, "Category").empty())
        notice(diagnostics, "component-physical-catalogue", "Resolved physical classifications from the XML catalogue.");
    return derive_missing_group_axes;
}
} // namespace diptrace::detail
