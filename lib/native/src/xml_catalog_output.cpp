#include "xml_catalog_output.hpp"
#include <diptrace/model.hpp>
#include <diptrace/wire.hpp>

#include <algorithm>
#include <array>
#include <unordered_map>
#include <unordered_set>

namespace diptrace::detail {
namespace {

constexpr std::array model_rows{"Category", "Type", "Subtype"};
constexpr std::array xml_rows{"Category", "Type", "SubType"};
constexpr std::array xml_sections{"Categories", "Types", "SubTypes"};

struct Choice {
    std::u16string name;
    std::int64_t index;
};

void text(xml::Writer& out, std::string_view tag, std::u16string_view name) {
    out.begin(tag);
    out.text(name);
    out.end();
}

Choice selection(const Record& owner, bool pattern) {
    const auto name = owner.get(pattern ? "Pattern_CategoryName" : "Component_CategoryName", u"");
    const auto key = owner.get(pattern ? "Pattern_CategoryIndex" : "Component_CategoryIndex", std::int64_t{-1});
    return {std::get<std::u16string>(name), std::get<std::int64_t>(key)};
}

std::vector<Record> types(const Record& owner, bool pattern) {
    const auto collection = pattern ? "Pattern_CategoryTypes" : "Component_CategoryTypes";
    return owner.child_count(collection) ? owner.child(collection).children("CategoryType") : std::vector<Record>{};
}

Choice type_choice(const Record& row) { return {row.text("Type"), row.integer("TypeIndex")}; }
Choice subtype_choice(const Record& row) { return {row.text("SubType"), row.integer("SubTypeIndex")}; }

} // namespace

struct XmlCatalogueOutput::Scope {
    struct Entry {
        std::u16string name;
        std::optional<std::int64_t> index;
        std::unique_ptr<Scope> children;
        std::optional<std::int64_t> preferred;
        bool conflicting_keys = false;
    };

    Scope(bool preserve_selection_keys, bool resolve_missing_labels)
        : preserve_selection_keys_(preserve_selection_keys), resolve_missing_labels_(resolve_missing_labels) {}

    const Entry* find(const Choice& choice) const {
        if (choice.name.empty() && !resolve_missing_labels_) return nullptr;
        const auto declared = declared_.find(choice.index);
        if (declared != declared_.end()) {
            const auto& entry = entries_[declared->second];
            if (choice.name.empty() || entry.name == choice.name) return &entry;
        }
        const auto named = named_.find(choice.name);
        return named == named_.end() ? nullptr : &entries_[named->second];
    }

    Scope* visit(const Choice& choice, bool allocate) {
        std::size_t position = entries_.size();
        if (const auto* entry = find(choice))
            position = static_cast<std::size_t>(entry - entries_.data());
        else if (!choice.name.empty())
            named_.try_emplace(choice.name, append(choice.name));
        else {
            if (choice.index >= 0) reserved_.insert(choice.index);
            return nullptr;
        }
        auto& entry = entries_[position];
        if (!entry.index) {
            if (allocate) allocate_key(position);
            else if (preserve_selection_keys_ && choice.index >= 0) remember_key(position, choice.index);
        }
        if (!entry.children) entry.children = std::make_unique<Scope>(preserve_selection_keys_, resolve_missing_labels_);
        return entry.children.get();
    }

    void seed(const Record& owner, std::size_t level) {
        for (const auto& row : owner.children(model_rows[level])) {
            const auto name = row.text("Name");
            const auto index = row.integer("Index");
            const auto position = append(name);
            attach(position, index);
            declared_.emplace(index, position);
            if (!name.empty()) named_.try_emplace(name, position);
            if (level + 1 < model_rows.size() && row.child_count(model_rows[level + 1])) {
                auto& children = entries_[position].children;
                children = std::make_unique<Scope>(preserve_selection_keys_, resolve_missing_labels_);
                children->seed(row, level + 1);
            }
        }
    }

    void write(xml::Writer& out, std::size_t level, std::string_view key) const {
        if (level == 0 && ordered_.empty()) return;
        out.begin(xml_sections[level]);
        for (const auto position : ordered_) {
            const auto& entry = entries_[position];
            out.begin(xml_rows[level]);
            out.attribute(key, *entry.index);
            text(out, "Name", entry.name);
            if (level + 1 < xml_rows.size()) {
                if (entry.children) entry.children->write(out, level + 1, key);
                else {
                    out.begin(xml_sections[level + 1]);
                    out.end();
                }
            }
            out.end();
        }
        out.end();
    }

    bool matches(const Record& owner, std::size_t level, std::optional<asc::Encoding> encoding) const {
        const auto rows = owner.children(model_rows[level]);
        if (rows.size() != ordered_.size()) return false;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const auto& row = rows[i];
            const auto& entry = entries_[ordered_[i]];
            if (row.text("Name") != entry.name || row.integer("Index") != entry.index) return false;
            if (encoding && (entry.name.find_first_of(u"\"\r\n") != std::u16string::npos
                    || (*encoding == asc::Encoding::windows_1252
                        && wire::project_windows_1252(entry.name) != entry.name))) return false;
            if (level + 1 == model_rows.size()) continue;
            if (entry.children) {
                if (!entry.children->matches(row, level + 1, encoding)) return false;
            } else if (row.child_count(model_rows[level + 1])) return false;
        }
        return true;
    }

private:
    void remember_key(std::size_t position, std::int64_t key) {
        auto& entry = entries_[position];
        if (!entry.preferred) entry.preferred = key;
        else if (*entry.preferred != key) entry.conflicting_keys = true;
        const auto [claim, inserted] = claims_.try_emplace(key, position);
        if (!inserted && claim->second != position) claim->second.reset();
    }

