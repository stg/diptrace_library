// Generated from the pattern revision declarations and explicit feature mappings.
// Do not edit by hand; codec selection and capability queries share this table.
constexpr LibraryRevision library_revisions[] = {
    {17, false, false, false, false, false, false, false, false},
    {18, true, false, false, false, false, false, false, false},
    {19, true, false, false, false, false, false, false, false},
    {20, true, true, false, false, false, false, false, false},
    {21, true, true, true, false, false, false, false, false},
    {22, true, true, true, true, false, false, false, false},
    {23, true, true, true, true, true, false, false, false},
    {24, true, true, true, true, true, true, false, false},
    {25, true, true, true, true, true, true, true, false},
    {26, true, true, true, true, true, true, true, true},
};
constexpr int library_default_version = 26;
constexpr int library_input_versions[] = {17, 18, 19, 20, 21, 22, 23, 24, 25, 26};
constexpr int library_output_versions[] = {24, 25, 26};

constexpr int library_asc_input_versions[] = {24};
constexpr int library_asc_output_versions[] = {24};
constexpr std::string_view library_application_versions[] = {"4.3.0.5", "4.9.5.0", "5.2.0.1", "5.3.5.1"};
constexpr LibraryApplication library_applications[] = {
    {"4.3.0.5", false, false, false},
    {"4.9.5.0", false, true, false},
    {"5.2.0.1", false, true, false},
    {"5.3.5.1", true, true, true},
};

constexpr std::array<int, 2> library_xml_input_families[] = {{4, 3}, {4, 9}, {5, 2}, {5, 3}};
constexpr std::array<int, 4> library_xml_default_input = {4, 3, 0, 5};
constexpr std::array<int, 4> library_xml_physical_width_since = {5, 3, 5, 0};
