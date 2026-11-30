#include <diptrace/pattern.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include "asc_footprint_output.hpp"

namespace diptrace::pattern {
namespace {
class AscEncoder : private detail::AscFootprintOutput {
    const int version;

    void footprint(const Record& p) {
        frame = detail::library_asc_frame(p);
        out.begin("Pattern"); text_value(p.text("Name"), p); text_value(p.has("RefDes") ? p.text("RefDes") : std::u16string{}, p);
        optional_text(p, "Value"); fields(p, {"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4"});
        value("Width", Value{frame.width}, p); value("Height", Value{frame.height}, p);
        fields(p, {"Spacing1", "Spacing2", "VariableParameter5", "Spacing3", "LockProperties", "PatternOrientation", "Number1", "Number2", "Type", "PadWidth", "PadHeight", "PadShape", "SurfacePad", "PadHole", "PadHoleH", "PadHoleType"});
        point_rows(p, "PadPoints"); field(p, "PadShape_New", "PadShape"); value("PadAngle", Value{0.}, p);
        fields(p, {"PadShape_X", "PadShape_Y", "PadCorner"}); field(p, "PadWidth_New", "PadWidth"); field(p, "PadHeight_New", "PadHeight"); pad_terminals(p);
        fields(p, {"PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide", "TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State", "CustomSwell_New", "CustomShrink_New"});
        mask_segments(p);
        pads(p);
        drawings(p);
        holes(p);
        value("OriginX", Value{p.number("OriginX") - frame.center.x}, p); value("OriginY", Value{p.number("OriginY") - frame.center.y}, p);
        fields(p, {"OriginCross", "OriginCircle", "OriginCommon", "OriginCourtyard", "Name_Description", "Name_Unique", "RecoveryCode", "RecoveryCode_Generator", "RecoveryCode_Model"});
        field(p, "Manufacturer", "Pattern_Manufacturer"); groups(p); layers(p);
        user_fields(p);
        dimensions(p); model(p); field(p, "Mounting"); optional_text(p, "Datasheet");
        field(p, "CategoryName", "Pattern_CategoryName"); field(p, "CategoryIndex", "Pattern_CategoryIndex");
        classifications(p, "Pattern_CategoryTypes", "CategoryTypeType");
        possible_names(p);
        verification(p);
        suppliers(p, true);
        detail::report_library_omissions(notices, p); out.end();
    }
public:
    AscEncoder(const AscOutputContext& options, std::ostream* stream)
        : AscFootprintOutput(options, detail::pattern_application(options.target_application
              ? std::optional<std::string_view>{*options.target_application} : std::nullopt).current_fields, false, stream),
          version(detail::pattern_asc_version(options.version)) {}
    std::u16string encode(const Document& document) {
        if (document.schema() != pattern::schema()) throw std::invalid_argument("ASC output requires the pattern authoring schema");
        document.validate(); const auto library = document.root().child("Library"), patterns = library.child("Patterns");
        out.begin("Source"); out.text(u"DipTrace-ComLibrary"); out.integer(version); out.end();
        out.begin("Library"); value("Size", Value{static_cast<std::int64_t>(patterns.child_count())}, library); fields(library, {"Name", "Hint"});
        categories(library);
        out.begin("Patterns"); for (const auto& p : patterns.children("Pattern")) footprint(p); out.end(); out.end(); out.library_end();
        return finish_output();
    }
};
}
static std::u16string render_asc(const Document& document, const AscOutputContext& context, std::ostream* stream) {
    try { return AscEncoder(context, stream).encode(document); }
    catch (const std::exception& error) {
        if (context.diagnostics.report) context.diagnostics.report->notices.push_back({"export-failed", "asc", error.what(), {},
            "Discard any incomplete output.", Severity::error, Operation::export_, context.diagnostics.file, context.diagnostics.label});
        throw;
    }
}
std::u16string write_asc(const Document& document, const AscOutputContext& context) {
    return render_asc(document, context, nullptr);
}
void write_asc_to(std::ostream& stream, const Document& document, const AscOutputContext& context) {
    (void)render_asc(document, context, &stream);
}
} // namespace diptrace::pattern
