// Generated from the shared public XML vocabulary declarations.
// Necessary format labels, not another model or application table.
constexpr std::string_view horz[] = {"Center", "Right", "Left"};
constexpr std::string_view vert[] = {"Center", "Bottom", "Top"};
constexpr std::string_view mask_states[] = {"Common", "Open", "Tented", "By Paste"};
constexpr std::string_view paste_states[] = {"Common", "Solder", "No Solder", "Segments"};
constexpr std::string_view pattern_types[] = {"Free", "Right Angle", "Left Angle", "T", "Circle", "Lines", "Square", "Matrix", "Rectangle", "Zig-Zag", "IPC-7351"};
constexpr std::string_view drawing_types[] = {"None", "Line", "Rectangle", "Obround", "FillRect", "FillObround", "Arc", "Text", "Polyline", "Polygon"};
constexpr std::string_view layers[] = {"Top Silk", "Top Assy", "Top Mask", "Top Paste", "Bottom Paste", "Bottom Mask", "Bottom Assy", "Bottom Silk", "Top", "Top Keepout", "Bottom Keepout", "Bottom", "Board Cutout", "Top Dimension", "Bottom Dimension", "Non-Signal", "Top Courtyard", "Bottom Courtyard", "Top Outline", "Bottom Outline", "Top Terminals", "Bottom Terminals"};
constexpr std::string_view text_show[] = {"Any Text", "Name", "RefDes", "Value", "Manufacturer", "Unique Name", "Datasheet"};
constexpr std::string_view pointer_modes[] = {"Coordinates", "Comment"};
constexpr std::pair<std::int64_t, std::string_view> pad_shapes[] = {
    {0, "Ellipse"},
    {1, "Obround"},
    {2, "Rectangle"},
    {3, "Polygon"},
    {4, "D-shape"},
    {20, "Fiducial"},
};
