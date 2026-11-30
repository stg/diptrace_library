#include <diptrace/font_service.hpp>
#include <diptrace/unicode.hpp>

#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb-ft.h>

#include <cmath>
#include <fstream>
#include <limits>
#include <list>
#include <mutex>
#include <stdexcept>
#include <unordered_map>

namespace diptrace::text {
namespace {
static_assert(HB_VERSION_ATLEAST(4, 0, 0), "HarfBuzz 4 or newer is required");
void succeeded(FT_Error error, const char* operation) {
    if (error) throw std::runtime_error(std::string(operation) + " (FreeType error " + std::to_string(error) + ")");
}
FT_Int32 load_flags(FontHinting hinting) {
    switch (hinting) {
    case FontHinting::none: return FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP;
    case FontHinting::normal: return FT_LOAD_DEFAULT;
    case FontHinting::monochrome: return FT_LOAD_TARGET_MONO;
    case FontHinting::light: return FT_LOAD_TARGET_LIGHT;
    }
    throw std::invalid_argument("unknown font hinting mode");
}
struct Face {
    std::size_t index;
    std::vector<unsigned char> bytes;
    FT_Face face = nullptr;
    hb_font_t* font = nullptr;
    FT_F26Dot6 size = 0;
    explicit Face(std::size_t file_index) : index(file_index) {}
    ~Face() { if (font) hb_font_destroy(font); if (face) FT_Done_Face(face); }
    Face(const Face&) = delete;
    Face& operator=(const Face&) = delete;
};
using Buffer = std::unique_ptr<hb_buffer_t, decltype(&hb_buffer_destroy)>;
struct FamilyHash {
    using is_transparent = void;
    std::size_t operator()(std::u16string_view value) const noexcept { return std::hash<std::u16string_view>{}(value); }
};

void add_text(hb_buffer_t* buffer, std::u16string_view value) {
    if (value.size() > std::numeric_limits<unsigned>::max()) throw std::length_error("text exceeds shaping cluster range");
    hb_buffer_set_content_type(buffer, HB_BUFFER_CONTENT_TYPE_UNICODE);
    for (std::size_t i = 0; i < value.size(); ++i) {
        const auto cluster = static_cast<unsigned>(i);
        auto code = static_cast<std::uint32_t>(value[i]);
        if (code >= 0xd800 && code <= 0xdbff && i + 1 < value.size() && value[i + 1] >= 0xdc00 && value[i + 1] <= 0xdfff)
            code = 0x10000 + ((code - 0xd800) << 10) + (static_cast<std::uint32_t>(value[++i]) - 0xdc00);
        else if (code >= 0xd800 && code <= 0xdfff) code = 0xfffd;
        hb_buffer_add(buffer, code, cluster);
    }
    if (!hb_buffer_allocation_successful(buffer)) throw std::bad_alloc();
    hb_buffer_set_language(buffer, hb_language_from_string("und", -1));
    hb_buffer_guess_segment_properties(buffer);
}
}

struct FontService::Impl {
    std::vector<FontFile> files;
    FontServiceOptions options;
    std::unordered_map<std::u16string, std::size_t, FamilyHash, std::equal_to<>> names;
    FT_Library library = nullptr;
    mutable std::mutex mutex;
    std::list<std::unique_ptr<Face>> cache;
    std::size_t cached_bytes = 0;

