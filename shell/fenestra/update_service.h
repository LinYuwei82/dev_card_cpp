#pragma once

#include <filesystem>
#include <memory>
#include <mutex>
#include <string>

#include "fns/kernel/about.h"
#include "fns/updater/updater.h"

namespace devcard::shell {

struct UpdateSettings {
  std::string manifest_url;
  std::string public_key_hex;
  std::string product;
  std::filesystem::path state_file;
  std::filesystem::path download_dir;
  std::string current_version;
};

class UpdateService {
 public:
  explicit UpdateService(UpdateSettings settings);

  bool enabled() const;
  fns::kernel::AboutUpdateStatus about_status() const;
  std::string check_now();
  std::string start_download();
  std::string apply_downloaded();

 private:
  UpdateSettings settings_;
  mutable std::mutex mutex_;
  fns::kernel::AboutUpdateStatus status_;
  std::shared_ptr<fns::updater::Updater> updater_;
  std::optional<fns::updater::UpdateInfo> available_;
  std::filesystem::path package_;
};

UpdateSettings read_update_settings(const std::filesystem::path& data_dir,
                                    const std::string& distribution,
                                    const std::string& version);

}  // namespace devcard::shell
