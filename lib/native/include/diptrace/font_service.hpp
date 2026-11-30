#pragma once

#include <diptrace/text.hpp>

#include <cstddef>
#include <filesystem>
#include <vector>

namespace diptrace::text {

struct FontFile {
    std::u16string family;
    std::filesystem::path path;
    unsigned face_index = 0;
};
enum class FontHinting { none, normal, monochrome, light };
struct FontServiceOptions {
    unsigned dpi = 96;
    FontHinting hinting = FontHinting::none;
    std::size_t cached_faces = 8;
    std::size_t cached_font_bytes = 32 * 1024 * 1024;
};
struct FontCacheUsage { std::size_t faces, font_bytes; };

// Optional diptrace::fonts target: FreeType metrics and HarfBuzz shaping with
// explicit font files/DPI. Family aliases are exact caller-supplied names.
// Unknown families fail; absent glyphs use the selected font's replacement.
// No operating-system renderer, font discovery or desktop settings are used.
// Calls on one service are thread-safe. The LRU holds bounded font-file bytes
// and faces, never a cache of every measured string. Oversized fonts are used
// transiently. The byte count excludes dependency-internal face/glyph storage.
class FontService final : public SystemFontMetrics {
public:
    explicit FontService(std::vector<FontFile> files, FontServiceOptions options = {});
    ~FontService() override;
    FontService(const FontService&) = delete;
    FontService& operator=(const FontService&) = delete;
    [[nodiscard]] Metrics measure(std::u16string_view value, std::u16string_view family, double point_size) const override;
    [[nodiscard]] FontCacheUsage cache_usage() const;
    void clear_cache();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace diptrace::text
