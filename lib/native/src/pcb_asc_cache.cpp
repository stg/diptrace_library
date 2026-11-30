#include "pcb_asc_cache.hpp"

#include <diptrace/detail/catalogue_codec.hpp>

namespace diptrace::detail::pcb_asc {
namespace {

struct CachedPinAssignment { Node pin; std::int64_t index; };

void read_pins(LibraryImport& rows, Node part, Reader input, const CachedGroups& groups,
               std::vector<CachedPinAssignment>& pending) {
    const auto collection = rows.append("LibraryPins", part, "Pins");
    const bool assigns_pads = rows.integer("CachedPart", part, "PartType") == 0;
    std::int64_t ordinal = 0;
    while (input.next_kind() == Kind::open) {
        input.begin(u"Pin");
        if (input.strict_integer() != ordinal++) throw asc::Error(input.position(), "invalid PCB ASC cached pin position");
        const auto x = length(input), y = length(input);
        auto fields = index_fields(input);
        input.end();
        const auto pad = key(fields, u"Number"), group = key(fields, u"Group");
        rename(fields, u"PinNamexShift", u"PinNameXShift");
        Values values{{"X", x}, {"Y", y}};
        read_named_fields(rows, fields, "LibraryPin", values);
        const auto enabled = std::ranges::find(values, "Enabled", &NamedValue::name);
        const bool assigns_pad = assigns_pads && enabled != values.end() && std::get<bool>(enabled->value);
        if (!assigns_pad) values.push_back({"Pad", pad});
        const auto pin = rows.append("LibraryPin", collection, "Pin", values);
        bind_cached_group(rows, pin, "LibraryPin", groups, group);
        if (assigns_pad && pad >= 0) pending.push_back({pin, pad});
    }
    input.end();
}

void read_drawings(LibraryImport& rows, Node part, Reader input, const CachedGroups& groups) {
    const auto collection = rows.append("LibrarySymbolDrawings", part, "Shapes");
    std::int64_t ordinal = 0;
    while (input.next_kind() == Kind::open) {
        input.begin(u"Shape");
        if (input.strict_integer() != ordinal++) throw asc::Error(input.position(), "invalid PCB ASC cached symbol drawing position");
        auto fields = index_fields(input);
        input.end();
        const auto group = key(fields, u"Group");
        const auto name = take(fields, u"Name");
        auto outline = take(fields, u"Points");
        auto lines = take(fields, u"TextLines");
        rename(fields, u"Width", u"PenWidth");
        rename(fields, u"Orientation", u"TextAngle");
        Values values;
        if (!fields.contains(u"ShowPart")) values.push_back({"ShowPart", false});
        if (!fields.contains(u"MarkingGenerated")) values.push_back({"MarkingGenerated", false});
        read_named_fields(rows, fields, "LibrarySymbolDrawing", values);
        const auto shape = rows.append("LibrarySymbolDrawing", collection, "Shape", values);
        bind_cached_group(rows, shape, "LibrarySymbolDrawing", groups, group);
        if (outline) {
            const auto points = rows.append("Points", shape, "Points_New");
            while (outline->next_kind() == Kind::open) {
                outline->begin(u"pt");
                const auto x = length(*outline), y = length(*outline);
                outline->end();
                (void)rows.append("Point", points, "pt", {{"X", x}, {"Y", y}});
            }
            outline->end();
        }
        read_cached_text(rows, shape, lines, name ? read_field(*name, &Reader::text) : std::u16string_view{});
    }
    input.end();
}

Node read_cached_part(LibraryImport& rows, Node definition, Reader input, std::vector<CachedPinAssignment>& pending) {
    Values values{{"Name", input.text()}, {"RefDes", input.text()}};
    auto fields = index_fields(input);
    input.end();
    auto pins = take(fields, u"Pins"), shapes = take(fields, u"Shapes"), groups_input = take(fields, u"Groups");
    auto users = take(fields, u"UserFields"), classifications = take(fields, u"CategoryTypes");
    auto body = take(fields, u"ModelBody"), supplier = take(fields, u"Suppliers");
    if (auto verification = take(fields, u"Verification")) {
        Tuple flags;
        flags.reserve(7);
        for (int count = 0; count < 7; ++count) flags.push_back(verification->boolean());
        verification->end();
        values.push_back({"Verification", std::move(flags)});
    }
    rename(fields, u"OriginX", u"Origin_X");
    rename(fields, u"OriginY", u"Origin_Y");
    rename(fields, u"CategoryName", u"Component_CategoryName");
    rename(fields, u"CategoryIndex", u"Component_CategoryIndex");
    read_named_fields(rows, fields, "CachedPart", values);
    const auto part = rows.append("CachedPart", definition, "Part", values);
    const auto groups = read_cached_groups(rows, part, "Groups", groups_input);
    if (pins) read_pins(rows, part, *pins, groups, pending);
    if (shapes) read_drawings(rows, part, *shapes, groups);
    read_cached_users(rows, part, users, true);
    read_cached_classifications(rows, part, "Component_CategoryTypes", classifications);
    if (body) {
        const auto collection = rows.append("ModelBody", part, "ModelBody");
        const bool nested = body->next_kind() == Kind::open;
        while (body->next_kind() != Kind::close) {
            if (nested) body->begin(u"Line");
            const auto line = body->text();
            if (nested) body->end();
            (void)rows.append("ModelLine", collection, "Line", {{"Text", line}});
        }
        body->end();
    }
    if (supplier) {
        auto properties = index_fields(*supplier);
        supplier->end();
        Values supplied;
        read_named_fields(rows, properties, "Suppliers", supplied);
        (void)rows.append("Suppliers", part, "Suppliers", supplied);
    }
    return part;
}

void read_slot(LibraryImport& rows, Node slot, Reader& input, const Diagnostics& diagnostics) {
    if (input.next_kind() == Kind::close) return;
    std::optional<Node> primary, first_symbol;
    std::optional<Reader> pattern;
    std::vector<CachedPinAssignment> pending;
    while (input.next_kind() == Kind::open) {
        const auto name = input.begin();
        if (name == u"Part") {
            const auto definition = rows.append("LibraryDefinition", slot, "Definition");
            const auto symbol = read_cached_part(rows, definition, input, pending);
            if (!primary) {
                primary = definition;
                first_symbol = symbol;
            }
        } else if (name == u"Pattern" && !pattern) pattern = input;
        else throw asc::Error(input.position(), "unexpected PCB ASC cache slot section");
        input.discard_record_body();
    }
    if (!primary || !pattern) throw asc::Error(input.position(), "PCB ASC cache requires a symbol and primary footprint");
    const auto physical = read_cached_footprint(rows, *primary, *pattern, diagnostics);
    if (physical.datasheet)
        rows.update("CachedPart", *first_symbol, {{"Datasheet", *physical.datasheet}});
    const bool has_pads = std::ranges::any_of(physical.pads, [](auto pad) { return pad.has_value(); });
    if (has_pads) rows.resolve(slot, "PinDefinition", *primary);
    for (const auto& [pin, index] : pending) {
        if (!has_pads)
            rows.update("LibraryPin", pin, {{"Pad", index}});
        else if (static_cast<std::uint64_t>(index) < physical.pads.size() && physical.pads[static_cast<std::size_t>(index)])
            rows.resolve(pin, "Pad", *physical.pads[static_cast<std::size_t>(index)]);
        else rows.update("LibraryPin", pin, {{"Pad", UnresolvedReference{{{"Index", index}}}}});
    }
}

std::vector<Node> read_slots(LibraryImport& rows, Node board, Reader input, const Diagnostics& diagnostics) {
    input = input.ignoring_name_prefix(u"cl_");
    auto fields = index_fields(input);
    input.end();
    const auto cache = rows.append("CacheLibrary", board, "CacheLib");
    auto categories = require(fields, u"Categories", input.position());
    (void)read_category_rows(categories, rows.assembler(), cache);
    read_asc_cache_subfolders(require(fields, u"Subfolders", input.position()), rows, cache);
    auto components = require(fields, u"Components", input.position());
    auto paths = require(fields, u"Design_Cache_Specific", input.position());
    reject_remaining(fields);

    const auto list = rows.append("Slots", cache, "Slots");
    std::vector<Node> slots;
    while (components.next_kind() == Kind::open) {
        components.begin(u"Component");
        paths.begin(u"pt");
        const auto literal = paths.text(), variable = paths.text();
        paths.end();
        const auto slot = rows.append("LibrarySlot", list, "Slot", {{"LibPath", literal}, {"VariablePath", variable}});
        read_slot(rows, slot, components, diagnostics);
        components.end();
        slots.push_back(slot);
    }
    components.end();
    paths.end();
    return slots;
}

} // namespace

CachedGroups read_cached_groups(LibraryImport& rows, Node owner, std::string_view kind, std::optional<Reader> input) {
    const auto groups = rows.append("PcbLocalGroups", owner, kind);
    CachedGroups result;
    if (!input) return result;
    const std::u16string_view saved_kind = kind == "Groups" ? u"Group" : u"Pattern_Group";
    while (input->next_kind() == Kind::open) {
        const auto name = input->begin();
        if (name != saved_kind && name != u"pt") throw asc::Error(input->position(), "unexpected PCB ASC cached group");
        const auto enabled = input->boolean();
        (void)input->strict_integer(); // Group links use saved row order.
        const auto x = length(*input), y = length(*input);
        input->end();
        result.emplace_back();
        if (enabled) result.back() = rows.append("PcbLocalGroup", groups, "pt", {{"Enabled", true}, {"X", x}, {"Y", y}});
    }
    input->end();
    return result;
}

void bind_cached_group(LibraryImport& rows, Node node, std::string_view type, const CachedGroups& groups, std::int64_t index) {
    if (index < 0) return;
    if (static_cast<std::uint64_t>(index) < groups.size() && groups[static_cast<std::size_t>(index)])
        rows.resolve(node, "Group", *groups[static_cast<std::size_t>(index)]);
    else if (std::ranges::all_of(groups, [](auto group) { return group.has_value(); }))
        rows.update(type, node, {{"Group", UnresolvedReference{{{"Index", index}}}}});
}

void read_cached_classifications(LibraryImport& rows, Node owner, std::string_view kind, std::optional<Reader> input) {
    if (!input) return;
    const auto collection = rows.append("Classifications", owner, kind);
    for (auto count = input->count(); count; --count) {
        input->begin(u"CategoryType");
        const auto type = input->text(), subtype = input->text();
        const auto key = input->strict_integer(), subkey = input->strict_integer();
        input->end();
        (void)rows.append("CategoryType", collection, "CategoryType",
            {{"Type", type}, {"SubType", subtype}, {"TypeIndex", key}, {"SubTypeIndex", subkey}});
    }
    input->end();
}

void read_cached_users(LibraryImport& rows, Node owner, std::optional<Reader> input, bool symbol) {
    if (!input) return;
    const auto collection = rows.append(symbol ? "ComponentUserFields" : "UserFields", owner, "UserFields");
    while (input->next_kind() == Kind::open) {
        input->begin(u"UserField");
        const auto name = input->text(), value = input->text();
        Values properties{{"Name", name}, {"Value", value}, {"Type", input->strict_integer()}};
        if (symbol) {
            if (input->next_kind() == Kind::atom) {
                for (const auto field : {"Show", "Align", "Horz", "Vert"}) properties.push_back({field, input->strict_integer()});
                for (const auto field : {"X", "Y", "Angle"}) properties.push_back({field, length(*input)});
            } else {
                for (const auto field : {"Show", "Align", "Horz", "Vert", "X", "Y", "Angle"})
                    properties.push_back({field, rows.definition("ComponentUserField", field).default_value.value()});
            }
        }
        input->end();
        (void)rows.append(symbol ? "ComponentUserField" : "UserField", collection, "UserField", properties);
    }
    input->end();
}

void read_cached_text(LibraryImport& rows, Node owner, std::optional<Reader> input, std::u16string_view fallback) {
    const auto list = rows.append("TextLines", owner, "TextLine");
    if (!input) {
        (void)rows.append("TextLine", list, "pt", {{"Text", fallback}});
        return;
    }
    while (input->next_kind() == Kind::open) {
        const auto name = input->begin();
        if (name != u"TextLine" && name != u"pt") throw asc::Error(input->position(), "invalid PCB ASC cached text line");
        const auto line = input->text();
        input->end();
        (void)rows.append("TextLine", list, "pt", {{"Text", line}});
    }
    input->end();
}

void read_cache_directory(LibraryImport& rows, Node board, Fields& fields, const Diagnostics& diagnostics) {
    if (const auto folders = take(fields, u"ProjectLibs_Folders")) read_asc_project_paths(*folders, rows, board, true);
    if (const auto libraries = take(fields, u"ProjectLibs_Libs")) read_asc_project_paths(*libraries, rows, board, false);

    const auto count = take(fields, u"DesignCache_Count");
    auto links = take(fields, u"DesignCache_Links");
    const auto cache = take(fields, u"CacheLib");
    const auto last = count ? read_field(*count, &Reader::strict_integer) : -1;
    if (last < -1 || (last >= 0 && (!cache || !links)) || (!count && links))
        throw asc::Error(count ? count->position() : links->position(), "invalid PCB ASC active cache link prefix");
    const auto slots = cache ? read_slots(rows, board, *cache, diagnostics) : std::vector<Node>{};
    if (!links && !count) return;
    const auto entries = rows.append("DesignCacheLinks", board, "DesignCache_Links");
    if (!links) return;
    const auto capacity = links->count();
    if (last >= static_cast<std::int64_t>(capacity))
        throw asc::Error(links->position(), "PCB ASC active cache link prefix exceeds its rows");
    std::size_t unavailable = 0;
    for (std::uint32_t i = 0; i < capacity; ++i) {
        links->begin(u"Link");
        const auto key = links->strict_integer();
        links->end();
        if (i > last) continue;
        const auto link = rows.append("DesignCacheLink", entries, "Link");
        if (key >= 0 && static_cast<std::uint64_t>(key) < slots.size())
            rows.resolve(link, "Slot", slots[static_cast<std::size_t>(key)]);
        else {
            rows.update("DesignCacheLink", link, {{"Slot", UnresolvedReference{{{"Index", key}}}}});
            ++unavailable;
        }
    }
    links->end();
    if (auto* report = diagnostics.report) {
        if (static_cast<std::int64_t>(capacity) > last + 1) report->notices.push_back({"cache-selection-capacity", "asc",
            "Removed unused library-selection capacity rows.", {}, "The active order remains editable.",
            Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
        if (unavailable) report->notices.push_back({"unresolved-design-cache-slot", "asc",
            "Retained unavailable active cache slot selections.", {}, "Assign a current slot to repair the selection.",
            Severity::warning, Operation::import_, diagnostics.file, diagnostics.label});
    }
}

} // namespace diptrace::detail::pcb_asc
