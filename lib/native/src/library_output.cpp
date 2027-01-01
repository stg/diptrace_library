#include <diptrace/detail/library_output.hpp>
#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/numeric.hpp>

#include <algorithm>
#include <cmath>
#include <diptrace/value.hpp>
#include <set>
#include <utility>

namespace diptrace::detail {
namespace {
std::size_t notice_key(std::string_view rule, std::string_view path) {
    const std::hash<std::string_view> hash;
    const auto prefix = hash(rule);
    return prefix ^ (hash(path) + (prefix << 6) + (prefix >> 2));
}
}

ExportNotices::ExportNotices(const Diagnostics& diagnostics, std::string_view format)
    : diagnostics_(diagnostics), format_(format), indexed_(diagnostics.report ? diagnostics.report->notices.size() : 0) {}
void ExportNotices::add(std::string_view rule, std::string_view message, const Record& record,
                        std::string_view recoverability, Severity severity) const {
    if (!diagnostics_.report) return;
    const auto path = record.path();
    auto& notices = diagnostics_.report->notices;
    // Other exporters may append to the same report. Include their additions
    // after this collector's starting position, without rescanning old rows.
    for (; indexed_ < notices.size(); ++indexed_) {
        const auto& added = notices[indexed_];
        for (const auto& location : added.paths) paths_.emplace(notice_key(added.rule, location), indexed_);
    }
    const auto [begin, end] = paths_.equal_range(notice_key(rule, path));
    for (auto match = begin; match != end; ++match) {
        const auto& notice = notices[match->second];
        if (notice.rule == rule && std::ranges::find(notice.paths, path) != notice.paths.end()) return;
    }
    notices.push_back({std::string(rule), std::string(format_), std::string(message), {path}, std::string(recoverability),
                       severity, Operation::export_, diagnostics_.file, diagnostics_.label});
}
LibraryFrame library_frame(const Record& pattern, const PhysicalProjection& projection, LengthScale units) {
    std::optional<geometry::Bounds> arcs;
    const auto body = footprint_body_bounds(pattern, projection, &arcs);
    if (!body) return {};
    const auto width = body->width(), height = body->height();
    return {standalone_xml_footprint_center(*body, arcs, units), width > 0 ? width : .0001, height > 0 ? height : .0001};
}
double optional_number(const Record& record, std::string_view field, double fallback) { return record.has(field) ? record.number(field) : fallback; }
bool optional_boolean(const Record& record, std::string_view field, bool fallback) { return record.has(field) ? record.boolean(field) : fallback; }
std::int64_t optional_integer(const Record& record, std::string_view field, std::int64_t fallback) { return record.has(field) ? record.integer(field) : fallback; }
text::Style library_text_style(const Record& record, std::u16string_view family, bool fractional_size, bool monospaced) {
    const auto size = optional_number(record, "FontSize", 6);
    return {fractional_size ? size : round_integral(size), optional_number(record, "FontWidth", -1), optional_number(record, "FontScale", 1),
        monospaced && optional_boolean(record, "FontMono", false), optional_boolean(record, "VectorFont", true), family};
}
void report_font_projection(ExportNotices& notices, const Record& record, bool fractional_size, bool monospaced) {
    const auto size = optional_number(record, "FontSize", 6);
    if (!fractional_size && size != round_integral(size)) notices.add("fractional-font-size", "Destination font sizes are rounded to integral values.", record,
        "the source fractional size remains unchanged");
    if (!monospaced && optional_boolean(record, "FontMono", false)) notices.add("monospaced-font", "Destination omits monospaced vector-font selection.", record,
        "the source font selection remains unchanged");
}
void report_supplier_omissions(ExportNotices& notices, const Record& supplier) {
    if ((supplier.has("SourceLocator") && !supplier.text("SourceLocator").empty())
            || (supplier.child_count("Prices") && supplier.child("Prices").child_count("Quote")))
        notices.add("supplier-details", "Destination omits supplier source locators and price breaks.", supplier,
            "The principal supplier strings remain available.");
    if (optional_boolean(supplier, "MainSupplier", false))
        notices.add("supplier-preference", "Destination omits the cached preferred-supplier match.", supplier,
            "The preferred-supplier match depends on application settings.", Severity::info);
}

void report_cached_user_field_label_omissions(const ExportNotices& notices, const Record& part) {
    if (!notices.enabled() || !part.child_count("UserFields")) return;
    constexpr std::string_view choices[]{"Show", "Align", "Horz", "Vert"};
    constexpr std::string_view placement[]{"X", "Y", "Angle"};
    for (const auto& field : part.child("UserFields").children("UserField")) {
        if (std::ranges::any_of(choices, [&](auto name) { return field.integer(name) != 0; })
                || std::ranges::any_of(placement, [&](auto name) { return field.number(name) != 0.; }))
            notices.add("cached-label-options", "The destination omits cached user-field label choices.", field,
                        "The field name and value remain in the output.");
    }
}

void write_binary_design_supplier(wire::Writer& output, const Record& owner, bool prices) {
    const auto supplier = owner.child_count("Suppliers") ? owner.child("Suppliers") : Record{};
    for (const auto field : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "SourceLocator", "Currency"}) {
        const auto value = supplier.valid() ? supplier.get(field, Null{}) : Value{Null{}};
        const auto* text = std::get_if<std::u16string>(&value);
        if (!text && !std::holds_alternative<Null>(value))
            throw std::invalid_argument("binary supplier field requires text");
        output.text(text ? std::u16string_view(*text) : std::u16string_view{});
    }
    if (!prices) return;
    const auto quotes = supplier.valid() && supplier.child_count("Prices")
        ? supplier.child("Prices").children("Quote") : std::vector<Record>{};
    if (quotes.size() > 1'000'000) throw std::length_error("binary supplier price count exceeds its wire range");
    output.integer(static_cast<std::int32_t>(quotes.size()));
    for (const auto& quote : quotes) {
        const auto quantity = quote.integer("Quantity");
        if (quantity < -1'000'000 || quantity > 1'000'000)
            throw std::invalid_argument("binary supplier quantity exceeds its wire range");
        output.integer(static_cast<std::int32_t>(quantity));
        output.number(quote.number("Price"));
    }
}
void report_library_omissions(ExportNotices& notices, const Record& pattern, bool internal_connections) {
    if (optional_boolean(pattern, "Sided", false)) notices.add("default-pad-side", "Destination omits the bottom side of the default pad style.", pattern,
        "individual pad sides are retained");
    if (pattern.child_count("Suppliers")) report_supplier_omissions(notices, pattern.child("Suppliers"));
    if (internal_connections && pattern.child_count("InternalConnections") && pattern.child("InternalConnections").child_count())
        notices.add("pattern-internal-connections", "Standalone pattern formats omit electrical internal connections.", pattern,
            "the source connections remain editable; component-library output can retain them");
}
namespace {
std::optional<std::int64_t> unresolved_index(const UnresolvedReference& missing) {
    if (missing.selector.size() == 1 && missing.selector.front().name == "Index")
        if (const auto key = std::get_if<std::int64_t>(&missing.selector.front().value)) return *key;
    return {};
}
void retained_local_position(ExportNotices& notices, const Record& source) {
    notices.add("unresolved-local-reference", "Retained the unavailable local selection.", source,
                "The saved index stays unassigned.", Severity::info);
}
void omitted_local_position(ExportNotices& notices, const Record& source) {
    notices.add("unresolved-local-reference", "An unavailable local target exports as unassigned.", source,
                "The source selection, geometry and text remain editable.");
}
std::array<std::int64_t, 4> endpoint_keys(const Record& dimension, const std::string& side) {
    return {dimension.integer("Connected" + side), dimension.integer("Object" + side),
            dimension.integer("SubObject" + side), dimension.integer("Point" + side)};
}
LibrarySlotKind endpoint_kind(std::int64_t mode) {
    return mode == 3 ? LibrarySlotKind::pad : static_cast<LibrarySlotKind>(mode);
}
std::int64_t& endpoint_member(std::array<std::int64_t, 4>& endpoint) {
    return endpoint[endpoint[0] == 3 ? 1 : 2];
}
}

