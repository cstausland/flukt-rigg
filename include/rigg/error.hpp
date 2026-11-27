#pragma once

#include <stdexcept>
#include <string>

namespace rigg {

/// An error Rigg reports to its user: a file that cannot be read or is not valid, a template
/// that is wrong, an edit that cannot be made. The message says what and where.
class Error : public std::runtime_error {
public:
    explicit Error(const std::string& message) : std::runtime_error(message) {}
};

} // namespace rigg
