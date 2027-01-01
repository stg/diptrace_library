#include "schematic_asc_input.hpp"
#include "schematic_symbol_import.hpp"

#include <diptrace/detail/catalogue_codec.hpp>

namespace diptrace::detail::schematic_asc {

void Input::cache(Reader input, Node schematic) {
    input = input.ignoring_name_prefix(u"cl_");
    auto fields = index_fields(input);
    input.end();
    const auto library = rows_.append("CacheLibrary", schematic, "CacheLib");
    auto categories = require(fields, u"Categories", input);
    // The field cursor already consumed the collection header. Reuse the
    // catalogue row decoder at that boundary.
    (void)read_category_rows(categories, rows_.assembler(), library);
    read_asc_cache_subfolders(require(fields, u"Subfolders", input), rows_, library);
    auto components = require(fields, u"Components", input);
    if (!fields.empty()) throw asc::Error(input.position(), "unknown schematic ASC cache section");

    // The paths follow the definitions on disk. Index their cursor once so
    // each slot can be assembled with its paths and current data together.
    std::vector<Reader> entries;
    std::optional<Reader> paths;
    while (components.next_kind() == asc::Kind::open) {
        const auto tag = components.begin();
        if (tag == u"Component") entries.push_back(components);
        else if (tag == u"Design_Cache_specific" && !paths) paths = components;
        else throw asc::Error(components.position(), "unexpected schematic ASC cache row");
        components.discard_record_body();
    }
    components.end();
    if (!paths) throw asc::Error(components.position(), "missing schematic ASC cache paths");

    const auto slots = rows_.append("Slots", library, "Slots");
    const PlacedPartLookup lookup = [this](std::int64_t key) -> std::optional<Node> {
        if (const auto index = part_keys_.find(key)) return parts_[*index].object;
        return {};
    };
    for (auto entry : entries) {
        if (paths->next_kind() != asc::Kind::open)
            throw asc::Error(paths->position(), "too few schematic ASC cache paths");
        paths->begin(u"pt");
        const auto actual = paths->text(), variable = paths->text();
        paths->end();
        const auto slot = rows_.append("LibrarySlot", slots, "Slot", {{"LibPath", actual}, {"VariablePath", variable}});

        std::vector<Reader> variants;
        std::optional<Reader> physical;
        while (entry.next_kind() == asc::Kind::open) {
            const auto kind = entry.begin();
            if (kind == u"Part") variants.push_back(entry);
            else if (kind == u"Pattern" && !physical) physical = entry;
            else throw asc::Error(entry.position(), "unexpected schematic ASC cache definition field");
            entry.discard_record_body();
        }
        entry.end();
        if (variants.empty() || !physical)
            throw asc::Error(entry.position(), "incomplete schematic ASC cache definition");
        for (std::size_t index = 0; index != variants.size(); ++index) {
            const bool owns_footprint = index == 0;
            const auto definition = rows_.append("LibraryDefinition", slot, "Definition");
            const auto part = cached_part(variants[index], definition);
            if (owns_footprint) {
                const auto pattern = footprint(*physical, definition, true);
                bind_pin_pads(part, pattern, false);
            } else {
                // Secondary pin numbers remain literal without a local footprint.
                (void)rows_.append_tree(unattached_cached_schematic_pattern(), definition, "Pattern");
            }
            bind_imported_hierarchy_block(rows_, part, true, pages_, lookup);
        }
    }
    if (paths->next_kind() != asc::Kind::close)
        throw asc::Error(paths->position(), "too many schematic ASC cache paths");
    paths->end();
}

void Input::cache_links(Reader input, Node schematic) {
    const auto links = rows_.append("DesignCacheLinks", schematic, "DesignCache_Links");
    // The shared model activates the prefix defined by DesignCache_Count.
    // Later link entries stay literal, just as in a binary import.
    for (auto remaining = input.count(); remaining; --remaining) {
        input.begin(u"Link");
        const auto key = input.integer();
        input.end();
        (void)rows_.append("DesignCacheLink", links, "Link", {{"Slot", key}});
    }
    input.end();
}

Node Input::cached_part(Reader input, Node definition) {
    auto values = positional(input, "CachedPart", {"Name", "RefDes"});
    auto fields = index_fields(input);
    input.end();
    auto pins = require(fields, u"Pins", input), drawings = require(fields, u"Shapes", input);
    auto users = require(fields, u"UserFields", input), body = require(fields, u"ModelBody", input);
    auto categories = require(fields, u"CategoryTypes", input), supplier = require(fields, u"Suppliers", input);
    auto groups = require(fields, u"Groups", input);
    rename_field(fields, u"OriginX", u"Origin_X");
    rename_field(fields, u"OriginY", u"Origin_Y");
    rename_field(fields, u"CategoryName", u"Component_CategoryName");
    rename_field(fields, u"CategoryIndex", u"Component_CategoryIndex");
    values.push_back({"HierarchyPage", integer(fields, u"Number1", 0)});
    values.push_back({"Datasheet", u""});
    named("CachedPart", std::move(fields), values);
    const auto part = rows_.append("CachedPart", definition, "Part", values);
    const auto local = local_groups(groups, part, "Groups");
    cached_pins(pins, part, local);
    symbol_drawings(drawings, part, local, true);
    symbol_user_fields(users, part);
    model_body(body, part);
    category_rows(categories, part, "Component_CategoryTypes", u"CategoryType");
    suppliers(supplier, part);
    return part;
}

void Input::cached_pins(Reader input, Node part, std::span<const Node> groups) {
    const auto pins = rows_.append("CachedPins", part, "Pins");
    while (input.next_kind() == asc::Kind::open) {
        input.begin(u"Pin");
        (void)input.integer();
        auto values = positional(input, "CachedPin", {"X", "Y"});
        auto fields = index_fields(input);
        input.end();
        const auto group = integer(fields, u"Group");
        values.push_back({"Pad", integer(fields, u"Number")});
        rename_field(fields, u"PinNamexShift", u"PinNameXShift");
        named("CachedPin", std::move(fields), values);
        const auto pin = rows_.append("CachedPin", pins, "Pin", values);
        bind_local_group(rows_, pin, "CachedPin", groups, group);
    }
    input.end();
}

} // namespace diptrace::detail::schematic_asc
