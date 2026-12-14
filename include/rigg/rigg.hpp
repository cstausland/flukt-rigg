#pragma once

// Rigg: sets up Flukt simulations from templates. One header has everything.

#include <rigg/design.hpp>
#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>
#include <rigg/lists.hpp>
#include <rigg/methods.hpp>
#include <rigg/plates.hpp>
#include <rigg/slots.hpp>
#include <rigg/sounding.hpp>
#include <rigg/templates.hpp>

#include <string_view>

namespace rigg {

/// The Rigg version, for example "0.1.0".
std::string_view version() noexcept;

} // namespace rigg
