#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace diptrace {

struct PathVariable {
    std::u16string name, directory;
    bool enabled = true;
};

// Explicit export configuration. Paths and expressions are resolved as text
// using only the supplied directories.
struct PathVariables {
    std::u16string main_dir, program_docs, my_docs;
    bool standardlibs = true, maindir = true, programdocs = true, mydocs = true;
    std::vector<PathVariable> custom;

    [[nodiscard]] std::u16string select(std::u16string_view expression, std::u16string_view actual,
                                        std::u16string_view project_dir = {}, bool include_project = true) const;
};

} // namespace diptrace
