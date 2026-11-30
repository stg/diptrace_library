#pragma once

#include <diptrace/conversion.hpp>

#include <cstdint>
#include <span>
#include <string_view>

namespace diptrace {

enum class Family { schematic, pcb, component, pattern };
enum class Format { dch, dip, eli, lib, asc, dchxml, dipxml, elixml, libxml };

struct FileIdentity {
    std::optional<Family> family;
    std::optional<Format> format;
    std::optional<FormatVersion> version;
};

[[nodiscard]] std::string_view family_name(Family family);
[[nodiscard]] std::string_view format_name(Format format);
// ASC carries the family in its Source record. Other formats imply a family.
[[nodiscard]] std::optional<Family> format_family(Format format);

// Identify an envelope from its signature or declaration. The result is
// independent of file names and does not validate or load the document body.
[[nodiscard]] FileIdentity identify(std::span<const std::uint8_t> input);
[[nodiscard]] FileIdentity identify(std::string_view input);

} // namespace diptrace
