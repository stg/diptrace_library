#include <diptrace/pattern.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include "asc_footprint_input.hpp"

#include <limits>

namespace diptrace::pattern {
namespace {
class AscDecoder : private detail::AscFootprintInput {
    std::optional<Node> catalogue;
    std::vector<Category> selections;

public:
    AscDecoder(asc::Reader input, const Diagnostics& diagnostics)
        : AscFootprintInput(std::move(input), pattern::schema(), detail::pattern_import_prototype, false, diagnostics) {}
    Document decode() {
        input.begin(u"Source");
        if (input.text() != u"DipTrace-ComLibrary") throw UnsupportedFileError("not a pattern ASC library", "pattern", "asc");
        const auto version = input.integer(); input.end();
        if (version < std::numeric_limits<int>::min() || version > std::numeric_limits<int>::max())
            throw UnsupportedFileError("unsupported pattern ASC revision", "pattern", "asc", FormatVersion{std::to_string(version)}, "version");
        (void)detail::pattern_asc_version(static_cast<int>(version), false);
        input.begin(u"Library"); const auto root = append("PatternDocument");
        const auto library = append("PatternLibrary", root, "Library", {{"Name", u""}, {"Hint", u""}});
        Seen seen; std::optional<std::uint32_t> size; std::size_t count = 0;
        while (more()) {
            const auto before = input; const auto name = open(&seen);
            if (name == u"Categories") { input = before; catalogue = detail::read_categories(input, output, library); }
            else if (name == u"Patterns") {
                const auto collection = append("Patterns", library, "Patterns");
                while (more()) { input.begin(u"Pattern"); selections.push_back(footprint(collection).value()); ++count; } input.end();
            } else {
                if (name == u"Size") size = input.count();
                else if (name == u"Name" || name == u"Hint") field("PatternLibrary", library, ascii(name));
                else error("unknown ASC library metadata");
                input.end();
            }
        }
        input.end(); required(seen, {u"Name", u"Hint", u"Size", u"Categories", u"Patterns"});
        if (*size != count) error("library size does not match patterns");
        if (input.begin()) error("unexpected record after ASC library");
        input.finish();
        for (auto& request : selections) resolve_category(request, catalogue, "Pattern");
        return finish();
    }
};
}
Document read_asc(std::u16string_view input, const AscInputContext& context) {
    return read_asc(asc::Reader(input), context);
}
Document read_asc(asc::Reader input, const AscInputContext& context) {
    try { return AscDecoder(std::move(input), context.diagnostics).decode(); }
    catch (const std::exception& error) {
        if (context.diagnostics.report) context.diagnostics.report->notices.push_back({"import-failed", "asc", error.what(), {},
            "input was not modified", Severity::error, Operation::import_, context.diagnostics.file, context.diagnostics.label});
        throw;
    }
}
} // namespace diptrace::pattern
