#include "update_service.h"

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <sstream>

#include "fns/updater/version.h"
#include "runtime_env.h"

namespace devcard::shell {
namespace {

std::string utc_now() {
  const auto now = std::chrono::system_clock::now();
  const std::time_t time = std::chrono::system_clock::to_time_t(now);
  std::tm utc{};
#if defined(_WIN32)
  gmtime_s(&utc, &time);
#else
  gmtime_r(&time, &utc);
#endif
  std::ostringstream out;
  out << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
  return out.str();
}

std::string channel_url(const std::string& distribution) {
  if (distribution == "nsis") return "win-nsis-x64";
  if (distribution == "green") return "win-green-x64";
  return "macos-arm64";
}

}  // namespace

UpdateSettings read_update_settings(const std::filesystem::path& data_dir,
                                    const std::string& distribution,
                                    const std::string& version) {
  UpdateSettings settings;
  settings.current_version = version;
  settings.product = "devcard2-" + channel_url(distribution);
  settings.state_file = data_dir / "update-state.json";
  settings.download_dir = data_dir / "updates";
  if (const auto url = runtime_env("UPDATE_URL")) settings.manifest_url = *url;
  if (const auto key = runtime_env("UPDATE_PUBLIC_KEY")) settings.public_key_hex = *key;
  return settings;
}

UpdateService::UpdateService(UpdateSettings settings) : settings_(std::move(settings)) {
  status_.current_version = settings_.current_version;
  if (!enabled()) {
    status_.last_result = fns::kernel::UpdateCheckResult::Failed;
    status_.last_error = "此开发构建未配置 2.x 更新公钥与 feed";
    return;
  }
  fns::updater::UpdateConfig config;
  config.manifest_url = settings_.manifest_url;
  config.public_key_hex = settings_.public_key_hex;
  config.current_version = fns::updater::parse_version(settings_.current_version)
                               .value_or(fns::updater::Version{});
  config.state_file = settings_.state_file;
  config.channel = fns::updater::ReleaseChannel::Stable;
  updater_ = std::make_shared<fns::updater::Updater>(std::move(config));
}

bool UpdateService::enabled() const {
  return !settings_.manifest_url.empty() && settings_.public_key_hex.size() == 64;
}

fns::kernel::AboutUpdateStatus UpdateService::about_status() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return status_;
}

std::string UpdateService::check_now() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!updater_) return "{\"enabled\":false,\"message\":\"更新通道未配置\"}";
  const auto result = updater_->check_now();
  status_.last_checked_at = utc_now();
  if (!result) {
    status_.last_result = fns::kernel::UpdateCheckResult::Failed;
    status_.last_error = fns::updater::to_string(result.error());
    return "{\"ok\":false,\"error\":\"check_failed\"}";
  }
  available_ = *result;
  status_.has_update = result->version > fns::updater::parse_version(settings_.current_version).value();
  status_.available_version = status_.has_update ? fns::updater::format(result->version) : "";
  status_.last_result = status_.has_update
                            ? fns::kernel::UpdateCheckResult::UpdateAvailable
                            : fns::kernel::UpdateCheckResult::UpToDate;
  status_.last_error.clear();
  return status_.has_update ? "{\"ok\":true,\"available\":true}"
                            : "{\"ok\":true,\"available\":false}";
}

std::string UpdateService::start_download() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!updater_ || !available_) return "{\"ok\":false,\"error\":\"no_update\"}";
  std::error_code ec;
  std::filesystem::create_directories(settings_.download_dir, ec);
  const auto destination = settings_.download_dir /
                           ("devcard2-" + fns::updater::format(available_->version) + ".pkg");
  const auto result = updater_->download_now(*available_, destination);
  if (!result) return "{\"ok\":false,\"error\":\"download_failed\"}";
  package_ = *result;
  return "{\"ok\":true,\"downloaded\":true}";
}

std::string UpdateService::apply_downloaded() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (package_.empty() || !std::filesystem::exists(package_)) {
    return "{\"ok\":false,\"error\":\"no_package\"}";
  }
  // Platform ApplyStrategy is selected by AppBootstrap after the archive layout
  // has been validated. No old Sparkle/updater fallback is permitted.
  return "{\"ok\":false,\"error\":\"apply_strategy_not_configured\"}";
}

}  // namespace devcard::shell