    void allocate_key(std::size_t position) {
        const auto& entry = entries_[position];
        // A named choice can recreate its key when the source has no
        // separate catalogue and the enclosing scope has no conflict.
        if (const auto key = entry.preferred; key && !entry.conflicting_keys
                && claims_.at(*key) == position && !used_.contains(*key) && !reserved_.contains(*key)) {
            attach(position, *key);
            return;
        }
        while (used_.contains(next_) || reserved_.contains(next_) || claims_.contains(next_)) ++next_;
        attach(position, next_++);
    }

    std::size_t append(std::u16string name) {
        entries_.push_back({std::move(name), {}, {}, {}});
        return entries_.size() - 1;
    }

    void attach(std::size_t position, std::int64_t index) {
        if (!used_.insert(index).second) throw ReferenceError("duplicate XML catalogue key");
        entries_[position].index = index;
        ordered_.push_back(position);
    }

    std::vector<Entry> entries_;
    std::vector<std::size_t> ordered_;
    std::unordered_map<std::u16string, std::size_t> named_;
    std::unordered_map<std::int64_t, std::size_t> declared_;
    std::unordered_map<std::int64_t, std::optional<std::size_t>> claims_;
    std::unordered_set<std::int64_t> used_, reserved_;
    std::int64_t next_ = 0;
    bool preserve_selection_keys_;
    bool resolve_missing_labels_;
};

XmlCatalogueOutput::XmlCatalogueOutput(bool pattern, bool resolve_missing_labels)
    : root_(std::make_unique<Scope>(pattern, resolve_missing_labels)), pattern_(pattern) {}
XmlCatalogueOutput::~XmlCatalogueOutput() = default;

void XmlCatalogueOutput::seed(const Record& categories) { root_->seed(categories, 0); }

void XmlCatalogueOutput::reserve(const Record& owner) {
    if (auto* category = root_->visit(selection(owner, pattern_), false))
        for (const auto& row : types(owner, pattern_))
            if (auto* kind = category->visit(type_choice(row), false))
                (void)kind->visit(subtype_choice(row), false);
}

void XmlCatalogueOutput::include(const Record& owner) {
    if (auto* category = root_->visit(selection(owner, pattern_), true))
        for (const auto& row : types(owner, pattern_))
            if (auto* kind = category->visit(type_choice(row), true))
                (void)kind->visit(subtype_choice(row), true);
}

void XmlCatalogueOutput::write(xml::Writer& out) const { root_->write(out, 0, pattern_ ? "Number" : "Index"); }

bool XmlCatalogueOutput::requires_generated_keys(const Record& owner) const {
    const auto unassigned = [](const Choice& choice) { return choice.index < 0 && !choice.name.empty(); };
    return unassigned(selection(owner, pattern_)) || std::ranges::any_of(types(owner, pattern_), [&](const auto& row) {
        return unassigned(type_choice(row)) || unassigned(subtype_choice(row));
    });
}

bool reconstructs_pattern_catalogue(const Record& catalogue, std::span<const Record> footprints,
                                    std::optional<asc::Encoding> encoding) {
    XmlCatalogueOutput generated(true);
    for (const auto& pattern : footprints) generated.reserve(pattern);
    for (const auto& pattern : footprints) generated.include(pattern);
    return generated.root_->matches(catalogue, 0, encoding);
}

void XmlCatalogueOutput::reference(xml::Writer& out, const Record& owner) const {
    const auto value = selection(owner, pattern_);
    const auto rows = types(owner, pattern_);
    if (value.name.empty() && value.index < 0 && rows.empty()) return;
    const auto* category = root_->find(value);
    const auto index = [](const Scope::Entry* entry, const Choice& choice) {
        return entry ? entry->index.value_or(choice.index) : choice.index;
    };
    const auto name = [](const Scope::Entry* entry, const Choice& choice) -> const std::u16string& {
        return entry && choice.name.empty() ? entry->name : choice.name;
    };
    const auto emit = [&](std::string_view tag, const Scope::Entry* entry, const Choice& choice) {
        out.begin(tag);
        out.attribute("Index", index(entry, choice));
        out.text(name(entry, choice));
        out.end();
    };
    out.begin("Category");
    if (const auto key = index(category, value); key >= 0 || pattern_) out.attribute("Index", key);
    if (!name(category, value).empty()) text(out, "Name", name(category, value));
    if (!rows.empty()) {
        out.begin("CategoryTypes");
        for (const auto& row : rows) {
            const auto type = type_choice(row), subtype = subtype_choice(row);
            const auto* kind = category && category->children ? category->children->find(type) : nullptr;
            const auto* sub = kind && kind->children ? kind->children->find(subtype) : nullptr;
            out.begin("CategoryType");
            emit("Type", kind, type);
            if (!subtype.name.empty() || subtype.index >= 0) emit("SubType", sub, subtype);
            out.end();
        }
        out.end();
    }
    out.end();
}

} // namespace diptrace::detail