    Impl(std::vector<FontFile> input, FontServiceOptions settings) : files(std::move(input)), options(settings) {
        if (!options.dpi) throw std::invalid_argument("font DPI must be positive");
        (void)load_flags(options.hinting);
        for (std::size_t i = 0; i < files.size(); ++i) {
            if (files[i].path.empty() || files[i].face_index > static_cast<unsigned>(std::numeric_limits<std::int32_t>::max()))
                throw std::invalid_argument("font file path or face index is invalid");
            if (!names.emplace(files[i].family, i).second) throw std::invalid_argument("font family aliases must be unique");
        }
        succeeded(FT_Init_FreeType(&library), "cannot initialize font measurement");
    }
    ~Impl() { cache.clear(); FT_Done_FreeType(library); }
    std::unique_ptr<Face> open(std::size_t index) {
        auto entry = std::make_unique<Face>(index);
        // Standard filesystem streams handle native Unicode paths. Passing a
        // narrow path to the font engine would make encoding platform-specific.
        std::ifstream input(files[index].path, std::ios::binary | std::ios::ate);
        if (!input) throw std::runtime_error("cannot open configured font file");
        const auto length = input.tellg();
        if (length <= 0 || length > std::numeric_limits<std::int32_t>::max())
            throw std::runtime_error("configured font file exceeds the portable font-size range");
        entry->bytes.resize(static_cast<std::size_t>(length));
        input.seekg(0);
        if (!input.read(reinterpret_cast<char*>(entry->bytes.data()), static_cast<std::streamsize>(length)))
            throw std::runtime_error("cannot read configured font file");
        succeeded(FT_New_Memory_Face(library, entry->bytes.data(), static_cast<FT_Long>(entry->bytes.size()),
                                    static_cast<FT_Long>(files[index].face_index), &entry->face), "cannot load configured font face");
        succeeded(FT_Select_Charmap(entry->face, FT_ENCODING_UNICODE), "configured font has no Unicode character map");
        return entry;
    }
    void set_size(Face& entry, FT_F26Dot6 size) {
        if (entry.size == size) return;
        succeeded(FT_Set_Char_Size(entry.face, 0, size, options.dpi, options.dpi), "cannot set font size");
        if (!entry.font) {
            entry.font = hb_ft_font_create_referenced(entry.face);
            if (entry.font == hb_font_get_empty()) { entry.font = nullptr; throw std::bad_alloc(); }
            hb_ft_font_set_load_flags(entry.font, load_flags(options.hinting));
        } else hb_ft_font_changed(entry.font);
        entry.size = size;
    }
    Metrics measure(std::u16string_view value, std::u16string_view family, double point_size) {
        if (!std::isfinite(point_size) || point_size <= 0 || point_size * 64 > std::numeric_limits<std::int32_t>::max())
            throw std::invalid_argument("font point size must fit positive portable 26.6 units");
        const auto size = static_cast<FT_F26Dot6>(std::round(point_size * 64));
        if (size <= 0) throw std::invalid_argument("font point size is below 26.6 resolution");
        const auto found = names.find(family);
        if (found == names.end()) {
            if (family.empty()) throw std::runtime_error("no default font file configured");
            throw std::runtime_error("no font file configured for " + unicode::to_utf8(family));
        }
        auto cached = cache.begin();
        while (cached != cache.end() && (*cached)->index != found->second) ++cached;
        std::unique_ptr<Face> transient;
        Face* entry;
        if (cached != cache.end()) {
            entry = cached->get(); cache.splice(cache.end(), cache, cached);
        } else {
            transient = open(found->second); entry = transient.get();
            if (options.cached_faces && entry->bytes.size() <= options.cached_font_bytes) {
                while (!cache.empty() && (cache.size() >= options.cached_faces || cached_bytes > options.cached_font_bytes - entry->bytes.size())) {
                    cached_bytes -= cache.front()->bytes.size(); cache.pop_front();
                }
                cache.push_back(std::move(transient)); cached_bytes += entry->bytes.size();
            }
        }
        set_size(*entry, size);
        if (value.empty()) return {0, 0};
        Buffer buffer(hb_buffer_create(), hb_buffer_destroy);
        if (!hb_buffer_allocation_successful(buffer.get())) throw std::bad_alloc();
        add_text(buffer.get(), value);
        const char* shapers[]{"ot", "fallback", nullptr};
        if (!hb_shape_full(entry->font, buffer.get(), nullptr, 0, shapers))
            throw std::runtime_error("configured font cannot be shaped");
        if (!hb_buffer_allocation_successful(buffer.get())) throw std::bad_alloc();
        unsigned count = 0;
        const auto positions = hb_buffer_get_glyph_positions(buffer.get(), &count);
        double width = 0;
        for (unsigned i = 0; i < count; ++i) width += static_cast<double>(positions[i].x_advance) / 64;
        const auto height = static_cast<double>(entry->face->size->metrics.height) / 64;
        if (!std::isfinite(width) || !std::isfinite(height) || height < 0) throw std::overflow_error("font measurement exceeds finite dimensions");
        return {std::abs(width), height};
    }
};
FontService::FontService(std::vector<FontFile> files, FontServiceOptions options)
    : impl_(std::make_unique<Impl>(std::move(files), options)) {}
FontService::~FontService() = default;
Metrics FontService::measure(std::u16string_view value, std::u16string_view family, double point_size) const {
    const std::lock_guard lock(impl_->mutex);
    return impl_->measure(value, family, point_size);
}
FontCacheUsage FontService::cache_usage() const {
    const std::lock_guard lock(impl_->mutex);
    return {impl_->cache.size(), impl_->cached_bytes};
}
void FontService::clear_cache() {
    const std::lock_guard lock(impl_->mutex);
    impl_->cache.clear(); impl_->cached_bytes = 0;
}
} // namespace diptrace::text
