#include "runtime_env.h"

#include <cstdlib>
#include <string>

namespace devcard {
namespace {

std::string full_name(const char* suffix) {
  return std::string("DEVCARD2_") + suffix;
}

}  // namespace

std::optional<std::string> runtime_env(const char* suffix) {
  const std::string name = full_name(suffix);
#ifdef _WIN32
  char* buffer = nullptr;
  std::size_t length = 0;
  if (_dupenv_s(&buffer, &length, name.c_str()) == 0 && buffer) {
    std::string value(buffer);
    std::free(buffer);
    if (!value.empty()) return value;
  }
  return std::nullopt;
#else
  const char* value = std::getenv(name.c_str());
  if (value && *value) return std::string(value);
  return std::nullopt;
#endif
}

}  // namespace devcard
