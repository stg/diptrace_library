#include "pcb_xml_input.hpp"

namespace diptrace::detail {
namespace {

PcbSavedPadEnds saved_ends(XMLFields& fields, bool required) {
    if (required) return {{{fields.required("Comp1").integer(), fields.required("Pad1").integer()},
        {fields.required("Comp2").integer(), fields.required("Pad2").integer()}}};
    return {{{fields.integer("Comp1", -1), fields.integer("Pad1", -1)},
        {fields.integer("Comp2", -1), fields.integer("Pad2", -1)}}};
}

} // namespace

bool PcbXmlInput::connection_record(Frame& row) {
    auto& fields = row.fields;
    switch (row.tag) {
    case Tag::ratline: {
        (void)fields.integer("Id", static_cast<std::int64_t>(ratlines_.size()));
        const auto [x1, y1] = point(fields, "X1", "Y1");
        const auto [x2, y2] = point(fields, "X2", "Y2");
        ratlines_.push_back({x1, y1, x2, y2, saved_ends(fields, false), fields.boolean("Enabled", true), fields.boolean("Hidden", false)});
        break;
    }
    case Tag::main_length_rule: case Tag::length_rule: {
        constexpr std::string_view kinds[]{"By User", "By NetClass"};
        auto& input = length_inputs_.back();
        const auto type = fields.take("Type");
        const auto kind = type ? type->choice(kinds) : 0;
        if (kind < 0 || kind > 1) throw xml::Error(row.position, "unsupported length-rule type");
        input.by_class = kind == 1;
        input.class_key = fields.integer("NetClass", -1);
        input.limits.push_back({"Name", fields.text("Name", u"")});
        for (const auto field : {"FixedLength", "Delta"}) {
            const auto length = fields.take(field);
            const auto value = length ? Value{units_.to_shared(length->number())}
                : rows_.definition("PcbLengthRule", field).default_value.value();
            input.limits.push_back({field, value});
        }
        (void)fields.boolean("AnyError", false); // Derived from the retained results.
        break;
    }
    case Tag::length_connection:
        length_inputs_.back().connections.push_back({{fields.required("NetId").integer(), saved_ends(fields, true),
            units_.to_shared(fields.number("Length", 0.)), fields.boolean("Error", false)}, row.position});
        break;
    case Tag::ratlines: case Tag::length_rules: case Tag::length_connections: break;
    default: return false;
    }
    return true;
}

void PcbXmlInput::finish_connections() {
    const auto pad_at = [&](PcbImportKey key) { return saved_pad(key.first, key.second); };
    const auto ratlines = rows_.append("PcbRatlines", board(), "Ratlines");
    std::size_t stale_ratlines = 0;
    for (const auto& line : ratlines_) stale_ratlines += !append_pcb_ratline(rows_, ratlines, line, pad_at);
    if (stale_ratlines && diagnostics_.report) diagnostics_.report->notices.push_back({"stale-ratlines", "dipxml",
        "Removed ratlines whose selected pads no longer exist.", {}, "The current electrical design and valid ratlines are retained.",
        Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});

    const auto policies = rows_.append("PcbLengthRules", board(), "LengthRules");
    if (length_inputs_.empty()) return;
    PcbLengthCleanup cleanup;
    const auto attach_results = [&](Node owner, const LengthInput& input, std::optional<std::size_t> net_class) {
        const auto rules = rows_.append("PcbLengthConnections", owner, "Rules");
        PcbImportLengthScope scope{owner, {}};
        scope.connections.reserve(input.connections.size());
        for (const auto& entry : input.connections) {
            try { scope.connections.push_back(append_pcb_length_connection(rows_, rules, entry.connection, pad_at, net_keys_, net_class, cleanup)); }
            catch (const ReferenceError& error) { throw xml::Error(entry.position, error.what()); }
        }
        return scope;
    };
    KeyPositions class_positions;
    for (std::size_t i = 0; i < classes_.size(); ++i) class_positions.emplace(classes_[i].key, i);
    struct ClassResult { std::size_t slot; const LengthInput* input; };
    std::vector<std::optional<ClassResult>> selected(classes_.size());
    for (const auto& input : length_inputs_) {
        std::optional<std::size_t> net_class;
        if (input.by_class) {
            const auto found = class_positions.find(input.class_key);
            if (found == class_positions.end()) throw xml::Error(input.position, "unresolved length-rule class");
            net_class = found->second;
        }
        if (input.main) {
            const auto owner = rows_.append("PcbLengthRule", board(), "MainLengthRule", input.limits);
            if (net_class) rows_.resolve(owner, "Class", classes_[*net_class].node);
            (void)attach_results(owner, input, {});
            continue;
        }
        const auto slot = length_scopes_.size();
        length_scopes_.emplace_back();
        if (!net_class) {
            const auto owner = rows_.append("PcbLengthRule", policies, "LengthRule", input.limits);
            length_scopes_[slot] = attach_results(owner, input, {});
            continue;
        }
        if (!rows_.boolean("PcbNetClass", classes_[*net_class].node, "CheckLength")) {
            ++cleanup.discarded_classes;
            continue;
        }
        auto& result = selected[*net_class];
        if (result) ++cleanup.discarded_classes;
        result = ClassResult{slot, &input};
    }
    for (std::size_t i = 0; i < selected.size(); ++i) if (const auto& result = selected[i]) {
        const auto owner = rows_.append("PcbClassLengthResults", classes_[i].node, "LengthResults");
        length_scopes_[result->slot] = attach_results(owner, *result->input, i);
    }
    report_pcb_length_cleanup(diagnostics_, "dipxml", cleanup);
}

} // namespace diptrace::detail
