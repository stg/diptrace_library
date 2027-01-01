#include <diptrace/pattern.hpp>
#include <diptrace/detail/pattern_revision.hpp>

#include "xml_footprint_input.hpp"

#include <set>

namespace diptrace::pattern {
namespace {
class XmlDecoder final : private detail::LibraryImport, public xml::Events {
    detail::XmlSource input;
    const XmlInputContext& context;
    std::optional<detail::LibraryXMLResources> resources;
    std::optional<Node> collection;
    std::unique_ptr<detail::XmlFootprintInput> current;
    std::set<std::u16string> used_styles;
    std::size_t depth = 0;
    bool patterns = false, physical_width = false;

public:
    XmlDecoder(detail::XmlSource bytes, const XmlInputContext& options)
        : detail::LibraryImport(pattern::schema(), detail::pattern_import_prototype), input(bytes), context(options) {}

    Document decode() {
        constexpr std::string_view deferred[]{"Patterns"};
        const auto root = append("PatternDocument");
        const auto library = append("PatternLibrary", root, "Library", {{"Name", u""}, {"Hint", u""}});
        resources.emplace(detail::read_library_xml_resources(input, *this, library, new_pattern(),
            {"DipTrace-PatternLibrary", "libxml", deferred, detail::xml_physical_vocabulary(), context.diagnostics}));
        if (!resources->header.version) throw xml::Error({0, 1, 0}, "missing XML Version");
        const auto profile = detail::pattern_xml_profile(*resources->header.version);
        physical_width = profile.physical_font_width;
        resources->catalogue_by_name = profile.catalogue_by_name;
        update("PatternLibrary", library, {{"Name", resources->header.name}, {"Hint", resources->header.hint}});
        collection = append("Patterns", library, "Patterns");
        input.parse(*this);
        if (profile.catalogue_by_name)
            detail::normalize_library_xml_catalogue(*this, resources->categories, context.diagnostics, "libxml");
        if (used_styles.size() != resources->pad_styles.size() && context.diagnostics.report)
            context.diagnostics.report->notices.push_back({"unused-pad-styles", "libxml", "Removed unused pad-style declarations.", {},
                "current data and available relationships retained", Severity::info, Operation::import_,
                context.diagnostics.file, context.diagnostics.label});
        return finish();
    }

    void start(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) override {
        ++depth;
        if (current) {
            current->start(name, attributes, at);
            return;
        }
        if (depth == 2 && name == "Patterns") {
            detail::XMLFields(attributes, detail::xml_physical_vocabulary(), name, at).finish();
            patterns = true;
        } else if (depth == 3 && patterns) {
            if (name != "Pattern") throw xml::Error(at, "expected a Pattern row");
            const auto node = append_tree(new_pattern(), *collection, "Pattern");
            current = std::make_unique<detail::XmlFootprintInput>(static_cast<detail::LibraryImport&>(*this), node, *resources, physical_width,
                context.diagnostics, "libxml", used_styles);
            current->start(name, attributes, at);
        }
    }

    void end(std::string_view name, xml::Position at) override {
        if (current) {
            current->end(name, at);
            if (depth == 3) current.reset();
        }
        if (depth == 2) patterns = false;
        --depth;
    }
    void text(std::string_view value, xml::Position at) override {
        if (current) current->text(value, at);
        else if (patterns && value.find_first_not_of(" \r\n\t") != std::string_view::npos)
            throw xml::Error(at, "unexpected XML pattern-list text");
    }
    void comment(std::string_view value, xml::Position at) override {
        if (current) current->comment(value, at);
        else if (patterns) throw xml::Error(at, "unsupported comment in XML pattern list");
    }
    void instruction(std::string_view target, std::string_view value, xml::Position at) override {
        if (current) current->instruction(target, value, at);
        else if (patterns) throw xml::Error(at, "unsupported instruction in XML pattern list");
    }
};
}
Document read_libxml(detail::XmlSource input, const XmlInputContext& context) {
    try { return XmlDecoder(input, context).decode(); }
    catch (const std::exception& error) {
        if (context.diagnostics.report) context.diagnostics.report->notices.push_back({"import-failed", "libxml", error.what(), {}, "input was not modified",
            Severity::error, Operation::import_, context.diagnostics.file, context.diagnostics.label});
        throw;
    }
}
Document read_libxml(std::span<const std::uint8_t> input, const XmlInputContext& context) {
    return read_libxml(detail::XmlSource(input), context);
}
Document read_libxml(std::string_view input, const XmlInputContext& context) {
    return read_libxml(std::span{reinterpret_cast<const std::uint8_t*>(input.data()), input.size()}, context);
}
} // namespace diptrace::pattern
