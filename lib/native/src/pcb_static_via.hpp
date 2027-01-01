#pragma once

#include <diptrace/detail/library_import.hpp>

namespace diptrace::detail {

inline constexpr std::int64_t static_via_type = 16;
inline constexpr std::u16string_view default_pcb_via_style_name = u"Default";
void declare_static_via_component(RecordDefinition&);
void declare_static_via_pattern(RecordDefinition&);
void declare_static_via_pads(RecordDefinition&);
void declare_static_via_pad(RecordDefinition&);
void validate_static_via_component(const ValidationView&, const Record&);
void validate_static_via_pad(const ValidationView&, const Record&);

[[nodiscard]] bool static_via_model_has_settings(LibraryImport&, LibraryImport::Node model);
[[nodiscard]] bool static_via_uses_generated_pad_number(const Record& pad);
// Import into the existing pad and preserve its identity and assigned options.
bool normalize_static_via(LibraryImport&, LibraryImport::Node pattern, LibraryImport::Node pad,
    LibraryImport::Node style, std::span<const LibraryImport::Node> layers);
[[nodiscard]] std::optional<std::vector<Record>> static_via_exclusions(const Record& component);

} // namespace diptrace::detail
