#include "pcb_xml_encoder.hpp"
#include "pcb_xml_input.hpp"
#include "pcb_import_pour_regions.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <memory>
#include <unordered_set>

namespace diptrace::detail {
namespace {

constexpr std::string_view base64_alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
constexpr std::string_view whitespace = " \r\n\t";

std::string decode_base64(std::string_view text, xml::Position position) {
    std::string bytes;
    bytes.reserve(text.size() / 4 * 3);
    std::array<std::size_t, 4> group{};
    std::size_t count = 0;
    bool ended = false;
    const auto invalid = [&] { return xml::Error(position, "invalid base64 in PCB copper-pour fill"); };
    for (const auto letter : text) {
        if (whitespace.find(letter) != whitespace.npos) continue;
        const auto value = letter == '=' ? 64 : base64_alphabet.find(letter);
        if (value == base64_alphabet.npos || ended) throw invalid();
        group[count++] = value;
        if (count != group.size()) continue;
        const auto [a, b, c, d] = group;
        if (a == 64 || b == 64 || (c == 64 && (d != 64 || (b & 15))) ||
                (c != 64 && d == 64 && (c & 3))) throw invalid();
        bytes.push_back(static_cast<char>((a << 2) | (b >> 4)));
        if (c != 64) bytes.push_back(static_cast<char>((b << 4) | (c >> 2)));
        if (d != 64) bytes.push_back(static_cast<char>((c << 6) | d));
        ended = d == 64;
        count = 0;
    }
    if (count) throw invalid();
    return bytes;
}

std::string encode_base64(std::string_view bytes) {
    std::string text;
    for (std::size_t i = 0; i < bytes.size();) {
        const auto a = static_cast<unsigned char>(bytes[i++]);
        const bool second = i < bytes.size();
        const auto b = second ? static_cast<unsigned char>(bytes[i++]) : 0;
        const bool third = i < bytes.size();
        const auto c = third ? static_cast<unsigned char>(bytes[i++]) : 0;
        text.push_back(base64_alphabet[a >> 2]);
        text.push_back(base64_alphabet[(a & 3) * 16 + (b >> 4)]);
        text.push_back(second ? base64_alphabet[(b & 15) * 4 + (c >> 6)] : '=');
        text.push_back(third ? base64_alphabet[c & 63] : '=');
    }
    return text;
}

// Tokenize bounded chunks of the decoded stream. A declared item count never
// preallocates model rows and a large fill does not need a second text copy.
class FillTokens {
public:
    FillTokens(std::string_view encoded, xml::Position position)
        : bytes_(decode_base64(encoded, position)), position_(position) {
        if (inflateInit2(&stream_, -MAX_WBITS) != Z_OK) fail("could not initialize decompression");
        cleanup_.reset(&stream_);
    }

    [[noreturn]] void fail(std::string_view message) const {
        throw xml::Error(position_, "PCB copper-pour fill: " + std::string(message));
    }

    std::string_view next() {
        std::size_t length = 0;
        while (true) {
            if (pending_.empty()) refill();
            if (pending_.empty()) break;
            if (!length) pending_.remove_prefix(std::min(pending_.find_first_not_of(whitespace), pending_.size()));
            if (pending_.empty()) continue;
            const auto space = pending_.find_first_of(whitespace);
            const auto amount = std::min(space, pending_.size());
            if (amount > token_.size() - length) fail("oversized token");
            std::copy_n(pending_.data(), amount, token_.data() + length);
            length += amount;
            pending_.remove_prefix(amount);
            if (space != pending_.npos) break;
        }
        return {token_.data(), length};
    }

