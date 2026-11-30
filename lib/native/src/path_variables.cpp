#include <diptrace/path_variables.hpp>
#include <diptrace/detail/text_model.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace diptrace {
namespace {

bool has_text(std::u16string_view value) { return value.find_first_not_of(u' ') != value.npos; }

struct Alias {
    std::size_t first, last;
    std::u16string_view name;
};

std::optional<Alias> alias_at(std::u16string_view text, std::size_t offset = 0) {
    const auto first = text.find(u'%', offset);
    if (first == text.npos) return {};
    const auto last = text.find(u'%', first + 1);
    if (last == text.npos) return {};
    return Alias{first, last, text.substr(first + 1, last - first - 1)};
}

using Environment = std::unordered_map<std::u16string, std::u16string_view>;
constexpr std::size_t max_expansion_steps = 64;

void check_dependencies(std::u16string_view text, const Environment& environment, std::size_t depth,
                        std::unordered_set<std::u16string_view>& visiting, std::unordered_set<std::u16string_view>& done) {
    for (auto alias = alias_at(text); alias; alias = alias_at(text, alias->last + 1)) {
        const auto value = environment.find(detail::lowercase_text(alias->name));
        if (value == environment.end() || done.contains(value->first)) continue;
        if (depth >= max_expansion_steps || !visiting.insert(value->first).second)
            throw std::invalid_argument("cyclic or excessive path-variable expansion");
        check_dependencies(value->second, environment, depth + 1, visiting, done);
        visiting.erase(value->first);
        done.insert(value->first);
    }
}

std::u16string expand(std::u16string_view expression, const Environment& environment, std::u16string_view fallback = {}) {
    if (!alias_at(expression)) return std::u16string(expression);
    // A recursive directory definition can grow on every pass. Check its
    // names before materializing any intermediate expansion.
    std::unordered_set<std::u16string_view> visiting, done;
    check_dependencies(expression, environment, 0, visiting, done);
    std::u16string current(expression);
    for (std::size_t step = 0; alias_at(current); ++step) {
        if (step == max_expansion_steps)
            throw std::invalid_argument("cyclic or excessive path-variable expansion");
        bool unresolved = false;
        std::u16string result;
        std::size_t offset = 0;
        for (auto alias = alias_at(current); alias; alias = alias_at(current, offset)) {
            const auto value = environment.find(detail::lowercase_text(alias->name));
            result.append(current, offset, alias->first - offset);
            if (value != environment.end() && !value->second.empty()) result.append(value->second);
            else unresolved = true;
            offset = alias->last + 1;
        }
        result.append(current, offset);
        if (unresolved && fallback.size() > 5) return std::u16string(fallback);
        if (unresolved) return result;
        if (result == current) throw std::invalid_argument("cyclic path-variable expansion");
        current = std::move(result);
    }
    return current;
}

std::u16string shorten(std::u16string_view actual, std::u16string_view lowercase_actual,
                       std::u16string_view directory, std::u16string_view name) {
    if (directory.empty()) return std::u16string(actual);
    const auto needle = detail::lowercase_text(directory);
    std::u16string result;
    std::size_t offset = 0;
    for (auto position = lowercase_actual.find(needle); position != lowercase_actual.npos;
            position = lowercase_actual.find(needle, offset)) {
        result.append(actual.substr(offset, position - offset));
        result += u'%';
        result.append(name);
        result += u'%';
        offset = position + needle.size();
    }
    result.append(actual.substr(offset));
    return result;
}

bool directory_suffix(std::u16string_view expression) {
    if (expression.size() <= 3) return true;
    const auto marker = expression.rfind(u'%', expression.size() - 2);
    return marker == expression.npos || marker < 2 || expression[marker + 1] == u'/' || expression[marker + 1] == u'\\';
}

struct BuiltIn { std::u16string_view name, path; bool enabled; };

} // namespace

std::u16string PathVariables::select(std::u16string_view expression, std::u16string_view actual,
                                     std::u16string_view project_dir, bool include_project) const {
    if (!has_text(actual) && has_text(expression)) return std::u16string(expression);

    const auto library_dir = main_dir.empty() ? std::u16string{} : main_dir + u"\\Lib";
    const std::array builtins{BuiltIn{u"standardlibs", library_dir, standardlibs}, BuiltIn{u"maindir", main_dir, maindir},
        BuiltIn{u"programdocs", program_docs, programdocs}, BuiltIn{u"mydocs", my_docs, mydocs}};
    Environment environment{{u"projectdir", project_dir}};
    for (const auto& item : builtins) environment.emplace(item.name, item.path);
    for (const auto& item : custom)
        if (item.enabled) environment.insert_or_assign(detail::lowercase_text(item.name), item.directory);

    if (auto alias = alias_at(expression)) {
        for (; alias; alias = alias_at(expression, alias->last + 1)) {
            if (alias->name == u"projectdir" || !has_text(alias->name)) continue;
            const auto key = detail::label_lowercase(alias->name);
            if (const auto known = std::ranges::find(builtins, key, &BuiltIn::name); known != builtins.end()) {
                if (!known->enabled) return std::u16string(expression);
            } else {
                const auto configured = std::ranges::find_if(custom.rbegin(), custom.rend(), [&](const auto& item) {
                    return detail::label_lowercase(item.name) == key;
                });
                if (configured == custom.rend() || !configured->enabled) return std::u16string(expression);
            }
        }
        if (expand(expression, environment) == actual) return std::u16string(expression);
    }

    const auto lowercase_actual = detail::lowercase_text(actual);
    auto candidate = include_project ? shorten(actual, lowercase_actual, project_dir, u"projectdir") : std::u16string(actual);
    for (const auto& item : builtins) {
        if (candidate != actual) break;
        if (item.enabled && has_text(item.path) && (item.name != u"mydocs" || has_text(program_docs)))
            candidate = shorten(actual, lowercase_actual, item.path, item.name);
    }
    for (const auto& item : custom) {
        if (!item.enabled || !has_text(item.name) || !has_text(item.directory)) continue;
        const auto directory = expand(item.directory, environment, item.directory);
        auto trial = shorten(actual, lowercase_actual, directory, item.name);
        if (candidate == actual || (alias_at(candidate) && trial != actual && trial.size() < candidate.size()))
            candidate = std::move(trial);
    }
    return directory_suffix(candidate) ? std::move(candidate) : std::u16string(actual);
}

} // namespace diptrace
