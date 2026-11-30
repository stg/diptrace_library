#pragma once

#include <diptrace/xml.hpp>
#include <utility>

namespace diptrace::detail {

template<class Encode>
std::string write_xml(std::ostream* stream, const Diagnostics& diagnostics, const char* format,
                      std::string_view recoverability, Encode encode) {
    try {
        auto output = stream ? xml::Writer(*stream) : xml::Writer{};
        encode(output);
        if (!stream) return std::move(output).finish();
        output.finish_stream();
        return {};
    } catch (const std::exception& error) {
        if (diagnostics.report) diagnostics.report->notices.push_back({"export-failed", format, error.what(), {},
            std::string(recoverability), Severity::error, Operation::export_, diagnostics.file, diagnostics.label});
        throw;
    }
}

} // namespace diptrace::detail
