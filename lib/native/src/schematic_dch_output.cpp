#include "schematic_dch_output.hpp"
#include "schematic_dch_encoder.hpp"
#include "schematic_label_output.hpp"
#include "generated/schematic_revisions.inc"

#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/dch_compatibility.hpp>
#include <diptrace/detail/library_output.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/text_model.hpp>
#include <diptrace/schematic.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <unordered_map>

namespace diptrace::detail {

std::u16string DchEncoder::text_or_empty(const Record& record, std::string_view field) {
    auto value = record.get(field, Null{});
    if (auto* text = std::get_if<std::u16string>(&value)) return std::move(*text);
    if (std::holds_alternative<Null>(value)) return {};
    throw std::invalid_argument("schematic text field requires a string");
}

std::int64_t DchEncoder::ordinal_key(const Record& record, std::string_view binding, std::string_view field, std::size_t size) const {
    const auto saved = output_ordinal(record, binding, field, size, "DCH");
    if (options_.compact_inactive)
        if (const auto target = record.target(binding))
            return saved - static_cast<std::int64_t>(target->ordinal()) + static_cast<std::int64_t>(records_.ordinal(*target));
    return saved;
}

DchEncoder::DchEncoder(int version, const schematic::DchOutputContext& options, std::ostream* stream)
    : version_(version), options_(options), out_(stream), notices_(options.diagnostics, "dch") {}

std::vector<std::uint8_t> DchEncoder::encode(const Document& document, DchOutputExtent extent) {
    if (document.schema() != schematic::schema()) throw std::invalid_argument("DCH output requires a schematic document");
    document.validate();
    const auto root = document.root();
    const auto drawing = root.child("Schematic");
    const auto display = drawing.child("Settings");
    marking_style_ = options_.marking_style.value_or(schematic::MarkingStyle{
        .font_size = optional_number(display, "PartFontSize", 2.),
        .font_width = drawing.number("PartFontWidth"), .font_scale = drawing.number("PartFontScale"),
        .vector = drawing.boolean("PartFontVector"), .font_color = optional_integer(display, "PartFontColor", 0),
        .monospaced = optional_boolean(display, "PartFontMono", false),
    });
    project_dir_ = options_.project_dir.value_or(drawing.text("ProjectDir"));
    records_ = SchematicOutputRecords(drawing, options_.compact_inactive, &notices_);
    user_fields_ = project_user_field_choices(drawing, options_.refresh_user_fields, options_.additional_user_fields, &notices_);
    header(root, drawing);
    if (extent != DchOutputExtent::header) {
        if (extent >= DchOutputExtent::cache) records_.project_inherited_cache_pad_numbers(drawing, notices_);
        project_captions(drawing);
        const SchematicKeyPlan keys(drawing, &records_, &notices_);
        for (const auto& part : records_.children(drawing, "Components", "Part")) placed_component(part, keys);
        if (extent >= DchOutputExtent::base) {
            page_connectors(drawing, keys);
            sheet_drawings(drawing, keys);
            topology(drawing, keys);
            page_layouts(drawing);
            tables(drawing, keys);
            settings(drawing.child("Settings"));
        }
        if (extent >= DchOutputExtent::cache) {
            early_extensions(drawing, keys);
            library_cache(drawing, keys);
        }
        if (extent >= DchOutputExtent::common) common_extensions(root, drawing, keys);
        if (extent >= DchOutputExtent::drawings) drawing_extensions(drawing);
        if (extent >= DchOutputExtent::project) project_extensions(drawing, keys);
        if (extent == DchOutputExtent::complete) recent_extensions(drawing);
    }
    records_.report(options_.diagnostics, "dch");
    return std::move(out_).finish();
}

void DchEncoder::integer(std::int64_t value) {
    if (value < -1'000'000 || value > 1'000'000) throw std::invalid_argument("DCH integer exceeds its wire range");
    out_.integer(static_cast<std::int32_t>(value));
}

void DchEncoder::count(std::size_t value) {
    if (value > 1'000'000) throw std::length_error("DCH record array exceeds its wire range");
    out_.integer(static_cast<std::int32_t>(value));
}

void DchEncoder::rounded_integer(double value) {
    const auto rounded = round_integral(value);
    if (rounded < -1'000'000. || rounded > 1'000'000.) throw std::invalid_argument("DCH rounded integer exceeds its wire range");
    out_.integer(static_cast<std::int32_t>(rounded));
}

void DchEncoder::integers(const Record& record, std::initializer_list<std::string_view> fields) {
    for (const auto field : fields) {
        // A few wire integers represent quantities in the current model
        // (for example ExternalRadius). They still must be integral here.
        const auto value = record.number(field);
        if (value < -1'000'000. || value > 1'000'000. || std::trunc(value) != value)
            throw std::invalid_argument("DCH integer field out of range or fractional: " + std::string(field));
        out_.integer(static_cast<std::int32_t>(value));
    }
}

void DchEncoder::numbers(const Record& record, std::initializer_list<std::string_view> fields) {
    for (const auto field : fields) out_.number(record.number(field));
}

void DchEncoder::flags(const Record& record, std::initializer_list<std::string_view> fields) {
    for (const auto field : fields) out_.boolean(record.boolean(field));
}

void DchEncoder::texts(const Record& record, std::initializer_list<std::string_view> fields) {
    for (const auto field : fields) out_.text(record.text(field));
}

void DchEncoder::colors(const Record& record, std::initializer_list<std::string_view> fields) {
    for (const auto field : fields) color(record.integer(field));
}

void DchEncoder::color(std::int64_t value) {
    if (value < 0 || value > 0xffffff) throw std::invalid_argument("DCH color exceeds its RGB range");
    out_.color(static_cast<std::uint32_t>(value));
}

void DchEncoder::sheet_and_group(const Record& record, const SchematicKeyPlan& keys) {
    integer(ordinal_key(record, "Sheet", "Page", page_count_));
    integer(output_key(keys.groups, record.get("GroupRef")));
}

void DchEncoder::points(const Record& owner, std::string_view collection) {
    if (!owner.child_count(collection)) { count(0); return; }
    const auto rows = owner.child(collection).children("pt");
    count(rows.size());
    for (const auto& point : rows) numbers(point, {"X", "Y"});
}

void DchEncoder::first_line(const Record& drawing) {
    if (!drawing.child_count("TextLine")) { out_.text(u""); return; }
    const auto lines = drawing.child("TextLine");
    out_.text(lines.child_count("pt") ? text_or_empty(lines.child("pt"), "Text") : std::u16string{});
}

void DchEncoder::text_rows(const Record& owner, std::string_view collection, std::string_view kind, std::string_view field) {
    const auto rows = records_.children(owner, collection, kind);
    count(rows.size());
    for (const auto& row : rows) out_.text(row.text(field));
}

void DchEncoder::user_fields(const Record& owner) {
    const auto fields = records_.children(owner, "UserFields", "UserField");
    count(fields.size());
    for (const auto& field : fields) {
        texts(field, {"Name", "Value"});
        integers(field, {"Type"});
    }
}

void DchEncoder::header(const Record& root, const Record& drawing) {
    const auto pages = records_.children(drawing, "Pages", "Page");
    const auto active = drawing.get("ActivePage");
    const auto* page = std::get_if<Record>(&active);
    if (pages.empty() || (!page && !std::holds_alternative<Null>(active)))
        throw ReferenceError("DCH output requires an existing active page");
    if (!page) notices_.add("active-sheet-default", "Selected the first sheet for DCH output.", drawing,
                            "The design has no saved active sheet.", Severity::info);
    write_binary_header(out_, Format::dch, version_);
    out_.number(binary_viewport_factor(root.number("Scale")));
    rounded_integer(root.number("Xpos"));
    rounded_integer(root.number("Ypos"));
    count(page ? page->ordinal() : 0);
    page_count_ = pages.size();
    count(page_count_);
    for (const auto& sheet : pages) { out_.text(sheet.text("Name")); integer(sheet.integer("PageType")); }
    count(0); // Current releases do not use the old external picture count.
    const auto labels = global_label_slots(drawing, user_fields_);
    for (const auto& label : labels) { integer(label.mode); integer(label.alignment); }
    out_.boolean(drawing.boolean("HidePower"));
    numbers(drawing, {"OriginX", "OriginY"});
    for (const auto& label : labels) out_.text(label.user_field);
    out_.boolean(marking_style_.vector);
    out_.number(marking_style_.font_width);
    out_.number(marking_style_.font_scale);
    const auto classes = records_.children(drawing, "NetClasses", "NetClass");
    class_count_ = classes.size();
    count(class_count_);
    for (const auto& item : classes) {
        out_.text(item.text("Name")); integer(item.integer("Type"));
        numbers(item, {"Width", "Clearance"}); integer(item.integer("UpdateId"));
    }
    count(records_.children(drawing, "Components", "Part").size());
}

void DchEncoder::placed_component(const Record& part, const SchematicKeyPlan& keys) {
    flags(part, {"Enabled", "Selected"});
    integer(part.integer("Type"));
    integer(output_hierarchy_page(part, keys, page_count_, "DCH"));
    integer(part.integer("Number2"));
    integer(ordinal_key(part, "Sheet", "Page", page_count_));
    const auto turns = quarter_turns(part.number("Angle"), 360.);
    integer(turns);
    integer(output_key(keys.groups, part.get("GroupRef")));
    integer(keys.parts.at(part));
    numbers(part, {"X", "Y", "Width", "Height"});
    texts(part, {"Name", "RefDes", "Value", "BaseRefDes", "BaseName"});
    integer(0); integer(0); // Instance markings have their own later section.
    out_.boolean(part.boolean("LockProperties"));
    integers(part, {"PartNumber", "PartType"});
    texts(part, {"PartName", "PartDescriptor"});
    out_.boolean(part.boolean("AllowParts"));
    integer(0); integer(0);
    integer(part.integer("ShowNumbers"));
    for (int i = 0; i != 4; ++i) out_.number(0.);
    out_.text(part.text("PartString"));
    integer(part.integer("HiddenId"));
    user_fields(part);
    integer(-1); integer(-1);
    out_.boolean(part.boolean("Locked"));
    const auto angle = static_cast<double>(turns) * (std::numbers::pi / 2.);
    if (part.number("Angle") != static_cast<double>(turns) * 90.)
        notices_.add("schematic-angle-normalization", "Placement uses quarter turns in DCH output.",
                     part, "The model retains its authored angle.", Severity::info);
    out_.number(angle);
    out_.text(part.text("LibPath"));
    integer(part.integer("ModelType"));

    text_rows(part, "ModelBody", "Line", "Text");
    out_.text(part.text("ModelString"));
    out_.text(text_or_empty(part, "Datasheet"));
    flags(part, {"HorzFlip", "VertFlip"});
    symbol_pins(part, keys, true);
    symbol_drawings(part, true);
    placed_footprint(part);
}

void DchEncoder::symbol_pins(const Record& part, const SchematicKeyPlan& keys, bool placed) {
    const auto pins = records_.children(part, "Pins", "Pin");
    std::optional<std::vector<Record>> pads;
    std::optional<std::vector<Record>> live_pads;
    std::optional<std::unordered_map<std::u16string, std::size_t>> pad_labels;
    const bool assigns_pads = part.boolean("Enabled") && part.integer("PartType") == 0;
    const auto saved_pads = [&]() -> const std::vector<Record>& {
        if (!pads) {
            const auto footprint = placed ? records_.footprint(part) : part.parent()->child("Pattern");
            pads = records_.children(footprint, "Pads", "Pad");
        }
        return *pads;
    };
    count(pins.size());
    for (const auto& pin : pins) {
        const bool enabled = pin.boolean("Enabled");
        auto label = text_or_empty(pin, "StringNumber");
        out_.boolean(enabled);
        integers(pin, {"Type", "Orientation"});
        bool unbound_pad;
        auto number = output_pin_number(pin, keys, &unbound_pad);
        if (number >= 0 && enabled && assigns_pads && (unbound_pad || keys.replacement_pad_number(pin))) {
            const auto& footprint_pads = saved_pads();
            if (unbound_pad) number = output_unavailable_pad_number(pin, number, footprint_pads.size(), notices_);
            if (number >= 0 && footprint_pads.size() > 2 && !selects_interior_schematic_pad(number, footprint_pads.size())) {
                if (!label.empty()) {
                    if (!pad_labels) {
                        pad_labels.emplace();
                        for (const auto& pad : std::span{footprint_pads}.subspan(1, footprint_pads.size() - 2)) {
                            const auto pad_label = pad.text("StringNumber");
                            if (pad.follows_ordinal("Number_New") && !pad_label.empty())
                                ++(*pad_labels)[lowercase_text(pad_label)];
                        }
                    }
                    const auto match = pad_labels->find(lowercase_text(label));
                    if (match != pad_labels->end() && match->second == 1) {
                        number = -1;
                        notices_.add("unresolved-pad-assignment", "DCH omits an unavailable pin selector that would bind by label.",
                            pin, "The exported pin is unassigned. The source selector remains editable.");
                    }
                }
            }
        }
        if (enabled && assigns_pads && !label.empty()) {
            const auto selection = pin.get("Pad");
            const auto* target = std::get_if<Record>(&selection);
            if (!target || target->text("StringNumber") != label) {
                const auto& footprint_pads = saved_pads();
                const Record* written = nullptr;
                if (selects_interior_schematic_pad(number, footprint_pads.size())) {
                    const auto& pad = footprint_pads[static_cast<std::size_t>(number)];
                    if (pad.follows_ordinal("Number_New")) written = &pad;
                }
                if (footprint_pads.size() > 2 && ((!target && !written) || (written && target && *written == *target))) {
                    if (!live_pads) {
                        live_pads.emplace();
                        for (const auto& pad : std::span{footprint_pads}.subspan(1, footprint_pads.size() - 2))
                            if (pad.follows_ordinal("Number_New")) live_pads->push_back(pad);
                    }
                    label = project_schematic_pin_label(pin, std::move(label), target, *live_pads, notices_);
                }
            }
        }
        integer(number);
        if (placed) {
            auto net = pin.get("Net");
            if (const auto* target = std::get_if<Record>(&net); target && records_.omits(*target)) net = Null{};
            integer(output_key(keys.nets, net));
        }
        numbers(pin, {"X", "Y", "Length"});
        out_.text(pin.text("Name"));
        out_.text(label);
        if (placed) out_.boolean(pin.boolean("FConnect"));
        out_.boolean(pin.boolean("ShowName"));
        numbers(pin, {"PinNumXShift", "PinNumYShift", "PinNameXShift", "PinNameYShift"});
        integer(pin.integer("ElectricType"));
        if (placed) out_.boolean(pin.boolean("Hidden"));
        out_.boolean(pin.boolean("Locked"));
        out_.text(pin.text("ModelSig"));
        if (placed) out_.boolean(pin.boolean("NoConnect"));
        rounded_integer(pin.number("NameFontSize"));
        numbers(pin, {"NameFontWidth", "NameFontScale"});
        if (!placed && options_.diagnostics.report && optional_number(pin, "SignalDelay", 0.) != 0.)
            notices_.add("cached-pin-delay", "DCH omits the cached pin's signal delay.", pin,
                         "The source pin retains its delay.");
    }
}

void DchEncoder::symbol_drawings(const Record& part, bool placed) {
    const auto drawings = symbol_drawing_rows(part, placed);
    count(drawings.size());
    for (const auto& drawing : drawings) {
        const auto& row = drawing.source;
        if (const auto* caption = drawing.caption) {
            const auto& style = caption->style;
            const auto decorated = drawing.existing_decoration();
            out_.boolean(true);
            integer(quarter_turns(caption->angle, 2. * std::numbers::pi));
            integer(700);
            rounded_integer(style.font_size);
            color(decorated ? row.integer("FontColor") : style.font_color);
            integer(caption->kind);
            out_.text(style.font_name);
            out_.text(caption->text);
            out_.number(decorated ? row.number("PenWidth") : style.pen_width);
            const auto saved = row.valid() ? schematic_children(row, "Points_New", "pt") : std::vector<Record>{};
            count(std::max(saved.size(), std::size_t{1}));
            out_.number(caption->anchor.x);
            out_.number(caption->anchor.y);
            for (std::size_t i = 1; i < saved.size(); ++i) numbers(saved[i], {"X", "Y"});
            out_.boolean(decorated && row.boolean("Locked"));
            out_.boolean(style.vector);
            out_.number(style.font_width);
            out_.number(style.font_scale);
            continue;
        }
        out_.boolean(!drawing.hidden && row.boolean("Enabled"));
        integer(quarter_turns(row.number("TextAngle"), 2. * std::numbers::pi));
        const auto kind = drawing.hidden ? 0 : row.integer("Type");
        integer(placed && kind == 10 && row.boolean("MarkingGenerated") ? 700 : kind);
        rounded_integer(row.number("FontSize"));
        colors(row, {"FontColor"});
        integer(row.integer("FontType"));
        out_.text(row.text("FontName"));
        first_line(row);
        out_.number(row.number("PenWidth"));
        points(row, "Points_New");
        flags(row, {"Locked", "VectorFont"});
        numbers(row, {"FontWidth", "FontScale"});
    }
}

void DchEncoder::placed_footprint(const Record& part) {
    const auto pattern = records_.footprint(part);
    pattern_parameters(pattern);
    numbers(part, {"Origin_X", "Origin_Y"});
    out_.boolean(part.boolean("ShowOrigin"));
    user_fields(pattern);
    footprint_geometry(pattern);
    footprint_model(pattern);
}

void DchEncoder::pattern_parameters(const Record& pattern) {
    if (options_.diagnostics.report) {
        if (optional_boolean(pattern, "Sided", false))
            notices_.add("default-pad-side", "DCH omits the footprint default pad side.", pattern,
                         "Individual pad sides remain in the output.");
        for (const auto& [field, rule] : {std::pair{"RefDes", "footprint-reference-prefix"}, {"Datasheet", "footprint-datasheet"}})
            if (!text_or_empty(pattern, field).empty())
                notices_.add(rule, "DCH omits this footprint field.", pattern, "The value stays in the model.");
    }
    const auto connections = records_.children(pattern, "InternalConnections", "IntCon");
    count(connections.size());
    const auto pad_count = records_.children(pattern, "Pads", "Pad").size();
    for (const auto& connection : connections) {
        integer(ordinal_key(connection, "Pad1", "X", pad_count));
        integer(ordinal_key(connection, "Pad2", "Y", pad_count));
    }

    integer(pattern.integer("Type"));
    flags(pattern, {"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4"});
    integers(pattern, {"Number1", "Number2"});
    numbers(pattern, {"Spacing1", "Spacing2"});
    out_.boolean(pattern.boolean("VariableParameter5"));
    out_.number(pattern.number("Spacing3"));
    out_.boolean(pattern.boolean("LockProperties"));
    integers(pattern, {"PatternOrientation"});
    numbers(pattern, {"Width", "Height", "PadWidth", "PadHeight"});
    integer(pattern.integer("PadShape"));
    out_.boolean(pattern.boolean("SurfacePad"));
    numbers(pattern, {"PadHole", "PadHoleH"});
    integer(pattern.integer("PadHoleType"));
    out_.text(pattern.text("Name"));
    numbers(pattern, {"OriginX", "OriginY"});
}

void DchEncoder::footprint_geometry(const Record& pattern) {
    points(pattern, "PadPoints");
    footprint_pads(pattern);
    footprint_drawings(pattern);

    const auto holes = records_.children(pattern, "Holes", "Hole");
    count(holes.size());
    for (const auto& hole : holes) {
        out_.boolean(hole.boolean("Enabled"));
        numbers(hole, {"X", "Y", "Diam", "HoleDiam"});
        out_.boolean(hole.boolean("Locked"));
    }
    const auto dimensions = records_.children(pattern, "Dimensions", "Dimension");
    count(dimensions.size());
    for (const auto& dimension : dimensions) footprint_dimension(dimension, pattern);
}

void DchEncoder::footprint_model(const Record& pattern) {
    const auto model = pattern.child("Model3D");
    out_.text(model.text("Model3DFile"));
    for (const auto field : {"Offset", "Rotate", "Zoom"}) numbers(model.child(field), {"X", "Y", "Z"});
    flags(model, {"Mirror", "NoSearch"});
}

void DchEncoder::footprint_pads(const Record& pattern) {
    const auto pads = records_.children(pattern, "Pads", "Pad");
    count(pads.size());
    for (std::size_t index = 0; index != pads.size(); ++index) {
        const auto& pad = pads[index];
        const auto angle = pad.number("PadAngle");
        // This compatibility bit describes the positive upright
        // orientations. The complete angle belongs to the later block.
        out_.boolean(std::min(std::abs(angle - std::numbers::pi / 2.),
                              std::abs(angle - 3. * std::numbers::pi / 2.)) < .001);
        const auto position = static_cast<std::int64_t>(index);
        if (pad.follows_ordinal("Number_New")) {
            integer(position);
        } else {
            const auto literal = pad.integer("Number_New");
            if (literal == position) {
                integer(-1);
                notices_.add("pad-activity-marker", "Changed an inactive pad marker that matched its new position.",
                             pad, "The pad remains inactive when reloaded.", Severity::info);
            } else {
                integer(literal);
            }
        }
        numbers(pad, {"X", "Y"});
        texts(pad, {"StringNumber", "Name"});
        numbers(pad, {"PadWidth_New", "PadHeight_New", "PadHole", "PadHoleH"});
        integer(pad.integer("PadHoleType"));
        out_.boolean(pad.boolean("SurfacePad"));
        integer(pad.integer("PadShape_New"));
        out_.boolean(pad.boolean("Standard"));
        points(pad, "PadPoints_New");
        flags(pad, {"Locked", "Sided"});
        for (const auto field : {"DisableTopMask", "DisableBottomMask", "DisableTopPaste", "DisableBottomPaste"})
            out_.boolean(pad.integer(field) == 2);
        numbers(pad, {"CustomSwell_New", "CustomShrink_New"});
    }
}

double dch_footprint_compatibility_coordinate(double normalized) {
    return std::isfinite(normalized) ? std::clamp(normalized, -dch_compatibility_limit, dch_compatibility_limit) : normalized;
}

void DchEncoder::compatibility_point(geometry::Point point, const Record& drawing) {
    if (std::abs(point.x) > dch_compatibility_limit || std::abs(point.y) > dch_compatibility_limit)
        notices_.add("drawing-compatibility-range", "A redundant footprint point is limited to the DCH coordinate range.",
                     drawing, "The physical point remains in the drawing extension.", Severity::info);
    out_.number(dch_footprint_compatibility_coordinate(point.x));
    out_.number(dch_footprint_compatibility_coordinate(point.y));
}

void DchEncoder::footprint_drawings(const Record& pattern) {
    // Rebuild the compatibility view from the same four-place geometry as
    // the authoritative extension. This keeps re-saving from changing the
    // normalized coordinates after the reader decodes the physical points.
    const auto wire_number = [](double value) { return wire::number_ticks(value) / 10'000.; };
    const auto width = wire_number(pattern.number("Width")), height = wire_number(pattern.number("Height"));
    const auto drawings = records_.children(pattern, "Shapes", "Shape");
    count(drawings.size());
    for (std::size_t slot = 0; slot < drawings.size(); ++slot) {
        const auto& drawing = drawings[slot];
        const auto vertices = records_.children(drawing, "Points_New", "pt");
        if (!vertices.empty() && (width == 0. || height == 0.))
            throw std::invalid_argument("DCH footprint compatibility points require nonzero dimensions");
        const auto type = drawing.integer("Type");
        const auto kind = dch_inactive_drawing_boundary(type, slot, drawings.size()) ? 0 : type;
        const auto normalized = [&](const Record& point) {
            return geometry::Point{wire_number(point.number("X")) / width, wire_number(point.number("Y")) / height};
        };
        integer(kind);
        const auto corners = dch_used_footprint_corners(kind);
        for (std::size_t i = 0; i != dch_reserved_footprint_corners; ++i)
            compatibility_point(i < corners && i < vertices.size() ? normalized(vertices[i]) : geometry::Point{}, drawing);
        out_.boolean(drawing.boolean("Locked"));
        integer(drawing.integer("Layer"));
        first_line(drawing);
        out_.text(drawing.text("FontName"));
        out_.boolean(drawing.boolean("VectorFont"));
        rounded_integer(drawing.number("FontSize"));
        numbers(drawing, {"FontScale", "FontWidth"});
        rounded_integer(drawing.number("TextAngle") / (std::numbers::pi / 2.));
        integer(drawing.integer("TextShow"));
        out_.number(drawing.number("Width"));
        count(vertices.size());
        for (const auto& point : vertices) compatibility_point(normalized(point), drawing);
    }
}

void DchEncoder::footprint_dimension(const Record& dimension, const Record& pattern) {
    flags(dimension, {"Enabled", "Locked"});
    integer(dimension.integer("Type"));
    for (const std::string_view side : {"1", "2"}) {
        const auto mode = dimension.integer("Connected" + std::string(side));
        auto object = dimension.integer("Object" + std::string(side));
        auto sub = dimension.integer("SubObject" + std::string(side));
        const auto collection = mode == 1 ? "Shapes" : mode == 2 ? "Holes" : "Pads";
        const auto kind = mode == 1 ? "Shape" : mode == 2 ? "Hole" : "Pad";
        if (mode >= 0 && mode <= 3 && records_.changed(pattern, collection)) {
            auto target = dimension.target("Attachment" + std::string(side));
            if (!target) target = dimension.target("AttachmentContainer" + std::string(side));
            while (target && target->kind() != kind) target = target->parent();
            auto& position = mode == 3 ? object : sub;
            if (target) position = static_cast<std::int64_t>(records_.ordinal(*target));
            else if (position > 0 && static_cast<std::uint64_t>(position) + 1 < records_.children(pattern, collection, kind).size())
                throw ReferenceError("DCH cannot compact an unavailable dimension target at " + dimension.path());
        }
        integer(mode);
        integer(object);
        integer(sub);
        integer(dimension.integer("Point" + std::string(side)));
    }
    integer(dimension.integer("Layer"));
    numbers(dimension, {"X1", "Y1", "X2", "Y2", "XD", "YD", "ArrowSize"});
    integer(dimension.integer("Units"));
    out_.boolean(dimension.boolean("VectorFont"));
    out_.text(dimension.text("FontName"));
    rounded_integer(dimension.number("FontSize"));
    numbers(dimension, {"FontScale", "FontWidth"});
    out_.boolean(dimension.boolean("ShowUnits"));
    out_.number(dimension.number("Angle"));
    integers(dimension, {"ExternalRadius", "PointerMode"});
    out_.text(dimension.text("PointerText"));
}

static std::vector<std::uint8_t> encode_dch(
    const Document& document, DchOutputExtent extent, const schematic::DchOutputContext& context,
    std::ostream* stream = nullptr) {
    try {
        const auto selected = context.version.value_or(dch_default_output_version);
        if (!std::ranges::binary_search(dch_output_versions, selected))
            throw UnsupportedFileError("unsupported schematic binary output revision", "schematic", "dch", selected, "version");
        return DchEncoder(selected, context, stream).encode(document, extent);
    } catch (const std::exception& error) {
        const auto& diagnostics = context.diagnostics;
        if (diagnostics.report) diagnostics.report->notices.push_back({"export-failed", "dch", error.what(), {},
            "Output was not produced.", Severity::error, Operation::export_, diagnostics.file, diagnostics.label});
        throw;
    }
}

std::vector<std::uint8_t> write_dch_prefix(
    const Document& document, DchOutputExtent extent, std::optional<int> version, const Diagnostics& diagnostics) {
    return encode_dch(document, extent, {.version = version, .diagnostics = diagnostics});
}
} // namespace diptrace::detail

namespace diptrace::schematic {

std::span<const int> dch_write_versions() noexcept { return detail::dch_output_versions; }
int dch_default_write_version() noexcept { return detail::dch_default_output_version; }

std::vector<std::uint8_t> write_dch(const Document& document, const DchOutputContext& context) {
    return detail::encode_dch(document, detail::DchOutputExtent::complete, context);
}

void write_dch_to(std::ostream& stream, const Document& document, const DchOutputContext& context) {
    (void)detail::encode_dch(document, detail::DchOutputExtent::complete, context, &stream);
}

} // namespace diptrace::schematic
