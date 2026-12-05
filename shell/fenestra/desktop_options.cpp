#include "desktop_options.h"

#include <filesystem>
#include <string_view>

#include "config.h"
#include "devcard/error.h"
#include "distribution.h"

namespace devcard::shell {
namespace {

std::filesystem::path absolute_web_dir(std::string value) {
  auto path = std::filesystem::path(value);
  if (path.is_relative()) path = std::filesystem::absolute(path);
  return path;
}

}  // namespace

DesktopLaunch parse_desktop_launch(const std::vector<std::string>& args) {
  devcard::CliOverrides cli;
  std::string web_dir;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string& arg = args[i];
    const auto next_value = [&]() -> std::string {
      if (i + 1 >= args.size() || args[i + 1].empty()) {
        throw devcard::AppError("bad_config", "参数缺少值: " + arg);
      }
      return args[++i];
    };
    if (arg == "--data-dir") {
      cli.data_dir = next_value();
    } else if (arg == "--config") {
      cli.config = next_value();
    } else if (arg == "--listen") {
      cli.listen = next_value();
    } else if (arg == "--port") {
      const std::string value = next_value();
      try {
        cli.port = std::stoi(value);
      } catch (...) {
        throw devcard::AppError("bad_config", "端口不是整数: " + value);
      }
    } else if (arg == "--distribution") {
      cli.distribution = next_value();
    } else if (arg == "--web-dir") {
      web_dir = next_value();
    } else {
      throw devcard::AppError("bad_config", "未知桌面参数: " + arg);
    }
  }

  const auto config = devcard::resolve_config(cli, false);
  if (!config.listen.empty() && config.listen != "127.0.0.1" &&
      config.listen != "localhost" && config.listen != "::1" &&
      config.listen != "[::1]") {
    throw devcard::AppError("bad_listen", "桌面模式只允许回环地址");
  }

  DesktopLaunch launch;
  launch.distribution = config.distribution;
  launch.server.data_dir = config.data_dir;
  launch.server.host = "127.0.0.1";
  launch.server.port = config.port;
  launch.server.network = false;
  launch.server.allowed_hosts = config.allowed_hosts;
  launch.server.rate_limit.enabled = config.rate_limit_enabled;
  launch.server.rate_limit.max_failures = config.rate_limit_max_failures;
  launch.server.rate_limit.window_seconds = config.rate_limit_window_seconds;
  launch.server.rate_limit.lock_seconds = config.rate_limit_lock_seconds;
  if (!web_dir.empty()) launch.server.web_dir = absolute_web_dir(web_dir);
  return launch;
}

DesktopLaunch parse_desktop_launch(int argc, char** argv) {
  std::vector<std::string> args;
  for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
  return parse_desktop_launch(args);
}

}  // namespace devcard::shell
