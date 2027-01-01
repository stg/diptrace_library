#include "binary_footprint_output.hpp"

#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/pattern.hpp>

namespace diptrace::pattern {
namespace {
constexpr int lib_compact_dimensions_since = 26;
class Encoder : private detail::BinaryFootprintOutput {
    const detail::LibraryRevision& revision;

    void parameters(const Record& p, double width, double height) {
        flags(p, {"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4"});
        out.number(width); out.number(height); numbers(p, {"Spacing1", "Spacing2"});
        out.boolean(p.boolean("VariableParameter5")); out.number(p.number("Spacing3")); out.boolean(p.boolean("LockProperties"));
        integers(p, {"PatternOrientation", "Number1", "Number2", "Type"}); numbers(p, {"PadWidth", "PadHeight"});
        out.integer(integral(p.get("PadShape"))); out.boolean(p.boolean("SurfacePad")); numbers(p, {"PadHole", "PadHoleH"});
        out.integer(integral(p.get("PadHoleType"))); points(p, "PadPoints"); numbers(p, {"PadCorner", "PadShape_X", "PadShape_Y"});
        terminals(p); numbers(p, {"PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"}); segments(p);
        integers(p, {"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State"}); numbers(p, {"CustomSwell_New", "CustomShrink_New"});
    }
    void metadata(const Record& p) {
        for (const auto name : {"Name", "RefDes", "Value"}) optional_text(p, name);
        out.number(position(p.number("OriginX"), true)); out.number(position(p.number("OriginY"), false));
        flags(p, {"OriginCross", "OriginCircle"}); integers(p, {"OriginCommon", "OriginCourtyard"});
        texts(p, {"Name_Description", "Name_Unique", "RecoveryCode"}); flags(p, {"RecoveryCode_Generator", "RecoveryCode_Model"}); out.text(p.text("Pattern_Manufacturer"));
        physical_groups(p, true);
        user_fields(p);
        model(p);
        integers(p, {"Mounting"});
        optional_text(p, "Datasheet");
        texts(p, {"Pattern_CategoryName"});
        integers(p, {"Pattern_CategoryIndex"});
        classifications(p, "Pattern_CategoryTypes");
        possible_names(p);
        verification(p);
        supplier(p.child_count("Suppliers") ? std::optional{p.child("Suppliers")} : std::nullopt);
        detail::report_library_omissions(notices, p);
    }
public:
    Encoder(const detail::LibraryRevision& selected, const LibOutputContext& context, std::ostream* stream)
        : BinaryFootprintOutput(context.diagnostics, "lib", context.text_layout.get(),
                                selected.drawing_pad_links, selected.extended_fonts, stream), revision(selected) {}
    std::vector<std::uint8_t> encode(const Document& document) {
        document.validate();
        if (document.schema() != pattern::schema()) throw std::invalid_argument("LIB output requires the pattern authoring schema");
        const auto library = document.root().child("Library"), patterns = library.child("Patterns");
        detail::write_binary_header(out, Format::lib, revision.version);
        count(patterns.child_count("Pattern")); texts(library, {"Name", "Hint"});
        if (revision.extended_fonts) write_revision_token();
        detail::write_categories(out, library.child("Categories"));
        for (const auto& p : patterns.children("Pattern")) {
            const auto frame = footprint_frame(p);
            parameters(p, frame.width, frame.height);
            const auto saves_inactive_dimensions = revision.version < lib_compact_dimensions_since;
            const detail::LibraryFootprintSlots slots(p, {}, {.max_slots = max_array_count - 2,
                                                           .inactive_dimensions = saves_inactive_dimensions});
            physical_arrays(p, saves_inactive_dimensions, slots);
            metadata(p);
        }
        return std::move(out).finish();
    }
};
}
static std::vector<std::uint8_t> encode_lib(const Document& document, const LibOutputContext& context, std::ostream* stream) {
    try {
        const auto& revision = detail::pattern_lib_revision(context.version.value_or(lib_default_write_version()), true);
        return Encoder(revision, context, stream).encode(document);
    } catch (const std::exception& error) {
        if (context.diagnostics.report) context.diagnostics.report->notices.push_back({"export-failed", "lib", error.what(), {},
            "output was not produced", Severity::error, Operation::export_, context.diagnostics.file, context.diagnostics.label});
        throw;
    }
}

std::vector<std::uint8_t> write_lib(const Document& document, const LibOutputContext& context) {
    return encode_lib(document, context, nullptr);
}

void write_lib_to(std::ostream& stream, const Document& document, const LibOutputContext& context) {
    (void)encode_lib(document, context, &stream);
}
} // namespace diptrace::pattern
