#pragma once

#include <diptrace/model.hpp>

namespace diptrace {

// Borrowed, read-only view used while native domain rules preflight an edit.
// Stored properties/primary references and ownership reflect the complete
// proposed operation. Indexed choices expose their proposed integer view.
// Other calculated properties are excluded so rules validate their inputs.
// Do not retain this view after a callback returns.
class ValidationView {
public:
    [[nodiscard]] bool has(const Record& record, std::string_view field) const;
    [[nodiscard]] Value get(const Record& record, std::string_view field) const;
    [[nodiscard]] double number(const Record& record, std::string_view field) const;
    [[nodiscard]] std::int64_t integer(const Record& record, std::string_view field) const;
    [[nodiscard]] bool boolean(const Record& record, std::string_view field) const;
    [[nodiscard]] std::optional<Record> target(const Record& record, std::string_view field) const;
    [[nodiscard]] std::optional<Record> parent(const Record& record) const;
    [[nodiscard]] std::string_view kind(const Record& record) const;
    [[nodiscard]] std::vector<Record> children(const Record& record, std::string_view kind = {}) const;
    [[nodiscard]] std::vector<ReferenceUse> incoming(const Record& record) const;

private:
    friend class ModelStore;
    ValidationView(ModelStore* store, const detail::EditPreview* preview) : store_(store), preview_(preview) {}
    ModelStore* store_;
    const detail::EditPreview* preview_;
};
} // namespace diptrace
