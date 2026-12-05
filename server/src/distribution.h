#pragma once

#include <filesystem>
#include <string>

namespace devcard {

enum class Distribution { kDev, kNsis, kGreen };

struct DistributionInfo {
  Distribution kind = Distribution::kDev;
  std::string id = "dev";
  std::string product = "devcard2-dev";
  std::string data_mode = "user";
};

// Explicit packaging marker or --distribution argument. The old
// unins000.exe / install-directory guessing is intentionally not supported.
DistributionInfo detect_distribution();
DistributionInfo parse_distribution(const std::string& value);

// Per-distribution default data root. nsis: %LOCALAPPDATA%\DevCard2\data;
// green: <exe>\data; dev: isolated per-user development data.
std::filesystem::path distribution_data_dir(const DistributionInfo& info);

}  // namespace devcard
