#include "schematic_dch_encoder.hpp"

#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/numeric.hpp>
#include <algorithm>

namespace diptrace::detail {

void DchEncoder::classifications(const Record& owner, std::string_view collection) {
    const auto entries = records_.children(owner, collection, "CategoryType");
    count(entries.size());
    for (const auto& entry : entries) {
        texts(entry, {"Type", "SubType"});
        integers(entry, {"TypeIndex", "SubTypeIndex"});
    }
}

void DchEncoder::pattern_classification(const Record& pattern) {
    integer(pattern.integer("Mounting"));
    out_.text(pattern.text("Pattern_CategoryName"));
    integer(pattern.integer("Pattern_CategoryIndex"));
    classifications(pattern, "Pattern_CategoryTypes");
    text_rows(pattern, "PossibleNames", "PossibleName", "Name");
}

void DchEncoder::component_classification(const Record& part) {
    out_.text(text_or_empty(part, "Manufacturer"));
    out_.text(part.text("Component_CategoryName"));
    integer(part.integer("Component_CategoryIndex"));
    classifications(part, "Component_CategoryTypes");
}

void DchEncoder::early_extensions(const Record& schematic, const SchematicKeyPlan& keys) {
    const auto parts = records_.children(schematic, "Components", "Part");
    for (const auto& part : parts) {
        integer(records_.footprint(part).child("Model3D").integer("Units"));
        for (const auto& pin : records_.children(part, "Pins", "Pin")) out_.text(pin.text("NetName"));
    }
    for (const auto& part : parts) {
        pattern_classification(records_.footprint(part));
        component_classification(part);
    }
    for (const auto& page : records_.children(schematic, "Pages", "Page")) integer(page.integer("PageHiddenId"));
    for (const auto& part : parts) integer(output_page_hidden_id(part, keys));
}

void DchEncoder::cached_definition(const Record& definition, const SchematicKeyPlan& keys) {
    const auto part = definition.child("Part"), pattern = definition.child("Pattern");
    if (options_.diagnostics.report && !text_or_empty(part, "Datasheet").empty())
        notices_.add("cached-symbol-datasheet", "DCH omits the cached symbol's datasheet.", part,
                     "The value stays in the model.");
    out_.boolean(part.boolean("Enabled"));
    integer(part.integer("PartType"));
    out_.text(part.text("PartName"));
    integers(part, {"ShowNumbers", "Type"});
    integer(ordinal_key(part, "HierarchyPage", "Number1", page_count_));
    integer(part.integer("Number2"));
    numbers(part, {"Width", "Height"});
    texts(part, {"Name", "RefDes", "Value"});
    out_.boolean(part.boolean("LockProperties"));
    pattern_parameters(pattern);
    numbers(part, {"Origin_X", "Origin_Y"});
    footprint_geometry(pattern);
    count(0); // Groups are written in the drawing extension.
    user_fields(pattern);
    footprint_model(pattern);
    integer(pattern.child("Model3D").integer("Units"));
    pattern_classification(pattern);
    symbol_pins(part, keys, false);
    symbol_drawings(part, false);
    count(0);
    user_fields(part);
    if (options_.diagnostics.report)
        for (const auto& field : records_.children(part, "UserFields", "UserField")) {
            const auto label_options = {"Show", "Align", "Horz", "Vert"};
            const auto label_position = {"X", "Y", "Angle"};
            if (std::ranges::any_of(label_options, [&](auto name) { return field.integer(name) != 0; })
                    || std::ranges::any_of(label_position, [&](auto name) { return field.number(name) != 0.; }))
                notices_.add("cached-label-options", "DCH omits cached user-field label choices.", field,
                             "The field name and value remain in the output.");
        }
    integer(part.integer("ModelType"));
    out_.text(part.text("ModelString"));
    text_rows(part, "ModelBody", "Line", "Text");
    integer(part.integer("SubfolderIndex"));
    const auto verification = std::get<Tuple>(part.get("Verification"));
    count(verification.size());
    for (const auto& state : verification) out_.boolean(std::get<bool>(state));
    out_.text(part.text("ModelNote"));
    component_classification(part);
}

void DchEncoder::library_cache(const Record& schematic, const SchematicKeyPlan& keys) {
    out_.text(schematic.text("ProjectLibs_Name"));
    integers(schematic, {"ProjectLibs_Type", "ProjectLibs_Content"});
    text_rows(schematic, "ProjectLibs_Folders", "Folder", "Path");
    text_rows(schematic, "ProjectLibs_Libs", "Lib", "Path");
    out_.boolean(schematic.boolean("ProjectLibs_Sorted"));
    integer(schematic.integer("DesignCache_Count"));
    const auto slots = schematic.child_count("CacheLib")
        ? records_.children(schematic.child("CacheLib"), "Slots", "Slot") : std::vector<Record>{};
    const auto links = records_.children(schematic, "DesignCache_Links", "Link");
    count(links.size());
    for (const auto& link : links) integer(ordinal_key(link, "Slot", "SlotIndex", slots.size()));
    if (!schematic.child_count("CacheLib")) {
        count(0); count(0); count(0);
        return;
    }
    const auto cache = schematic.child("CacheLib");
    if (options_.diagnostics.report) {
        std::vector<Record> patterns;
        if (cache.child_count("PatternCategories")) {
            for (const auto& slot : slots)
                for (const auto& definition : slot.children("Definition")) patterns.push_back(definition.child("Pattern"));
            for (const auto& part : records_.children(schematic, "Components", "Part")) patterns.push_back(records_.footprint(part));
        }
        report_omitted_schematic_resources(cache, notices_, patterns);
    }
    if (cache.child_count("Categories")) write_categories(out_, cache.child("Categories"));
    else count(0);
    text_rows(cache, "Subfolders", "Folder", "Name");
    count(slots.size());
    for (const auto& slot : slots) {
        const auto definitions = slot.children("Definition");
        if (definitions.empty()) throw std::invalid_argument("DCH requires an embedded definition at " + slot.path());
        count(definitions.size());
        for (const auto& definition : definitions) cached_definition(definition, keys);
    }
    for (const auto& slot : slots) out_.text(slot.text("LibPath"));
}

void DchEncoder::common_extensions(const Record& root, const Record& schematic, const SchematicKeyPlan& keys) {
    for (const auto& row : records_.children(schematic, "NetClasses", "NetClass"))
        numbers(row, {"DifClearance", "MaxUncoupledLength", "Tolerance", "Phase", "Phase_ErrorLength"});
    const auto pairs = records_.children(schematic, "DifferentialPairs", "DifferentialPair");
    count(pairs.size());
    for (const auto& pair : pairs) {
        out_.boolean(pair.boolean("Enabled"));
        out_.text(pair.text("Name"));
        integer(output_key(keys.nets, pair.get("PositiveNet")));
        integer(output_key(keys.nets, pair.get("NegativeNet")));
        integer(ordinal_key(pair, "Class", "NetClass", class_count_));
        out_.boolean(pair.boolean("CustomColor"));
        colors(pair, {"WireColor"});
    }
    numbers(root, {"Xpos", "Ypos"});
    for (const auto& page : records_.children(schematic, "Pages", "Page")) numbers(page, {"PageXPos", "PageyPos"});
    const auto parts = records_.children(schematic, "Components", "Part");
    for (const auto& part : parts)
        for (const auto& pin : records_.children(part, "Pins", "Pin")) out_.number(pin.number("SignalDelay"));

    const auto pad_masks = [&](const Record& pattern) {
        for (const auto& pad : records_.children(pattern, "Pads", "Pad"))
            integers(pad, {"DisableTopMask", "DisableBottomMask", "DisableTopPaste", "DisableBottomPaste"});
    };
    for (const auto& part : parts) pad_masks(records_.footprint(part));
    if (schematic.child_count("CacheLib"))
        for (const auto& slot : records_.children(schematic.child("CacheLib"), "Slots", "Slot"))
            for (const auto& definition : slot.children("Definition")) pad_masks(definition.child("Pattern"));
    const auto step = schematic.child("Settings").number("GridSize");
    const auto divisor = step >= .000001 ? std::clamp(round_integral(1000. / step), 1., 100'000.) : 100'000.;
    out_.number(step * divisor);
    rounded_integer(divisor);
}

} // namespace diptrace::detail