    template<class Number>
    Number number() {
        auto token = next();
        if (token.starts_with('+')) token.remove_prefix(1);
        Number value{};
        const auto last = token.data() + token.size();
        const auto parsed = std::from_chars(token.data(), last, value);
        if (parsed.ec != std::errc{} || parsed.ptr != last) fail("invalid or missing number");
        if constexpr (std::floating_point<Number>) if (!std::isfinite(value)) fail("nonfinite coordinate");
        return value;
    }

private:
    void refill() {
        while (pending_.empty() && !ended_) {
            if (!stream_.avail_in && input_ < bytes_.size()) {
                const auto chunk = std::min(output_.size(), bytes_.size() - input_);
                stream_.next_in = reinterpret_cast<Bytef*>(bytes_.data() + input_);
                stream_.avail_in = static_cast<uInt>(chunk);
                input_ += chunk;
            }
            stream_.next_out = reinterpret_cast<Bytef*>(output_.data());
            stream_.avail_out = static_cast<uInt>(output_.size());
            const auto result = inflate(&stream_, Z_NO_FLUSH);
            if (result != Z_OK && result != Z_STREAM_END) fail("invalid or truncated DEFLATE stream");
            if (result == Z_STREAM_END) {
                ended_ = true;
                if (stream_.avail_in || input_ != bytes_.size()) fail("trailing compressed data");
            }
            pending_ = {output_.data(), output_.size() - stream_.avail_out};
        }
    }

    std::string bytes_;
    xml::Position position_;
    z_stream stream_{};
    std::unique_ptr<z_stream, decltype(&inflateEnd)> cleanup_{nullptr, inflateEnd};
    std::array<char, 32768> output_;
    std::array<char, 384> token_; // Also fits fixed notation for large binary64 coordinates.
    std::string_view pending_{};
    std::size_t input_ = 0;
    bool ended_ = false;
};

using Node = LibraryImport::Node;

class PourFillInput {
public:
    PourFillInput(LibraryImport& rows, FillTokens& input, LengthScale units, Node pour, bool regions_done)
        : rows_(rows), input_(input), units_(units), fill_(rows.append("PcbPourFill", pour, "Fill")), classified_(regions_done) {}

    void segments(bool spokes) {
        const auto name = spokes ? "SpokeLine" : "Lines";
        if (rows_.child(fill_, name)) input_.fail("duplicate segment collection");
        const auto collection = rows_.append(spokes ? "PcbSpokeLines" : "PcbFillLines", fill_, name);
        for (auto count = input_.number<std::size_t>(); count; --count) {
            const auto first = point(), last = point();
            const auto width = spokes ? units_.to_shared(input_.number<double>()) : 0.;
            const auto region = input_.number<std::int64_t>();
            const std::array<NamedValue, 5> fields{{{"X1", first.x}, {"Y1", first.y}, {"X2", last.x}, {"Y2", last.y}, {"Width", width}}};
            const auto member = rows_.append(spokes ? "PcbSpokeLine" : "PcbFillLine", collection, "Line",
                std::span{fields}.first(spokes ? 5 : 4));
            add_region(member, region);
        }
    }

    void polygon() {
        const auto region = input_.number<std::int64_t>();
        const auto count = input_.number<std::size_t>();
        if (!polygons_) polygons_ = rows_.append("PcbFillPolygons", fill_, "Polygons");
        const auto member = rows_.append("PcbFillPolygon", *polygons_, "Poly");
        const auto vertices = rows_.append("Points", member, "Points");
        for (std::size_t i = 0; i < count; ++i) {
            const auto vertex = point();
            (void)rows_.append("Point", vertices, "pt", {{"X", vertex.x}, {"Y", vertex.y}});
        }
        add_region(member, region);
    }

    void finish() {
        if (classified_) bind_pcb_pour_regions(rows_, fill_, regions_);
    }

private:
    geometry::Point point() { return units_.from_xml({input_.number<double>(), input_.number<double>()}); }

    void add_region(Node member, std::int64_t label) {
        if (classified_ && label >= 0) regions_.emplace_back(member, label);
    }

