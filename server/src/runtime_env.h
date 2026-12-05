#pragma once

#include <optional>
#include <string>

namespace devcard {

// Only DEVCARD2_* variables are read. Legacy DEVCARD_* variables belong to
// 1.x and must never implicitly redirect 2.0 to an old database or config.
std::optional<std::string> runtime_env(const char* suffix);

}  // namespace devcard