LibraryFootprintSlots::LibraryFootprintSlots(const Record& pattern, const Record& component, LibrarySlotOptions options)
    : unattached_component_(pattern.valid() ? Record{} : component) {
    if (!pattern.valid()) return;
    const std::array<std::string_view, 3> collections{"Pads", "Shapes", "Holes"};
    for (std::size_t i = 0; i < arrays_.size(); ++i)
        if (pattern.child_count(collections[i])) arrays_[i].count = pattern.child(collections[i]).child_count();

    std::array<std::set<std::int64_t>, 3> unavailable;
    if (component.valid() && arrays_.front().count && arrays_.front().count < options.max_slots) {
        for (const auto& part : component.child("Parts").children("Part")) {
            if (!part.child_count("Pins")) continue;
            for (const auto& pin : part.child("Pins").children("Pin")) {
                if (!options.inactive_pins && !pin.boolean("Enabled")) continue;
                const auto value = pin.get("Pad");
                if (const auto* missing = std::get_if<UnresolvedReference>(&value))
                    if (const auto key = unresolved_index(*missing); key && *key >= 1) unavailable.front().insert(*key);
            }
        }
    }
    if (options.inactive_dimensions && pattern.child_count("Dimensions")) {
        for (const auto& dimension : pattern.child("Dimensions").children("Dimension")) {
            if (dimension.boolean("Enabled")) continue;
            for (const auto side : {"1", "2"}) {
                if (!std::holds_alternative<UnresolvedReference>(dimension.get("Attachment" + std::string(side))) ||
                    dimension.target("AttachmentContainer" + std::string(side))) continue;
                auto endpoint = endpoint_keys(dimension, side);
                if (endpoint[0] < 0 || endpoint[0] > 3) continue;
                const auto key = endpoint_member(endpoint);
                if (key >= 1) unavailable[static_cast<std::size_t>(endpoint_kind(endpoint[0]))].insert(key);
            }
        }
    }
    for (std::size_t i = 0; i < arrays_.size(); ++i) {
        auto& [count, positions] = arrays_[i];
        const auto& keys = unavailable[i];
        if (!count || count >= options.max_slots || keys.empty() || *keys.begin() > static_cast<std::int64_t>(count)) continue;
        positions.reserve(count);
        auto gap = keys.begin();
        std::int64_t slot = 1;
        auto padding = options.max_slots - count;
        for (std::size_t row = 0; row < count; ++row) {
            while (padding && gap != keys.end() && *gap == slot) {
                ++gap;
                ++slot;
                --padding;
            }
            positions.push_back(slot++);
        }
    }
}

