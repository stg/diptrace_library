#include <diptrace/detail/library_output.hpp>
#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/numeric.hpp>

#include <algorithm>
#include <cmath>
#include <diptrace/value.hpp>
#include <set>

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
namespace {
LibraryFrame project_library_frame(const Record& pattern, double (*project)(double), bool use_asc_origin) {
    const auto current = footprint_body_bounds(pattern);
    LibraryFrame frame;
    if (!current) return frame;
    frame.center = current->center();
    if (use_asc_origin) {
        // A centered coordinate system may split the ASC grid in half.
        // Anchor any affected axis at the authored origin so rounding
        // cannot shift the saved geometry relative to that origin.
        const auto axis = [&](double center, std::string_view origin_field) {
            const auto origin = pattern.number(origin_field);
            const auto distance = origin - center;
            const auto saved = project(distance);
            return distance == saved || std::nextafter(distance, saved) == saved ? center : origin;
        };
        frame.center = {axis(frame.center.x, "OriginX"), axis(frame.center.y, "OriginY")};
    }
    const auto receiving = project ? footprint_body_bounds(pattern, {frame.center, project}) : current;
    if (receiving) {
        const auto width = project ? project(receiving->width()) : receiving->width();
        const auto height = project ? project(receiving->height()) : receiving->height();
        frame.width = width > 0 ? width : .0001;
        frame.height = height > 0 ? height : .0001;
    }
    return frame;
}
}
LibraryFrame library_frame(const Record& pattern, double (*project)(double)) {
    return project_library_frame(pattern, project, false);
}
LibraryFrame library_asc_frame(const Record& pattern) {
    return project_library_frame(pattern, round_four_decimals, true);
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
    if ((supplier.has("SourceLocator") && !supplier.text("SourceLocator").empty()) || optional_boolean(supplier, "MainSupplier", false)
            || (supplier.child_count("Prices") && supplier.child("Prices").child_count("Quote")))
        notices.add("supplier-details", "Destination omits supplier source, primary choice and price breaks.", supplier,
            "the source details remain; principal supplier strings are retained");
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
}

LibraryPadSlots::LibraryPadSlots(const Record& component, std::size_t pad_count, std::size_t max_slots)
    : pad_count_(pad_count) {
    if (!pad_count || pad_count >= max_slots) return;
    std::set<std::int64_t> unavailable;
    for (const auto& part : component.child("Parts").children("Part"))
        if (part.child_count("Pins")) for (const auto& pin : part.child("Pins").children("Pin")) {
            const auto value = pin.get("Pad");
            if (const auto* missing = std::get_if<UnresolvedReference>(&value))
                if (const auto key = unresolved_index(*missing); key && *key >= 1) unavailable.insert(*key);
        }
    if (unavailable.empty() || *unavailable.begin() > static_cast<std::int64_t>(pad_count)) return;
    positions_.reserve(pad_count);
    auto gap = unavailable.begin();
    std::int64_t slot = 1;
    auto padding = max_slots - pad_count;
    for (std::size_t i = 0; i < pad_count; ++i) {
        while (padding && gap != unavailable.end() && *gap == slot) {
            ++gap;
            ++slot;
            --padding;
        }
        positions_.push_back(slot++);
    }
}

std::size_t LibraryPadSlots::reserved() const {
    return positions_.empty() ? 0 : static_cast<std::size_t>(positions_.back()) - pad_count_;
}

std::int64_t LibraryPadSlots::position(std::int64_t ordinal_key) const {
    if (positions_.empty() || ordinal_key <= 0) return ordinal_key;
    return positions_.at(static_cast<std::size_t>(ordinal_key - 1));
}

std::int64_t LibraryPadSlots::pin(ExportNotices& notices, const Record& source) const {
    if (positions_.empty()) return local_position(notices, source, "Pad", 1, pad_count_);
    const auto selection = source.get("Pad");
    if (const auto* target = std::get_if<Record>(&selection)) return position(static_cast<std::int64_t>(target->ordinal()) + 1);
    if (const auto* missing = std::get_if<UnresolvedReference>(&selection)) {
        if (const auto key = unresolved_index(*missing); key && *key >= 1 && !std::ranges::binary_search(positions_, *key)) {
            retained_local_position(notices, source);
            return *key;
        }
        omitted_local_position(notices, source);
    }
    return -1;
}

std::int64_t local_position(ExportNotices& notices, const Record& source, std::string_view reference,
                            std::int64_t offset, std::optional<std::size_t> emitted_targets) {
    const auto value = source.get(reference);
    if (const auto* target = std::get_if<Record>(&value)) return static_cast<std::int64_t>(target->ordinal()) + offset;
    if (const auto* missing = std::get_if<UnresolvedReference>(&value)) {
        if (emitted_targets) {
            const auto key = unresolved_index(*missing);
            if (key && *key >= offset && static_cast<std::uint64_t>(*key - offset) >= *emitted_targets) {
                retained_local_position(notices, source);
                return *key;
            }
        }
        omitted_local_position(notices, source);
    }
    return -1;
}
std::array<std::int64_t, 4> dimension_endpoint(ExportNotices& notices, const Record& source, std::string_view side,
                                               const LibraryPadSlots& pads) {
    const auto value = source.get("Attachment" + std::string(side));
    if (std::holds_alternative<UnresolvedReference>(value)) {
        const auto mode = source.integer("Connected" + std::string(side));
        if (mode < 0 || mode > 3) throw std::invalid_argument("unavailable dimension mode has no positional mapping");
        notices.add("unresolved-local-reference", "An unavailable dimension endpoint exports as unassigned.", source,
            "the unresolved source endpoint and geometry remain editable");
    } else if (!std::holds_alternative<Null>(value)) {
        std::array endpoint{source.integer("Connected" + std::string(side)), source.integer("Object" + std::string(side)),
            source.integer("SubObject" + std::string(side)), source.integer("Point" + std::string(side))};
        if (endpoint[0] == 0) endpoint[2] = pads.position(endpoint[2]);
        if (endpoint[0] == 3) endpoint[1] = pads.position(endpoint[1]);
        return endpoint;
    }
    return {-1, -1, -1, -1};
}
} // namespace diptrace::detail
