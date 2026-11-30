#pragma once

#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>
#include <utility>

namespace diptrace {
enum class Severity { info, warning, error };
enum class Operation { import_, export_ };
using FormatVersion = std::variant<int, std::string>;

// Diagnostic snapshots do not own Record views. A reusable batch report must
// not keep every converted document alive.
struct ConversionNotice {
    std::string rule, format, message;
    std::vector<std::string> paths;
    std::string recoverability;
    Severity severity = Severity::warning;
    Operation operation = Operation::export_;
    std::optional<std::string> file = {}, label = {};
};
struct ConversionReport {
    std::vector<ConversionNotice> notices;
    void clear() noexcept { notices.clear(); }
};
struct Diagnostics {
    ConversionReport* report = nullptr;
    std::optional<std::string> file = {}, label = {};
};
class UnsupportedFileError : public std::invalid_argument {
public:
    UnsupportedFileError(std::string message, std::optional<std::string> family = {},
        std::optional<std::string> format = {}, std::optional<FormatVersion> version = {}, std::string reason = "format")
        : std::invalid_argument(std::move(message)), family(std::move(family)), format(std::move(format)),
          version(std::move(version)), reason(std::move(reason)) {}
    std::optional<std::string> family, format;
    std::optional<FormatVersion> version;
    std::string reason;
};
} // namespace diptrace