std::size_t LibraryFootprintSlots::reserved(LibrarySlotKind kind) const {
    const auto& [count, positions] = arrays_[static_cast<std::size_t>(kind)];
    return positions.empty() ? 0 : static_cast<std::size_t>(positions.back()) - count;
}

std::int64_t LibraryFootprintSlots::position(std::int64_t ordinal_key, LibrarySlotKind kind) const {
    const auto& positions = arrays_[static_cast<std::size_t>(kind)].positions;
    if (positions.empty() || ordinal_key <= 0) return ordinal_key;
    return positions.at(static_cast<std::size_t>(ordinal_key - 1));
}

bool LibraryFootprintSlots::occupied(std::int64_t key, LibrarySlotKind kind) const {
    const auto& [count, positions] = arrays_[static_cast<std::size_t>(kind)];
    return key > 0 && (positions.empty() ? static_cast<std::uint64_t>(key) <= count
                                         : std::ranges::binary_search(positions, key));
}

std::int64_t LibraryFootprintSlots::pin(ExportNotices& notices, const Record& source) const {
    const auto selection = source.get("Pad");
    if (const auto* target = std::get_if<Record>(&selection)) return position(static_cast<std::int64_t>(target->ordinal()) + 1);
    if (const auto* missing = std::get_if<UnresolvedReference>(&selection)) {
        if (const auto key = unresolved_index(*missing); key && *key > 0) {
            if (!occupied(*key)) {
                if (unattached_component_.valid()) report_unattached_component_pads(notices, unattached_component_);
                else retained_local_position(notices, source);
                return *key;
            }
        }
        omitted_local_position(notices, source);
    }
    return -1;
}

