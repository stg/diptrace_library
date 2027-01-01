#pragma once

#include <diptrace/asc.hpp>
#include <diptrace/record.hpp>
#include <diptrace/xml.hpp>

#include <memory>
#include <optional>
#include <span>

namespace diptrace::detail {

// Allocate local XML keys over existing classifications. Each catalogue has
// its own category scope, with separate type and subtype scopes per parent.
class XmlCatalogueOutput {
public:
    explicit XmlCatalogueOutput(bool pattern, bool resolve_missing_labels = true);
    ~XmlCatalogueOutput();

    void seed(const Record& categories);
    void reserve(const Record& owner);
    void include(const Record& owner);
    void write(xml::Writer&) const;
    void reference(xml::Writer&, const Record& owner) const;
    [[nodiscard]] bool requires_generated_keys(const Record& owner) const;

private:
    friend bool reconstructs_pattern_catalogue(const Record&, std::span<const Record>, std::optional<asc::Encoding>);
    struct Scope;
    std::unique_ptr<Scope> root_;
    const bool pattern_;
};

bool reconstructs_pattern_catalogue(const Record& catalogue, std::span<const Record> footprints,
                                    std::optional<asc::Encoding> encoding = {});

} // namespace diptrace::detail
