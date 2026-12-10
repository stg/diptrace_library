#include "xml_catalog_output.hpp"
#include <diptrace/model.hpp>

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
    };

    const Entry* find(const Choice& choice) const {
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
        if (allocate && !entry.index) {
            while (used_.contains(next_) || reserved_.contains(next_)) ++next_;
            attach(position, next_++);
        }
        if (!entry.children) entry.children = std::make_unique<Scope>();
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
                children = std::make_unique<Scope>();
                children->seed(row, level + 1);
            }
        }
    }

    void write(xml::Writer& out, std::size_t level, std::string_view key) const {
        if (ordered_.empty()) return;
        out.begin(xml_sections[level]);
        for (const auto position : ordered_) {
            const auto& entry = entries_[position];
            out.begin(xml_rows[level]);
            out.attribute(key, *entry.index);
            text(out, "Name", entry.name);
            if (entry.children && level + 1 < xml_rows.size()) entry.children->write(out, level + 1, key);
            out.end();
        }
        out.end();
    }

    bool matches(const Record& owner, std::size_t level) const {
        const auto rows = owner.children(model_rows[level]);
        if (rows.size() != ordered_.size()) return false;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const auto& row = rows[i];
            const auto& entry = entries_[ordered_[i]];
            if (row.text("Name") != entry.name || row.integer("Index") != entry.index) return false;
            if (level + 1 == model_rows.size()) continue;
            if (entry.children) {
                if (!entry.children->matches(row, level + 1)) return false;
            } else if (row.child_count(model_rows[level + 1])) return false;
        }
        return true;
    }

private:
    std::size_t append(std::u16string name) {
        entries_.push_back({std::move(name), {}, {}});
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
    std::unordered_set<std::int64_t> used_, reserved_;
    std::int64_t next_ = 0;
};

XmlCatalogueOutput::XmlCatalogueOutput(bool pattern) : root_(std::make_unique<Scope>()), pattern_(pattern) {}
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

bool reconstructs_pattern_catalogue(const Record& catalogue, std::span<const Record> footprints) {
    XmlCatalogueOutput generated(true);
    for (const auto& pattern : footprints) generated.reserve(pattern);
    for (const auto& pattern : footprints) generated.include(pattern);
    return generated.root_->matches(catalogue, 0);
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
