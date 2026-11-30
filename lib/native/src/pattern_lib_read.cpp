#include <diptrace/pattern.hpp>
#include <diptrace/detail/binary_footprint_input.hpp>
#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/wire.hpp>

#include <algorithm>

namespace diptrace::pattern {
namespace {
using Node = detail::Assembler::Node;
class Decoder : private detail::BinaryFootprintInput {
    const detail::LibraryRevision& revision;
    const Diagnostics& diagnostics;
    std::optional<Node> catalogue;

    void parameters(Node p) {
        flags("Pattern", p, {"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4"});
        source_size = {input.number(), input.number()};
        numbers("Pattern", p, {"Spacing1", "Spacing2"}); flags("Pattern", p, {"VariableParameter5"});
        numbers("Pattern", p, {"Spacing3"}); flags("Pattern", p, {"LockProperties"});
        integers("Pattern", p, {"PatternOrientation", "Number1", "Number2", "Type"}); numbers("Pattern", p, {"PadWidth", "PadHeight"});
        integers("Pattern", p, {"PadShape"}); flags("Pattern", p, {"SurfacePad"}); numbers("Pattern", p, {"PadHole", "PadHoleH"});
        integers("Pattern", p, {"PadHoleType"}); (void)points(p, "PadPoints");
        if (revision.physical_geometry) {
            numbers("Pattern", p, {"PadCorner", "PadShape_X", "PadShape_Y"}); terminals(p);
            numbers("Pattern", p, {"PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"}); segments(p);
        } else for (const auto kind : {"PadMask_TopSegments", "PadMask_BotSegments"}) (void)append("PasteSegments", p, kind);
        if (revision.mask_states) {
            integers("Pattern", p, {"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State"});
            numbers("Pattern", p, {"CustomSwell_New", "CustomShrink_New"});
        }
    }
    std::optional<Node> choose(Node source, std::string_view reference, std::optional<Node> scope, std::string_view kind, std::int64_t key, std::u16string name) {
        return detail::select_catalogue_entry(*this, source, reference, scope, kind, key, std::move(name));
    }
    void metadata(Node p) {
        texts("Pattern", p, {"Name", "RefDes"});
        auto value = text();
        if (!value.empty()) update("Pattern", p, {{"Value", std::move(value)}});
        numbers("Pattern", p, {"OriginX", "OriginY"});
        if (revision.physical_geometry) {
            flags("Pattern", p, {"OriginCross", "OriginCircle"}); integers("Pattern", p, {"OriginCommon", "OriginCourtyard"});
            if (integer("Pattern", p, "OriginCommon") == 2) update("Pattern", p, {{"OriginCommon", std::int64_t{1}}});
            texts("Pattern", p, {"Name_Description", "Name_Unique", "RecoveryCode"}); flags("Pattern", p, {"RecoveryCode_Generator", "RecoveryCode_Model"});
            texts("Pattern", p, {"Pattern_Manufacturer"});
        }
        const auto groups = append("PatternLocalGroups", p, "Pattern_Groups"); const auto count = input.count("groups");
        std::vector<Node> group_nodes; group_nodes.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto enabled = input.boolean(); (void)input.integer();
            if (revision.physical_geometry) {
                (void)input.number(); (void)input.number();
                group_nodes.push_back(append("PatternLocalGroup", groups, "pt", {{"Enabled", enabled}}));
            } else for (int collection = 0; collection < 4; ++collection) {
                const auto members = input.count("obsolete group members");
                for (std::uint32_t member = 0; member < members; ++member) (void)input.integer();
            }
        }
        detail::bind_local_footprint(*this, *this, group_nodes);
        const auto user = append("UserFields", p, "UserFields"); const auto n = input.count("user fields");
        for (std::uint32_t i = 0; i < n; ++i) {
            auto name = text(), value = text(); const auto type = input.integer();
            (void)append("UserField", user, "UserField", {{"Name", std::move(name)}, {"Value", std::move(value)}, {"Type", std::int64_t{type}}});
        }
        read_library_model(p);
        const auto classifications = append("LibraryClassifications", p, "Pattern_CategoryTypes");
        const auto names = append("PossibleNames", p, "PossibleNames");
        if (revision.categories) {
            integers("Pattern", p, {"Mounting"}); auto datasheet = text();
            if (!datasheet.empty()) update("Pattern", p, {{"Datasheet", std::move(datasheet)}});
            auto category_name = text(); const auto category_key = input.integer();
            const auto category = choose(p, "Category", catalogue, "Category", category_key, std::move(category_name));
            const auto types = input.count("classifications");
            for (std::uint32_t i = 0; i < types; ++i) {
                auto type_name = text(), subtype_name = text(); const auto type_key = input.integer(), subtype_key = input.integer();
                const auto c = append("LibraryClassification", classifications, "CategoryType");
                const auto selected = choose(c, "TypeDefinition", category, "Type", type_key, std::move(type_name));
                (void)choose(c, "SubTypeDefinition", selected, "Subtype", subtype_key, std::move(subtype_name));
            }
            const auto names_count = input.count("possible names");
            for (std::uint32_t i = 0; i < names_count; ++i) (void)append("PossibleName", names, "PossibleName", {{"Name", text()}});
        } else {
            bool through = false, surface = false;
            for (const auto pad : pads) if (pad) {
                if (boolean("LibraryPad", *pad, "SurfacePad")) surface = true; else through = true;
            }
            update("Pattern", p, {{"Mounting", std::int64_t{surface ? (through ? 3 : 1) : (through ? 0 : -1)}}});
        }
        const auto verification_count = input.count("verification states");
        if (verification_count > 4) throw std::invalid_argument("unimplemented extra pattern verification states");
        Tuple verification(4, Value{false}); for (std::uint32_t i = 0; i < verification_count; ++i) verification[i] = input.boolean();
        update("Pattern", p, {{"Verification", std::move(verification)}});
        if (revision.suppliers) {
            std::vector<NamedValue> data;
            bool any = false;
            for (const auto name : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"}) {
                auto value = text(); any |= !value.empty(); data.push_back({name, std::move(value)});
            }
            if (any) {
                const auto supplier = append("Suppliers", p, "Suppliers"); values.clear();
                for (auto& value : data) values.emplace_back(field("Suppliers", value.name), std::move(value.value));
                output.update(supplier, values);
            }
        }
        (void)append("InternalConnections", p, "InternalConnections");
    }
    void modernize(Node p) {
        const auto changed_standard = refresh_pad_membership(p);
        if (changed_standard && diagnostics.report) diagnostics.report->notices.push_back({"pad-default-status", "lib",
            "Refreshed pad default-style membership from current physical settings.", {}, "current geometry is unchanged", Severity::info,
            Operation::import_, diagnostics.file, diagnostics.label});
        detail::center_library_footprint(*this, p, *this);
    }
public:
    Decoder(std::span<const std::uint8_t> bytes, std::size_t body_offset,
            const detail::LibraryRevision& selected, const LibInputContext& options)
        : BinaryFootprintInput(pattern::schema(), detail::pattern_import_prototype, bytes,
              {selected.version >= 18, selected.physical_geometry, selected.version >= 19, selected.keep_pins,
               selected.variable_filename, selected.drawing_pad_links, selected.extended_fonts}, options.ansi_decoder),
          revision(selected), diagnostics(options.diagnostics) { (void)input.take(body_offset); }
    Document decode() {
        const auto count = input.count("library entries");
        auto name = text(), hint = text(); if (revision.extended_fonts) (void)input.take(4);
        const auto root = append("PatternDocument");
        const auto library = append("PatternLibrary", root, "Library", {{"Name", std::move(name)}, {"Hint", std::move(hint)}});
        catalogue = revision.categories ? detail::read_categories(input, output, library) : append("Categories", library, "Categories");
        const auto patterns = append("Patterns", library, "Patterns");
        for (std::uint32_t i = 0; i < count; ++i) {
            clear();
            const auto p = append("Pattern", patterns, "Pattern");
            parameters(p); read_pads(p); read_footprint_graphics(p); metadata(p); modernize(p);
        }
        if (input.remaining()) throw wire::ReadError(input.position(), "unconsumed LIB bytes");
        return output.finish();
    }
};
}
Document read_lib(std::span<const std::uint8_t> input, const LibInputContext& context) {
    try {
        const auto header = detail::require_binary_header(input, Format::lib);
        const auto& selected = detail::pattern_lib_revision(*header.version, false);
        return Decoder(input, header.body_offset, selected, context).decode();
    } catch (const std::exception& error) {
        if (context.diagnostics.report) context.diagnostics.report->notices.push_back({"import-failed", "lib", error.what(), {},
            "input was not modified", Severity::error, Operation::import_, context.diagnostics.file, context.diagnostics.label});
        throw;
    }
}
} // namespace diptrace::pattern
