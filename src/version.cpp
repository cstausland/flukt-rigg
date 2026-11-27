#include <rigg/rigg.hpp>

#include "rigg_version.hpp"

namespace rigg {

std::string_view version() noexcept {
    return RIGG_VERSION;
}

} // namespace rigg
