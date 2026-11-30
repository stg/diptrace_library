#pragma once

#include <diptrace/detail/library_import.hpp>
#include <diptrace/wire.hpp>

#include <array>
#include <functional>

namespace diptrace::detail {

std::vector<geometry::Point> read_binary_pad_geometry(wire::Reader& input, LibraryImport& rows,
    std::optional<LibraryImport::Node> pad, std::string_view type, bool keep_empty_points, bool capture);
void read_binary_pad_terminals(wire::Reader& input, LibraryImport& rows, std::optional<LibraryImport::Node> owner,
    double (*angle)(double) = nullptr);
void read_binary_paste_segments(wire::Reader& input, LibraryImport& rows, std::optional<LibraryImport::Node> owner);
std::pair<std::int64_t, std::vector<geometry::Point>> expand_normalized_footprint_drawing(std::int64_t kind,
    const std::array<geometry::Point, 3>& controls, std::vector<geometry::Point> outline,
    geometry::Point size, std::int64_t orientation);

struct BinaryFootprintFeatures {
    bool unicode_text;
    bool physical_geometry;
    bool pad_mask_states;
    bool keep_pins;
    bool variable_filename;
    bool drawing_pad_links;
    bool extended_fonts;
    bool legacy_angle_before_slot = false;
};

// Shared binary footprint sections. The family caller supplies wire order for
// its parameter and metadata records, revision policy, and final link rules.
class BinaryFootprintInput : protected LibraryImport, protected LocalFootprint {
protected:
    using AnsiDecoder = std::function<std::u16string(std::span<const std::uint8_t>)>;
    BinaryFootprintInput(std::shared_ptr<const Schema> schema, Prototype prototype,
        std::span<const std::uint8_t> bytes, BinaryFootprintFeatures features, const AnsiDecoder& ansi_decoder);

    wire::Reader input;
    const BinaryFootprintFeatures features;
    geometry::Point source_size{};

    std::u16string text(unsigned ansi_length_bytes = 1);
    void numbers(std::string_view type, std::optional<Node> node, std::initializer_list<std::string_view> names);
    void integers(std::string_view type, std::optional<Node> node, std::initializer_list<std::string_view> names);
    void flags(std::string_view type, std::optional<Node> node, std::initializer_list<std::string_view> names);
    void texts(std::string_view type, std::optional<Node> node, std::initializer_list<std::string_view> names);
    std::vector<geometry::Point> points(std::optional<Node> owner, std::string_view kind, bool capture = false);
    void terminals(std::optional<Node> owner);
    void segments(std::optional<Node> owner);
    bool read_pads(std::optional<Node> pattern);
    bool read_footprint_graphics(std::optional<Node> pattern);
    bool read_library_model(std::optional<Node> pattern);
    bool refresh_pad_membership(Node pattern);

private:
    const AnsiDecoder& ansi_decoder_;
    bool read_dimensions(std::optional<Node> pattern);
};

} // namespace diptrace::detail
