#pragma once

#include "xml_symbol_fields.hpp"

namespace diptrace::detail::xml_symbol {

extern const XMLVocabulary vocabulary;

enum class Element {
    root, components, component, part, folders, folder, scalar, origin, spice, details, model_line,
    category, classifications, classification, type_name, subtype_name, suppliers, users, user,
    groups, group, pins, pin, pin_font, drawings, drawing, points, point, lines, line, attachment,
    connections, connection, library_path
};

struct Frame {
    Element element;
    std::string tag, text;
    XMLFields fields;
    xml::Position at;
    Frame(Element kind, std::string_view name, std::span<const xml::Attribute> attrs, xml::Position position)
        : element(kind), tag(name), fields(attrs, vocabulary, name, position), at(position) {}
};

struct Child {
    Element parent;
    std::string_view name;
    Element element;
    bool repeated = false;
};

inline Element symbol_child(Frame& parent, std::string_view name, xml::Position at, bool allow_library_path = false) {
    using enum Element;
    if (allow_library_path && parent.element == part && name == "LibPath") {
        parent.fields.claim(name, at);
        return library_path;
    }
    static constexpr Child children[]{
        {part, "Origin", origin}, {part, "SpiceModel", spice}, {part, "Category", category},
        {part, "Suppliers", suppliers}, {part, "AddFields", users}, {part, "Groups", groups},
        {part, "Pins", pins}, {part, "Shapes", drawings}, {part, "Pattern", attachment},
        {part, "InternalConnections", connections}, {spice, "Details", details}, {details, "Item", model_line, true},
        {category, "CategoryTypes", classifications}, {classifications, "CategoryType", classification, true},
        {classification, "Type", type_name}, {classification, "SubType", subtype_name},
        {users, "AddField", user, true}, {groups, "Item", group, true}, {groups, "Group", group, true},
        {pins, "Pin", pin, true}, {pin, "NameFont", pin_font}, {drawings, "Shape", drawing, true},
        {drawing, "Points", points}, {drawing, "Lines", lines}, {drawing, "TextLines", lines},
        {points, "Item", point, true}, {points, "Point", point, true}, {lines, "Item", line, true},
        {lines, "TextLine", line, true}, {connections, "IntCon", connection, true},
    };
    for (const auto& child : children) if (child.parent == parent.element && child.name == name) {
        if (!child.repeated) parent.fields.claim(child.element == lines ? "Lines" : name, at);
        return child.element;
    }
    switch (parent.element) {
    case part: case spice: case category: case pin: case drawing: case origin: case suppliers: case user:
    case group: case pin_font: case point: case attachment: case connection: case type_name: case subtype_name: case library_path:
        return scalar;
    default: throw xml::Error(at, "unexpected symbol XML element: " + std::string(name));
    }
}

inline void collect_text(Frame& frame, std::string_view value, xml::Position at) {
    using enum Element;
    switch (frame.element) {
    case scalar: case folder: case line: case model_line: case type_name: case subtype_name:
        frame.text.append(value);
        break;
    default:
        if (value.find_first_not_of(" \r\n\t") != value.npos)
            throw xml::Error(at, "unexpected XML text in " + frame.tag);
    }
}

} // namespace diptrace::detail::xml_symbol
