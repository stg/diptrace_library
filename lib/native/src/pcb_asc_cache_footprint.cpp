#include "pcb_asc_cache.hpp"
#include "pcb_asc_placement.hpp"

namespace diptrace::detail::pcb_asc {
namespace {

std::optional<Node> saved_member(const std::vector<std::optional<Node>>& slots, std::int64_t key) {
    return key >= 0 && static_cast<std::uint64_t>(key) < slots.size() ? slots[static_cast<std::size_t>(key)] : std::nullopt;
}

class CacheFootprintRows : private FootprintRows {
public:
    explicit CacheFootprintRows(LibraryImport& rows) : FootprintRows(rows) {}
    CachedFootprint read(Node, Reader, const Diagnostics&);

private:
    void pads(Node, Reader);
    void drawings(Node, Reader);
    void holes(Node, Reader);
    void dimensions(Node, Reader, const Diagnostics&);
    void connections(Node, Reader);
    LocalFootprint members_;
    CachedGroups groups_;
};

CachedFootprint CacheFootprintRows::read(Node definition, Reader input, const Diagnostics& diagnostics) {
    Values values{{"Name", input.text()}};
    auto fields = index_fields(input);
    input.end();
    auto pad_rows = require(fields, u"Pads", input.position()), shape_rows = require(fields, u"Shapes", input.position());
    auto hole_rows = require(fields, u"Holes", input.position()), dimension_rows = require(fields, u"Dimensions", input.position());
    auto pairs = require(fields, u"InternalConnections", input.position());
    auto group_rows = take(fields, u"Pattern_Groups"), users = take(fields, u"UserFields");
    auto categories = take(fields, u"CategoryTypes"), names = take(fields, u"PossibleNames");
    auto frame = take(fields, u"Model3D"), terminals_input = take(fields, u"PadTerminals");
    auto shape = take(fields, u"PadPoints"), top = take(fields, u"PadMask_TopSegments"), bottom = take(fields, u"PadMask_BotSegments");
    const auto datasheet = take(fields, u"Datasheet");
    rename(fields, u"Manufacturer", u"Pattern_Manufacturer");
    rename(fields, u"CategoryName", u"Pattern_CategoryName");
    rename(fields, u"CategoryIndex", u"Pattern_CategoryIndex");
    read_named_fields(rows_, fields, "Pattern", values);
    const auto pattern = rows_.append("Pattern", definition, "Pattern", values);
    groups_ = read_cached_groups(rows_, pattern, "Pattern_Groups", group_rows);
    read_cached_users(rows_, pattern, users, false);
    read_cached_classifications(rows_, pattern, "Pattern_CategoryTypes", categories);
    if (names) {
        const auto collection = rows_.append("PossibleNames", pattern, "PossibleNames");
        for (auto count = names->count(); count; --count) {
            names->begin(u"PossibleName");
            const auto name = names->text();
            names->end();
            (void)rows_.append("PossibleName", collection, "PossibleName", {{"Name", name}});
        }
        names->end();
    }
    model(pattern, frame);
    points(pattern, shape, "PadPoints");
    terminals(pattern, terminals_input);
    paste(pattern, top, "PadMask_TopSegments");
    paste(pattern, bottom, "PadMask_BotSegments");
    pads(pattern, pad_rows);
    drawings(pattern, shape_rows);
    holes(pattern, hole_rows);
    dimensions(pattern, dimension_rows, diagnostics);
    connections(pattern, pairs);
    return {std::move(members_.pads), datasheet ? std::optional<std::u16string>{read_field(*datasheet, &Reader::text)} : std::nullopt};
}

void CacheFootprintRows::pads(Node pattern, Reader input) {
    const auto collection = rows_.append("LibraryPads", pattern, "Pads");
    while (input.next_kind() == Kind::open) {
        input.begin(u"Pad");
        const auto index = input.strict_integer();
        if (index < 0 || static_cast<std::uint64_t>(index) != members_.pads.size())
            throw asc::Error(input.position(), "cached PCB ASC pad positions are not consecutive");
        const auto label = input.text(), name = input.text();
        const auto x = length(input), y = length(input);
        auto fields = index_fields(input);
        input.end();
        const auto number = key(fields, u"Number"), group = key(fields, u"Group");
        if (index == 0 || input.next_kind() == Kind::close || number != index) {
            members_.pads.push_back(std::nullopt);
            continue;
        }
        for (const auto& [old, current] : {std::pair{u"CustomSwell", u"CustomSwell_New"}, {u"CustomShrink", u"CustomShrink_New"}}) {
            if (fields.contains(current)) {
                if (const auto legacy = take(fields, old); legacy && read_field(*legacy, length) != read_field(fields.at(current), length))
                    throw asc::Error(legacy->position(), "conflicting cached PCB ASC mask values");
            } else rename(fields, old, current);
        }
        for (const auto& [saved, current] : pad_aliases)
            if (saved != u"CustomSwell" && saved != u"CustomShrink") rename(fields, saved, current);
        auto outline = take(fields, u"Point"), terminals_input = take(fields, u"PadTerminals");
        auto top = take(fields, u"PadMask_TopSegments"), bottom = take(fields, u"PadMask_BotSegments");
        Values values{{"StringNumber", label}, {"Name", name}, {"X", x}, {"Y", y}};
        read_named_fields(rows_, fields, "LibraryPad", values);
        const auto pad = rows_.append("LibraryPad", collection, "Pad", values);
        members_.pads.push_back(pad);
        bind_cached_group(rows_, pad, "LibraryPad", groups_, group);
        // An empty cached ASC contour contains no geometry or pad selections.
        if (outline && outline->next_kind() == Kind::close) outline->end();
        else points(pad, outline, "PadPoints_New");
        terminals(pad, terminals_input);
        paste(pad, top, "PadMask_TopSegments");
        paste(pad, bottom, "PadMask_BotSegments");
    }
    input.end();
}

void CacheFootprintRows::drawings(Node pattern, Reader input) {
    const auto list = rows_.append("LibraryPatternDrawings", pattern, "Shapes");
    while (input.next_kind() == Kind::open) {
        input.begin(u"Shape");
        const auto type = input.strict_integer();
        const auto locked = input.boolean();
        const auto layer = input.strict_integer();
        for (int i = 0; i < 6; ++i) (void)length(input);
        const auto caption = input.text(), font = input.text();
        const auto vector = input.boolean();
        const auto size = length(input), scale = length(input), font_width = length(input);
        const auto angle = length(input), width = length(input);
        const auto show = input.strict_integer();
        input.end();
        Fields fields;
        while (input.next_kind() == Kind::open) {
            auto next = input;
            const auto name = *next.begin();
            if (name == u"Shape") break;
            index_field(fields, name, next);
            input = next;
        }
        members_.shapes.emplace_back();
        if (members_.shapes.size() == 1 || input.next_kind() == Kind::close || type <= 0) continue;
        auto outline = take(fields, u"Point"), lines = take(fields, u"TextLines");
        const auto group = key(fields, u"Group");
        Values values{{"Type", type}, {"Locked", locked}, {"FontName", font}, {"VectorFont", vector},
            {"FontSize", size}, {"FontScale", scale}, {"FontWidth", font_width}, {"TextShow", show}};
        if (!fields.contains(u"Layer")) values.push_back({"Layer", layer});
        if (!fields.contains(u"TextAngle")) values.push_back({"TextAngle", angle});
        if (!fields.contains(u"Width")) values.push_back({"Width", width});
        read_named_fields(rows_, fields, "LibraryPatternDrawing", values);
        const auto drawing = rows_.append("LibraryPatternDrawing", list, "Shape", values);
        members_.shapes.back() = drawing;
        bind_cached_group(rows_, drawing, "LibraryPatternDrawing", groups_, group);
        points(drawing, outline, "Points_New");
        read_cached_text(rows_, drawing, lines, caption);
    }
    input.end();
}

void CacheFootprintRows::holes(Node pattern, Reader input) {
    const auto list = rows_.append("LibraryHoles", pattern, "Holes");
    while (input.next_kind() == Kind::open) {
        input.begin(u"Hole");
        const auto enabled = input.boolean(), locked = input.boolean();
        const auto x = length(input), y = length(input), diameter = length(input), drill = length(input);
        const auto group = input.strict_integer();
        input.end();
        members_.holes.emplace_back();
        if (members_.holes.size() == 1 || input.next_kind() == Kind::close || !enabled) continue;
        const auto hole = rows_.append("LibraryHole", list, "Hole",
            {{"Enabled", enabled}, {"Locked", locked}, {"X", x}, {"Y", y}, {"Diam", diameter}, {"HoleDiam", drill}});
        members_.holes.back() = hole;
        bind_cached_group(rows_, hole, "LibraryHole", groups_, group);
    }
    input.end();
}

void CacheFootprintRows::dimensions(Node pattern, Reader input, const Diagnostics& diagnostics) {
    const auto list = rows_.append("LibraryDimensions", pattern, "Dimensions");
    PcbDimensionImport imported;
    std::vector<Node> discarded;
    while (input.next_kind() == Kind::open) {
        input.begin(u"Dimension");
        auto fields = index_fields(input);
        input.end();
        const auto enabled = take(fields, u"Enabled");
        const auto group = key(fields, u"Group");
        const auto endpoint = [&](std::u16string_view side) {
            const std::u16string suffix(side);
            return LibraryEndpoint{key(fields, u"Connected" + suffix), key(fields, u"Object" + suffix, 0),
                key(fields, u"SubObject" + suffix, 0), key(fields, u"Point" + suffix, 0)};
        };
        const std::array ends{endpoint(u"1"), endpoint(u"2")};
        Values values{{"Enabled", !enabled || read_field(*enabled, &Reader::boolean)}, {"Anchor1", Null{}}, {"Anchor2", Null{}}};
        if (!fields.contains(u"FontMono")) values.push_back({"FontMono", false});
        read_named_fields(rows_, fields, "LibraryDimension", values);
        const auto row = rows_.append("LibraryDimension", list, "Dimension", values);
        bind_cached_group(rows_, row, "LibraryDimension", groups_, group);
        if (!imported.bind_local(rows_, row, ends, members_, "LibraryDimension", "LibraryPatternDrawing"))
            discarded.push_back(row);
    }
    input.end();
    if (!discarded.empty()) rows_.assembler().erase_closed_subtrees(discarded);
    imported.report(diagnostics, "asc");
}

void CacheFootprintRows::connections(Node pattern, Reader input) {
    const auto list = rows_.append("LibraryInternalConnections", pattern, "InternalConnections");
    while (input.next_kind() == Kind::open) {
        input.begin(u"IntCon");
        const auto first = saved_member(members_.pads, input.strict_integer());
        const auto second = saved_member(members_.pads, input.strict_integer());
        input.end();
        if (!first || !second) throw asc::Error(input.position(), "unavailable cached PCB ASC internal connection pad");
        const auto row = rows_.append("PcbInternalConnectionDefinition", list, "IntCon");
        rows_.resolve(row, "Pad1", *first);
        rows_.resolve(row, "Pad2", *second);
    }
    input.end();
}

} // namespace

CachedFootprint read_cached_footprint(LibraryImport& rows, Node definition, Reader input, const Diagnostics& diagnostics) {
    return CacheFootprintRows(rows).read(definition, input, diagnostics);
}

} // namespace diptrace::detail::pcb_asc
