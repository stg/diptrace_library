#pragma once

#include <diptrace/record.hpp>
#include <diptrace/xml.hpp>

#include <memory>

namespace diptrace::detail {

// Allocate local XML keys over existing classifications. Each catalogue has
// its own category scope, with separate type and subtype scopes per parent.
class XmlCatalogueOutput {
public:
    explicit XmlCatalogueOutput(bool pattern);
    ~XmlCatalogueOutput();

    void seed(const Record& categories);
    void reserve(const Record& owner);
    void include(const Record& owner);
    void write(xml::Writer&) const;
    void reference(xml::Writer&, const Record& owner) const;

private:
    struct Scope;
    std::unique_ptr<Scope> root_;
    const bool pattern_;
};

} // namespace diptrace::detail
