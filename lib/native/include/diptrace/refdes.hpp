#pragma once

#include <diptrace/record.hpp>

namespace diptrace {

struct RefDesKey {
    std::u16string prefix;
    // A canonical, arbitrary-size decimal counter with no leading zeros.
    std::u16string counter;
    bool operator==(const RefDesKey&) const = default;
};

[[nodiscard]] RefDesKey split_refdes(std::u16string_view reference);

enum class RefDesMode { number, existing, free };

// A selection over current document children. Equal authored names retain
// their individual record identities and source order. The family holds only
// its source handle, so insertions, edits and removals are visible immediately.
class RefDesFamily {
public:
    using Occupies = bool (*)(const Record&);

    RefDesFamily(std::u16string prefix, Record collection, std::string kind, Occupies occupies = nullptr);
    [[nodiscard]] std::u16string_view prefix() const noexcept { return prefix_; }
    [[nodiscard]] std::vector<Record> matches(std::optional<std::u16string_view> reference = {}) const;
    [[nodiscard]] std::vector<std::u16string> designators() const;
    [[nodiscard]] bool contains(std::u16string_view reference) const;
    [[nodiscard]] std::optional<std::u16string> first() const;
    [[nodiscard]] std::optional<std::u16string> last() const;
    [[nodiscard]] std::u16string first_free(std::int64_t start = 1) const;
    // Decimal digits also allow an explicit starting value beyond int64.
    [[nodiscard]] std::u16string first_free(std::u16string_view start) const;
    [[nodiscard]] std::optional<std::u16string> next(std::u16string_view reference, RefDesMode mode) const;
    [[nodiscard]] std::optional<std::u16string> previous(std::u16string_view reference, RefDesMode mode) const;

private:
    struct Entry;
    std::u16string prefix_;
    Record collection_;
    std::string kind_;
    Occupies occupies_;

    [[nodiscard]] std::vector<Entry> entries(std::optional<std::u16string_view> number = {}) const;
    [[nodiscard]] std::optional<std::u16string> available(std::u16string number, bool forward) const;
    [[nodiscard]] std::optional<std::u16string> adjacent(std::u16string_view reference, RefDesMode mode, bool forward) const;
};

} // namespace diptrace
