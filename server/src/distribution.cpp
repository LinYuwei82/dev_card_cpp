#include "distribution.h"

#include <cstdlib>
#include <string>

#include "devcard/error.h"
#include "devcard/product_identity.h"
#include "devcard/server.h"
#include "runtime_env.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace devcard {

DistributionInfo parse_distribution(const std::string& value) {
  if (value == "dev") return {Distribution::kDev, "dev", "devcard2-dev", "user"};
  if (value == "nsis") {
    return {Distribution::kNsis, "nsis", "devcard2-win-nsis-x64", "user"};
  }
  if (value == "green") {
    return {Distribution::kGreen, "green", "devcard2-win-green-x64", "adjacent"};
  }
  throw AppError("bad_config",
                 "distribution 必须是 dev、nsis 或 green，收到: " + value);
}

DistributionInfo detect_distribution() {
  if (const auto value = runtime_env("DISTRIBUTION")) {
    auto info = parse_distribution(*value);
    return info;
  }
  return parse_distribution("dev");
}

std::filesystem::path distribution_data_dir(const DistributionInfo& info) {
  const auto exe = executable_dir();
  if (info.kind == Distribution::kGreen) return exe / "data";

#ifdef _WIN32
  if (info.kind == Distribution::kNsis) {
    const char* local = std::getenv("LOCALAPPDATA");
    if (!local || !*local) {
      throw AppError("data_dir_unwritable",
                     "NSIS 形态需要 LOCALAPPDATA；请用 --data-dir 显式指定 2.x 数据目录");
    }
    return std::filesystem::path(local) / product::kDataDirectoryName / "data";
  }
#endif
  if (const char* home = std::getenv("HOME"); home && *home) {
#ifdef __APPLE__
    return std::filesystem::path(home) / "Library" / "Application Support" /
           product::kDataDirectoryName;
#else
    return std::filesystem::path(home) / ".local" / "share" /
           product::kDataDirectoryName;
#endif
  }
  return std::filesystem::temp_directory_path() / product::kDataDirectoryName;
}

}  // namespace devcard
