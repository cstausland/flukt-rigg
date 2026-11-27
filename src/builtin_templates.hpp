#pragma once

// The built-in templates, compiled in by cmake/EmbedTemplates.cmake.

#include <cstddef>
#include <vector>

namespace rigg::detail {

struct EmbeddedFile {
    const char* path;   ///< Relative to the templates folder: "<template>/<file>".
    const unsigned char* data;
    std::size_t size;
};

const std::vector<EmbeddedFile>& builtin_template_files();

} // namespace rigg::detail
