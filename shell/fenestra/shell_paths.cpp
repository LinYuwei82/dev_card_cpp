#include "shell_paths.h"

#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace devcard::shell {

std::string quote_posix(const std::string& value) {
  std::string quoted = "'";
  for (const char c : value) {
    if (c == '\'') quoted += "'\\''";
    else quoted.push_back(c);
  }
  return quoted + "'";
}

void open_in_file_manager(const std::filesystem::path& path) {
  std::error_code ec;
  std::filesystem::create_directories(path, ec);
#ifdef _WIN32
  const auto native = path.wstring();
  if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", native.c_str(),
                                              nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
    throw std::runtime_error("无法打开数据目录");
  }
#elif defined(__APPLE__)
  const std::string url = "file://" + path.string();
  if (std::system(("open " + quote_posix(path.string())).c_str()) != 0) {
    throw std::runtime_error("无法打开数据目录");
  }
#else
  if (std::system(("xdg-open " + quote_posix(path.string())).c_str()) != 0) {
    throw std::runtime_error("无法打开数据目录");
  }
#endif
}

void open_external_url(const std::string& url) {
  if (!url.starts_with("https://") && !url.starts_with("http://")) {
    throw std::invalid_argument("仅允许 http(s) 外链");
  }
#ifdef _WIN32
  const std::wstring wide(url.begin(), url.end());
  if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", wide.c_str(),
                                              nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
    throw std::runtime_error("无法打开浏览器");
  }
#else
  const char* program =
#ifdef __APPLE__
      "open ";
#else
      "xdg-open ";
#endif
  if (std::system((program + quote_posix(url)).c_str()) != 0) {
    throw std::runtime_error("无法打开浏览器");
  }
#endif
}

}  // namespace devcard::shell
