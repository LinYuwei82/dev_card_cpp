#include "devcard/server.h"

#include <fstream>
#include <string>
#include <vector>

#include "distribution.h"
#include "runtime_env.h"

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif

namespace devcard {
namespace {

constexpr const char* kRegularFontName = "NotoSansSC-Regular.subset.ttf";

bool has_fonts(const std::filesystem::path& dir) {
  std::error_code ec;
  return std::filesystem::exists(dir / kRegularFontName, ec);
}

}  // namespace

std::filesystem::path executable_dir() {
#ifdef _WIN32
  std::wstring buffer(MAX_PATH, L'\0');
  while (true) {
    const DWORD length =
        GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0) break;
    if (length < buffer.size() - 1) {
      buffer.resize(length);
      return std::filesystem::path(buffer).parent_path();
    }
    buffer.resize(buffer.size() * 2);
  }
#elif defined(__APPLE__)
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  std::vector<char> buffer(size + 1, '\0');
  if (_NSGetExecutablePath(buffer.data(), &size) == 0) {
    return std::filesystem::path(buffer.data()).parent_path();
  }
#elif defined(__linux__)
  std::vector<char> buffer(4096, '\0');
  const ssize_t length = readlink("/proc/self/exe", buffer.data(), buffer.size() - 1);
  if (length > 0) {
    buffer.resize(static_cast<std::size_t>(length));
    return std::filesystem::path(buffer.data()).parent_path();
  }
#endif
  return std::filesystem::current_path();
}

std::filesystem::path default_font_dir() {
  if (const auto env = runtime_env("FONT_DIR")) {
    return std::filesystem::path(*env);
  }
  const std::filesystem::path exe = executable_dir();
  std::vector<std::filesystem::path> candidates;
#ifdef __APPLE__
  candidates.push_back(exe / ".." / "Resources" / "fonts");
#endif
  candidates.push_back(exe / "fonts");
  candidates.push_back(exe / "resources" / "fonts");
  candidates.push_back(exe / ".." / "resources" / "fonts");
  for (const auto& candidate : candidates) {
    if (has_fonts(candidate)) {
      std::error_code ec;
      const auto canonical = std::filesystem::weakly_canonical(candidate, ec);
      return ec ? candidate : canonical;
    }
  }
  return candidates.front();
}

std::filesystem::path default_data_dir() {
  return distribution_data_dir(detect_distribution());
}

}  // namespace devcard