    LibraryImport& rows_;
    FillTokens& input_;
    LengthScale units_;
    Node fill_;
    bool classified_;
    std::optional<Node> polygons_;
    PcbPourRegionSelections regions_;
};

class FillPayloadOutput {
public:
    FillPayloadOutput() {
        if (deflateInit2(&stream_, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
            throw std::runtime_error("could not initialize PCB copper-pour compression");
        cleanup_.reset(&stream_);
        pending_.reserve(output_.size());
    }

    void put(char token) { pending_.push_back(token); }

    template<class Number>
    void number(Number value) {
        put(' ');
        std::array<char, 384> buffer;
        const auto converted = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
        if (converted.ec != std::errc{}) throw std::invalid_argument("invalid PCB copper-pour fill value");
        pending_.append(buffer.data(), converted.ptr);
        if (pending_.size() >= output_.size()) flush(Z_NO_FLUSH);
    }

    std::string finish() {
        flush(Z_FINISH);
        return encode_base64(bytes_);
    }

private:
    void flush(int mode) {
        stream_.next_in = reinterpret_cast<Bytef*>(pending_.data());
        stream_.avail_in = static_cast<uInt>(pending_.size());
        while (true) {
            stream_.next_out = reinterpret_cast<Bytef*>(output_.data());
            stream_.avail_out = static_cast<uInt>(output_.size());
            const auto result = deflate(&stream_, mode);
            if (result != Z_OK && result != Z_STREAM_END) throw std::runtime_error("could not compress PCB copper-pour fill");
            bytes_.append(output_.data(), output_.size() - stream_.avail_out);
            if (result == Z_STREAM_END || (mode != Z_FINISH && !stream_.avail_in)) break;
        }
        pending_.clear();
    }

    z_stream stream_{};
    std::unique_ptr<z_stream, decltype(&deflateEnd)> cleanup_{nullptr, deflateEnd};
    std::array<char, 32768> output_;
    std::string pending_, bytes_;
};

std::int64_t region_number(const Record& member) {
    const auto target = member.target("Region");
    return target ? target->integer("Number") : -1;
}

void write_segments(FillPayloadOutput& payload, std::span<const Record> members, LengthScale units, bool spokes) {
    if (members.empty()) return;
    payload.put(spokes ? 'S' : 'L');
    payload.number(members.size());
    for (const auto& member : members) {
        const auto first = units.xml_point({member.number("X1"), member.number("Y1")});
        const auto last = units.xml_point({member.number("X2"), member.number("Y2")});
        payload.number(first.x);
        payload.number(first.y);
        payload.number(last.x);
        payload.number(last.y);
        if (spokes) payload.number(units.from_shared(member.number("Width")));
        payload.number(region_number(member));
    }
    payload.put('\n');
}

} // namespace

void PcbXmlInput::finish_pour_fills() {
    if (!encoded_pour_fills_) return;
    const auto& [encoded, position] = *encoded_pour_fills_;
    if (encoded.find_first_not_of(whitespace) == encoded.npos) return;
    std::unordered_map<std::int64_t, const PourInput*> pours;
    for (const auto& pour : pours_) pours.emplace(pour.key, &pour);
    FillTokens input(encoded, position);
    std::optional<PourFillInput> current;
    std::unordered_set<std::int64_t> seen;
    for (auto tag = input.next(); !tag.empty(); tag = input.next()) {
        if (tag == "F") {
            if (current) current->finish();
            const auto key = input.number<std::int64_t>();
            const auto found = pours.find(key);
            if (found == pours.end() || !seen.insert(key).second) input.fail("unknown or duplicate pour key");
            current.emplace(rows_, input, units_, found->second->node, found->second->regions_done);
        } else {
            if (!current) input.fail("missing pour header");
            if (tag == "L") current->segments(false);
            else if (tag == "S") current->segments(true);
            else if (tag == "P") current->polygon();
            else input.fail("unknown record kind");
        }
    }
    if (current) current->finish();
    encoded_pour_fills_.reset();
}

void PcbXmlEncoder::write_pour_fills(std::span<const Record> pours) {
    FillPayloadOutput payload;
    for (const auto& pour : pours) {
        const auto fill = pour.child("Fill");
        const auto lines = pcb_children(fill, "Lines", "Line");
        const auto spokes = pcb_children(fill, "SpokeLine", "Line");
        const auto polygons = pcb_children(fill, "Polygons", "Poly");
        payload.put('F');
        payload.number(pour.ordinal());
        payload.put('\n');
        write_segments(payload, lines, units_, false);
        write_segments(payload, spokes, units_, true);
        for (const auto& polygon : polygons) {
            const auto points = pcb_children(polygon, "Points", "pt");
            payload.put('P');
            payload.number(region_number(polygon));
            payload.number(points.size());
            for (const auto& point : points) {
                const auto xy = units_.xml_point({point.number("X"), point.number("Y")});
                payload.number(xy.x);
                payload.number(xy.y);
            }
            payload.put('\n');
        }
    }
    out_.begin("CopperPourFillsZ");
    out_.text(payload.finish());
    out_.end();
}

} // namespace diptrace::detail
