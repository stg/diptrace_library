#include <diptrace/io.hpp>

#include <diptrace/detail/asc_header.hpp>
#include <diptrace/detail/design_refdes.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/detail/staged_save.hpp>
#include <diptrace/detail/xml_source.hpp>

#include <algorithm>
#include <array>
#include <cerrno>
#include <fstream>
#include <limits>
#include <random>
#include <streambuf>
#include <type_traits>

namespace diptrace {
namespace {

std::optional<std::string> name(std::optional<Family> family) {
    if (family) return std::string(family_name(*family));
    return {};
}

std::optional<std::string> name(std::optional<Format> format) {
    if (format) return std::string(format_name(*format));
    return {};
}

UnsupportedFileError unsupported(std::string message, std::optional<Family> family, std::optional<Format> format,
        std::optional<FormatVersion> version, std::string reason) {
    return {std::move(message), name(family), name(format), std::move(version), std::move(reason)};
}

std::string version_text(const FormatVersion& version) {
    if (const auto* number = std::get_if<int>(&version)) return std::to_string(*number);
    return std::get<std::string>(version);
}

std::span<const std::array<int, 2>> xml_versions(Format format) {
    switch (format) {
    case Format::dchxml: return schematic::xml_read_families();
    case Format::dipxml: return pcb::xml_read_families();
    case Format::elixml: return component::xml_read_families();
    case Format::libxml: return pattern::xml_read_families();
    default: return {};
    }
}

FormatCapabilities numeric(Family family, Format format, std::span<const int> input, std::span<const int> output, int fallback,
        std::span<const std::string_view> applications = {}) {
    return {family, format, {input.begin(), input.end()}, {output.begin(), output.end()}, fallback, {},
        {applications.begin(), applications.end()}};
}

std::vector<FormatVersion> xml_inputs(Format format) {
    std::vector<FormatVersion> versions;
    for (const auto& [major, minor] : xml_versions(format))
        versions.emplace_back(std::to_string(major) + "." + std::to_string(minor));
    return versions;
}

FormatCapabilities markup(Family family, Format format, std::span<const int> versions, int fallback,
        std::string_view (*declaration)(int)) {
    FormatCapabilities result{family, format, xml_inputs(format), {versions.begin(), versions.end()}, fallback, {}, {}};
    for (const auto version : versions)
        result.write_declarations.emplace_back(version, std::string(declaration(version)));
    return result;
}

FormatCapabilities markup(Family family, Format format, std::span<const std::string_view> versions) {
    FormatCapabilities result{family, format, xml_inputs(format), {}, std::string(versions.back()), {}, {}};
    for (const auto version : versions) result.write_versions.emplace_back(std::string(version));
    return result;
}

template<class Context>
Diagnostics diagnostics_for(const Context& context) {
    auto result = std::visit([](const auto& options) -> Diagnostics {
        if constexpr (std::is_same_v<std::decay_t<decltype(options)>, std::monostate>) return {};
        else return options.diagnostics;
    }, context.options);
    if (context.diagnostics.report) result.report = context.diagnostics.report;
    if (context.diagnostics.file) result.file = context.diagnostics.file;
    if (context.diagnostics.label) result.label = context.diagnostics.label;
    return result;
}

std::string file_label(const std::filesystem::path& path) {
    const auto encoded = path.u8string();
    return {encoded.begin(), encoded.end()};
}

template<class Adapter, class Context>
Adapter adapter_options(const Context& context, const Diagnostics& diagnostics) {
    Adapter result{};
    if (const auto* specific = std::get_if<Adapter>(&context.options)) result = *specific;
    else if (!std::holds_alternative<std::monostate>(context.options))
        throw std::invalid_argument("conversion options do not match the selected document adapter");
    result.diagnostics = diagnostics;
    if constexpr (requires { result.text_layout; }) {
        if (context.text_layout) result.text_layout = context.text_layout;
    }
    return result;
}

template<class OperationFunction>
auto report_errors(const Diagnostics& diagnostics, Operation operation, const std::optional<Format>& format, OperationFunction convert) {
    auto* report = diagnostics.report;
    const auto first = report ? report->notices.size() : 0;
    try {
        return convert();
    } catch (const std::exception& error) {
        if (report && std::none_of(report->notices.begin() + static_cast<std::ptrdiff_t>(std::min(first, report->notices.size())),
                report->notices.end(),
                [](const auto& notice) { return notice.severity == Severity::error; })) {
            report->notices.push_back({operation == Operation::import_ ? "import-failed" : "export-failed",
                name(format).value_or(""), error.what(), {}, {}, Severity::error, operation, diagnostics.file, diagnostics.label});
        }
        throw;
    }
}

void check_input(const FileIdentity& identity, const ReadContext& context, std::optional<Format>& format) {
    if (!format) format = identity.format;
    if (!identity.format || format != identity.format)
        throw unsupported("the input does not declare the selected format", identity.family, format, identity.version, "format");
    if (!identity.family || (context.family && context.family != identity.family))
        throw unsupported("the input does not declare the selected document family", identity.family, format, identity.version, "family");
    if (context.asc_encoding && *format != Format::asc)
        throw std::invalid_argument("an ASC input encoding applies only to ASC");
}

Document load_asc(asc::Reader input, Family family, const ReadContext& context, const Diagnostics& diagnostics) {
    const auto options = adapter_options<asc::InputContext>(context, diagnostics);
    switch (family) {
    case Family::schematic: return schematic::read_asc(std::move(input), options);
    case Family::pcb: return pcb::read_asc(std::move(input), options);
    case Family::component: return component::read_asc(std::move(input), options);
    case Family::pattern: return pattern::read_asc(std::move(input), options);
    }
    throw std::logic_error("identified family has no ASC reader");
}

Document load_xml(detail::XmlSource input, Format format, const ReadContext& context, const Diagnostics& diagnostics) {
    const auto options = adapter_options<xml::InputContext>(context, diagnostics);
    switch (format) {
    case Format::dchxml: return schematic::read_dchxml(input, options);
    case Format::dipxml: return pcb::read_dipxml(input, options);
    case Format::elixml: return component::read_elixml(input, options);
    case Format::libxml: return pattern::read_libxml(input, options);
    default: throw std::logic_error("identified format has no XML reader");
    }
}

Document load_buffer(std::span<const std::uint8_t> bytes, FileIdentity& identity, const ReadContext& context,
        const Diagnostics& diagnostics, std::optional<Format>& format) {
    identity = identify(bytes);
    std::optional<asc::Reader> asc_input;
    if (identity.format == Format::asc || (!identity.format && context.asc_encoding)) {
        asc_input.emplace(bytes, context.asc_encoding);
        if (!identity.format) identity = detail::asc_identity(*asc_input);
    }
    check_input(identity, context, format);
    switch (*format) {
    case Format::dch: return schematic::read_dch(bytes, adapter_options<schematic::DchInputContext>(context, diagnostics));
    case Format::dip: return pcb::read_dip(bytes, adapter_options<pcb::DipInputContext>(context, diagnostics));
    case Format::eli: return component::read_eli(bytes, adapter_options<component::EliInputContext>(context, diagnostics));
    case Format::lib: return pattern::read_lib(bytes, adapter_options<pattern::LibInputContext>(context, diagnostics));
    case Format::dchxml:
    case Format::dipxml:
    case Format::elixml:
    case Format::libxml: return load_xml(bytes, *format, context, diagnostics);
    case Format::asc: return load_asc(std::move(*asc_input), *identity.family, context, diagnostics);
    }
    throw std::logic_error("identified format has no reader");
}

std::error_code stream_failure() {
    return errno ? std::error_code(errno, std::generic_category()) : std::make_error_code(std::errc::io_error);
}

std::error_code file_failure(const std::filesystem::path& path, std::error_code error) {
    // Opening or replacing a directory can report permission denied on some systems.
    std::error_code ignored;
    return std::filesystem::is_directory(path, ignored) ? std::make_error_code(std::errc::is_a_directory) : error;
}

void read_prefix(std::istream& input, std::span<std::uint8_t> buffer, const std::filesystem::path& path) {
    if (buffer.empty()) return;
    errno = 0;
    input.seekg(0);
    input.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
    if (!input) throw std::filesystem::filesystem_error("cannot read the complete input file", path,
        file_failure(path, stream_failure()));
}

template<class Adapter>
Adapter output_options(const FormatCapabilities& capabilities, const WriteContext& context, const Diagnostics& diagnostics) {
    auto options = adapter_options<Adapter>(context, diagnostics);
    if constexpr (requires { options.encoding; }) {
        if (context.asc_encoding) options.encoding = *context.asc_encoding;
    }
    auto request = context.version;
    if (!request && options.version) request.emplace(*options.version);
    const auto version = capabilities.output_version(request, context.allow_earlier_version);
    using Revision = typename decltype(options.version)::value_type;
    options.version = std::get<Revision>(version);
    if (request && version != *request && diagnostics.report)
        diagnostics.report->notices.push_back({"output-version-fallback", std::string(format_name(capabilities.format)),
            "Used the closest supported earlier output version.", {},
            "Choose a supported version explicitly to avoid fallback.", Severity::warning,
            Operation::export_, diagnostics.file, diagnostics.label});
    return options;
}

class ByteBuffer final : public std::streambuf {
public:
    std::vector<std::uint8_t> bytes;
private:
    std::streamsize xsputn(const char* first, std::streamsize count) override {
        if (count > 0) {
            const auto* data = reinterpret_cast<const std::uint8_t*>(first);
            bytes.insert(bytes.end(), data, data + count);
        }
        return count;
    }
};

template<class Save>
auto file_save(const std::filesystem::path& path, Format format, const WriteContext& context, Save save) {
    auto options = context;
    auto diagnostics = diagnostics_for(context);
    if (!diagnostics.file) options.diagnostics.file = diagnostics.file = file_label(path);
    return report_errors(diagnostics, Operation::export_, format, [&] { return save(options); });
}

} // namespace

bool FormatCapabilities::supports_read(const FormatVersion& version) const {
    if (std::ranges::find(read_versions, version) != read_versions.end()) return true;
    const auto families = xml_versions(format);
    const auto* declaration = std::get_if<std::string>(&version);
    if (families.empty() || !declaration || declaration->empty()) return false;
    try {
        (void)detail::xml_application(*declaration, families, {}, family_name(family), format_name(format));
        return true;
    } catch (const std::invalid_argument&) {
        return false;
    }
}

bool FormatCapabilities::supports_write(const FormatVersion& version) const {
    return std::ranges::find(write_versions, version) != write_versions.end();
}

FormatVersion FormatCapabilities::output_version(std::optional<FormatVersion> request, bool allow_earlier) const {
    if (!request) return default_write_version;
    if (supports_write(*request)) return *request;
    if (const auto* integer = std::get_if<int>(&*request); integer && allow_earlier) {
        std::optional<int> earlier;
        for (const auto& candidate : write_versions)
            if (const auto* value = std::get_if<int>(&candidate); value && *value < *integer && (!earlier || *value > *earlier))
                earlier = *value;
        if (earlier) return *earlier;
    }
    auto message = std::string(format_name(format)) + " cannot write version " + version_text(*request);
    throw unsupported(std::move(message), family, format, std::move(request), "version");
}

std::vector<FormatVersion> FormatCapabilities::output_versions_for(const FormatVersion& declaration) const {
    if (write_declarations.empty() && supports_write(declaration)) return {declaration};
    std::vector<FormatVersion> result;
    for (const auto& [version, header] : write_declarations)
        if (header == declaration) result.push_back(version);
    if (result.empty())
        throw unsupported(std::string(format_name(format)) + " has no output schema for file version "
            + version_text(declaration), family, format, declaration, "version");
    return result;
}

const FormatCapabilities& format_capabilities(Format format, std::optional<Family> family) {
    if (!family) family = format_family(format);
    if (!family) throw unsupported("format requires a document family", family, format, {}, "family");
    using enum Format;
    static const std::array entries{
        numeric(Family::schematic, dch, schematic::dch_read_versions(), schematic::dch_write_versions(), schematic::dch_default_write_version()),
        numeric(Family::pcb, dip, pcb::dip_read_versions(), pcb::dip_write_versions(), pcb::dip_default_write_version()),
        numeric(Family::component, eli, component::eli_read_versions(), component::eli_write_versions(), component::eli_default_write_version()),
        numeric(Family::pattern, lib, pattern::lib_read_versions(), pattern::lib_write_versions(), pattern::lib_default_write_version()),
        numeric(Family::schematic, asc, schematic::asc_read_versions(), schematic::asc_write_versions(), schematic::asc_default_write_version()),
        numeric(Family::pcb, asc, pcb::asc_read_versions(), pcb::asc_write_versions(), pcb::asc_default_write_version()),
        numeric(Family::component, asc, component::asc_read_versions(), component::asc_write_versions(),
            component::asc_write_versions().back(), component::asc_application_versions()),
        numeric(Family::pattern, asc, pattern::asc_read_versions(), pattern::asc_write_versions(),
            pattern::asc_write_versions().back(), pattern::asc_application_versions()),
        markup(Family::schematic, dchxml, schematic::xml_write_versions(), schematic::xml_default_write_version(), schematic::xml_write_declaration),
        markup(Family::pcb, dipxml, pcb::xml_write_versions(), pcb::xml_default_write_version(), pcb::xml_write_declaration),
        markup(Family::component, elixml, component::xml_write_versions()),
        markup(Family::pattern, libxml, pattern::xml_write_versions()),
    };
    for (const auto& entry : entries)
        if (entry.family == *family && entry.format == format) return entry;
    throw unsupported("format is unsupported for the document family", family, format, {}, "format");
}

Family document_family(const Document& document) {
    const auto schema = document.schema();
    const auto type = document.root().type();
    if (type == "SchematicDocument" && schema == schematic::schema()) return Family::schematic;
    if (type == "PcbDocument" && schema == pcb::schema()) return Family::pcb;
    if (type == "ComponentDocument" && schema == component::schema()) return Family::component;
    if (type == "PatternDocument" && schema == pattern::schema()) return Family::pattern;
    throw unsupported("the document schema has no file adapter", {}, {}, {}, "family");
}

RefDesFamily document_refdes(const Document& document, std::u16string prefix) {
    switch (document_family(document)) {
    case Family::schematic: return schematic::refdes(document, std::move(prefix));
    case Family::pcb: return {std::move(prefix), document.root().child("Board").child("Components"),
        "Component", detail::pcb_refdes_member};
    default: throw std::invalid_argument("RefDes requires a schematic or PCB document");
    }
}

Document read(std::span<const std::uint8_t> bytes, const ReadContext& context) {
    const auto diagnostics = diagnostics_for(context);
    auto format = context.format;
    return report_errors(diagnostics, Operation::import_, format, [&] {
        FileIdentity identity;
        return load_buffer(bytes, identity, context, diagnostics, format);
    });
}

Document read(std::string_view bytes, const ReadContext& context) {
    return read(std::span<const std::uint8_t>{reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()}, context);
}

Document read_file(const std::filesystem::path& path, const ReadContext& context, FileIdentity* source_identity) {
    auto diagnostics = diagnostics_for(context);
    if (!diagnostics.file) diagnostics.file = file_label(path);
    auto format = context.format;
    return report_errors(diagnostics, Operation::import_, format, [&] {
        errno = 0;
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (!input) throw std::filesystem::filesystem_error("cannot open the input file", path,
            file_failure(path, stream_failure()));
        const auto end = input.tellg();
        if (end < 0) throw std::filesystem::filesystem_error("cannot determine input file length", path,
            file_failure(path, stream_failure()));
        const auto length = static_cast<std::uintmax_t>(static_cast<std::streamoff>(end));
        if (length > std::numeric_limits<std::size_t>::max() || length > std::numeric_limits<std::streamsize>::max())
            throw std::length_error("input file exceeds the stream size range");
        const auto size = static_cast<std::size_t>(length);
        // A short envelope probe handles ordinary declarations. Text readers
        // can find a more distant declaration without loading the whole file.
        std::array<std::uint8_t, 512> header;
        const auto prefix = std::span(header).first(std::min(size, header.size()));
        read_prefix(input, prefix, path);
        if (!size) {
            std::error_code ignored;
            if (std::filesystem::is_directory(path, ignored))
                throw std::filesystem::filesystem_error("cannot read the input directory", path,
                    std::make_error_code(std::errc::is_a_directory));
        }
        auto identity = identify(prefix);
        try {
            const detail::XmlSource xml(input, size);
            if (!identity.format) {
                auto probed = detail::xml_identity(xml);
                if (probed.format) identity = std::move(probed);
            }
            if (identity.format && !xml_versions(*identity.format).empty()) {
                check_input(identity, context, format);
                auto document = load_xml(xml, *format, context, diagnostics);
                if (source_identity) *source_identity = std::move(identity);
                return document;
            }
            if (identity.format == Format::asc || !identity.format) {
                asc::Reader cursor(input, size, context.asc_encoding);
                if (identity.format == Format::asc || cursor.next_kind() == asc::Kind::open) {
                    if (!identity.format) identity = detail::asc_identity(cursor);
                    check_input(identity, context, format);
                    auto document = load_asc(std::move(cursor), *identity.family, context, diagnostics);
                    if (source_identity) *source_identity = std::move(identity);
                    return document;
                }
            }
        } catch (const detail::XmlStreamError& error) {
            throw std::filesystem::filesystem_error(error.what(), path, file_failure(path, stream_failure()));
        } catch (const asc::Error&) {
            if (input.fail()) throw std::filesystem::filesystem_error("cannot read the ASC input file", path,
                file_failure(path, stream_failure()));
            throw;
        }
        std::vector<std::uint8_t> bytes(size);
        read_prefix(input, bytes, path);
        auto document = load_buffer(bytes, identity, context, diagnostics, format);
        if (source_identity) *source_identity = std::move(identity);
        return document;
    });
}

std::vector<std::uint8_t> write(const Document& document, Format format, const WriteContext& context) {
    if (format == Format::asc || !xml_versions(format).empty()) {
        ByteBuffer buffer;
        std::ostream stream(&buffer);
        write_to(stream, document, format, context);
        return std::move(buffer.bytes);
    }
    const auto diagnostics = diagnostics_for(context);
    return report_errors(diagnostics, Operation::export_, format, [&] {
        if (context.asc_encoding) throw std::invalid_argument("an ASC output encoding applies only to ASC");
        const auto family = document_family(document);
        const auto& capabilities = format_capabilities(format, family);
        const auto encode = [&]<class Adapter>(auto writer) {
            return writer(document, output_options<Adapter>(capabilities, context, diagnostics));
        };
        switch (format) {
        case Format::dch: return encode.operator()<schematic::DchOutputContext>(schematic::write_dch);
        case Format::dip: return encode.operator()<pcb::DipOutputContext>(pcb::write_dip);
        case Format::eli: return encode.operator()<component::EliOutputContext>(component::write_eli);
        case Format::lib: return encode.operator()<pattern::LibOutputContext>(pattern::write_lib);
        default: throw std::logic_error("selected format has no binary writer");
        }
    });
}

void write_to(std::ostream& stream, const Document& document, Format format, const WriteContext& context) {
    const auto diagnostics = diagnostics_for(context);
    report_errors(diagnostics, Operation::export_, format, [&] {
        if (format != Format::asc && context.asc_encoding) throw std::invalid_argument("an ASC output encoding applies only to ASC");
        const auto family = document_family(document);
        const auto& capabilities = format_capabilities(format, family);
        const auto encode = [&]<class Adapter>(auto writer) {
            writer(stream, document, output_options<Adapter>(capabilities, context, diagnostics));
        };
        switch (format) {
        case Format::dch: return encode.operator()<schematic::DchOutputContext>(schematic::write_dch_to);
        case Format::dip: return encode.operator()<pcb::DipOutputContext>(pcb::write_dip_to);
        case Format::eli: return encode.operator()<component::EliOutputContext>(component::write_eli_to);
        case Format::lib: return encode.operator()<pattern::LibOutputContext>(pattern::write_lib_to);
        case Format::dchxml: return encode.operator()<schematic::XmlOutputContext>(schematic::write_dchxml_to);
        case Format::dipxml: return encode.operator()<pcb::XmlOutputContext>(pcb::write_dipxml_to);
        case Format::elixml: return encode.operator()<xml::OutputContext>(component::write_elixml_to);
        case Format::libxml: return encode.operator()<xml::OutputContext>(pattern::write_libxml_to);
        default: break;
        }
        switch (family) {
        case Family::schematic: return encode.operator()<schematic::AscOutputContext>(schematic::write_asc_to);
        case Family::pcb: return encode.operator()<pcb::AscOutputContext>(pcb::write_asc_to);
        case Family::component: return encode.operator()<asc::OutputContext>(component::write_asc_to);
        case Family::pattern: return encode.operator()<asc::OutputContext>(pattern::write_asc_to);
        }
        throw std::logic_error("selected family has no ASC writer");
    });
}

namespace detail {

StagedSave::StagedSave(const std::filesystem::path& destination)
    : destination_(destination), publication_(std::filesystem::absolute(destination)) {
    // A private directory on the destination filesystem isolates simultaneous saves.
    const auto parent = publication_.parent_path();
    std::random_device random;
    for (unsigned attempt = 0; attempt < 32; ++attempt) {
        auto candidate = parent / (".diptrace-save-" + std::to_string(random()) + "-" + std::to_string(random()));
        auto file = candidate / "document";
        std::error_code error;
        if (std::filesystem::create_directory(candidate, error)) {
            directory_ = std::move(candidate);
            file_ = std::move(file);
            return;
        }
        if (error && error != std::errc::file_exists)
            throw std::filesystem::filesystem_error("cannot reserve an output file", destination_, error);
    }
    throw std::filesystem::filesystem_error("cannot reserve a unique output file", destination_,
        std::make_error_code(std::errc::file_exists));
}

StagedSave::~StagedSave() { discard(); }

void StagedSave::discard() noexcept {
    if (directory_.empty()) return;
    std::error_code ignored;
    std::filesystem::remove(file_, ignored);
    std::filesystem::remove(directory_, ignored);
    directory_.clear();
}

void StagedSave::encode(const Document& document, Format format, const WriteContext& context) const {
    errno = 0;
    std::ofstream stream(file_, std::ios::binary);
    if (!stream) throw std::filesystem::filesystem_error("cannot open the output file", destination_, stream_failure());
    try {
        write_to(stream, document, format, context);
    } catch (...) {
        if (stream.fail())
            throw std::filesystem::filesystem_error("cannot write the output file", destination_, stream_failure());
        throw;
    }
    stream.close();
    if (!stream)
        throw std::filesystem::filesystem_error("cannot finish writing the output file", destination_, stream_failure());
}

void StagedSave::publish() const {
    std::error_code error;
    std::filesystem::rename(file_, publication_, error);
    if (error)
        throw std::filesystem::filesystem_error("cannot replace the output file", destination_, file_failure(publication_, error));
}

std::unique_ptr<StagedSave> prepare_write_file(
        const std::filesystem::path& path, const Document& document, Format format, const WriteContext& context) {
    return file_save(path, format, context, [&](const auto& options) {
        auto staged = std::make_unique<StagedSave>(path);
        staged->encode(document, format, options);
        return staged;
    });
}

} // namespace detail

void write_file(const std::filesystem::path& path, const Document& document, Format format, const WriteContext& context) {
    file_save(path, format, context, [&](const auto& options) {
        const detail::StagedSave staged(path);
        staged.encode(document, format, options);
        staged.publish();
    });
}

} // namespace diptrace