void report_omitted_component_symbol_header(const ExportNotices& notices, const Record& part) {
    if (part.has("SymbolName") || part.has("SymbolRefDes"))
        notices.add("component-symbol-header", "The destination omits the symbol's separate name or reference prefix.", part,
                    "the symbol header remains editable in the source model");
}

ComponentSymbolHeader component_symbol_header(const ExportNotices& notices, const Record& part,
                                              const Record& component, bool primary) {
    if (primary) report_omitted_component_symbol_header(notices, part);
    const bool local_name = !primary && part.has("SymbolName");
    const bool local_refdes = !primary && part.has("SymbolRefDes");
    auto name = local_name ? part.text("SymbolName") : component.text("Name");
    auto refdes = local_refdes ? part.text("SymbolRefDes") : component.text("RefDes");
    const bool shared = (!local_name || name == component.text("Name"))
                     && (!local_refdes || refdes == component.text("RefDes"));
    return {std::move(name), std::move(refdes), shared};
}

const Record& component_symbol_user_fields_owner(const ExportNotices& notices, const Record& part,
                                                 const Record& component, bool primary) {
    if (primary && part.child_count("UserFields") && part.child("UserFields").child_count("UserField"))
        notices.add("primary-symbol-user-fields", "The primary symbol shares the component's user field list.", part,
            "The separate symbol fields remain editable in the source model.");
    return primary ? component : part;
}

void report_unattached_component_pads(ExportNotices& notices, const Record& component) {
    notices.add("component-pad-selectors-without-footprint", "Retained pin pad selectors on a component without a footprint.",
        component, "The saved selectors remain available in the output.", Severity::info);
}

std::int64_t local_position(ExportNotices& notices, const Record& source, std::string_view reference,
                            std::int64_t offset, std::optional<std::size_t> emitted_targets,
                            std::optional<std::int64_t> maximum_key) {
    const auto value = source.get(reference);
    if (const auto* target = std::get_if<Record>(&value)) return static_cast<std::int64_t>(target->ordinal()) + offset;
    if (const auto* missing = std::get_if<UnresolvedReference>(&value)) {
        if (emitted_targets) {
            const auto key = unresolved_index(*missing);
            if (key && *key >= offset && (!maximum_key || *key <= *maximum_key)
                    && static_cast<std::uint64_t>(*key - offset) >= *emitted_targets) {
                retained_local_position(notices, source);
                return *key;
            }
        }
        omitted_local_position(notices, source);
    }
    return -1;
}
std::array<std::int64_t, 4> dimension_endpoint(ExportNotices& notices, const Record& source, std::string_view side,
                                               const LibraryFootprintSlots& slots) {
    const std::string suffix(side);
    const auto value = source.get("Attachment" + suffix);
    if (std::holds_alternative<Null>(value)) return {-1, -1, -1, -1};
    auto endpoint = endpoint_keys(source, suffix);
    const bool unresolved = std::holds_alternative<UnresolvedReference>(value);
    if (endpoint[0] < 0 || endpoint[0] > 3) {
        if (unresolved && source.boolean("Enabled")) throw std::invalid_argument("unavailable dimension mode has no positional mapping");
        return endpoint;
    }
    const auto kind = endpoint_kind(endpoint[0]);
    auto& member = endpoint_member(endpoint);
    if (!unresolved) {
        member = slots.position(member, kind);
        return endpoint;
    }
    if (!source.boolean("Enabled")) {
        if (source.target("AttachmentContainer" + suffix)) {
            member = slots.position(member, kind);
            return endpoint;
        }
        if (!slots.occupied(member, kind)) return endpoint;
    }
    notices.add("unresolved-local-reference", "An unavailable dimension endpoint exports as unassigned.", source,
        "the unresolved source endpoint and geometry remain editable");
    return {-1, -1, -1, -1};
}
} // namespace diptrace::detail
