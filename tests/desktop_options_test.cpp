#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "desktop_options.h"
#include "devcard/error.h"

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::cerr << "FAIL " << __LINE__ << ": " #condition << '\n';             \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

template <typename Fn>
bool throws_bad_config(Fn&& fn) {
  try {
    fn();
  } catch (const devcard::AppError& error) {
    return error.code() == "bad_config" || error.code() == "bad_listen";
  }
  return false;
}

}  // namespace

int main() {
  using devcard::shell::parse_desktop_launch;
  const auto root = std::filesystem::temp_directory_path() / "devcard2-options";
  std::filesystem::create_directories(root);
  const auto config = root / "config.json";
  { std::ofstream(config) << "{}"; }

  const auto launch = parse_desktop_launch({
      "--config", config.string(), "--data-dir", "relative-data",
      "--distribution", "green", "--port", "0", "--web-dir", "dist",
  });
  CHECK(launch.distribution == "green");
  CHECK(launch.server.network == false);
  CHECK(launch.server.host == "127.0.0.1");
  CHECK(launch.server.port == 0);
  CHECK(launch.server.data_dir.is_absolute());
  CHECK(launch.server.web_dir.is_absolute());

  CHECK(throws_bad_config([] { return parse_desktop_launch({"--server"}); }));
  CHECK(throws_bad_config([] { return parse_desktop_launch({"--port", "abc"}); }));
  CHECK(throws_bad_config([] { return parse_desktop_launch({"--data-dir"}); }));
  CHECK(throws_bad_config([] {
    return parse_desktop_launch({"--listen", "0.0.0.0"});
  }));

  std::filesystem::remove_all(root);
  if (failures == 0) std::cout << "desktop option tests passed\n";
  return failures == 0 ? 0 : 1;
}
