#include <cstdio>
#include <exception>
#include <string>

#include "app_bootstrap.h"
#include "desktop_options.h"
#include "devcard/product_identity.h"
#include "fns/frontend/ipc_client.h"
#include "fns/kernel/platform.h"
#include "update_service.h"

namespace {

std::unique_ptr<fns::kernel::Platform> make_platform() {
#if defined(__APPLE__)
  return fns::kernel::make_cocoa_platform();
#elif defined(_WIN32)
  return fns::kernel::make_win32_platform();
#else
  return fns::kernel::make_x11_platform();
#endif
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const auto launch = devcard::shell::parse_desktop_launch(argc, argv);
    const auto& options = launch.server;
    auto desktop_options = options;
    desktop_options.desktop_ipc_client_js = fns::frontend::kIpcClientJs;
    auto backend = devcard::shell::start_backend(desktop_options);
    const auto update_settings = devcard::shell::read_update_settings(
        options.data_dir, launch.distribution, DEVCARD_VERSION);
    backend.updates = std::make_shared<devcard::shell::UpdateService>(update_settings);

    fns::kernel::RuntimeConfig config;
    config.window.title = "DevCard 2 · 设备管理卡";
    config.window.width = 1360;
    config.window.height = 860;
    config.start_url = "http://127.0.0.1:" + std::to_string(backend.server->port()) + "/";
    config.app_id = std::string(devcard::product::kMacBundleId);
    config.single_instance_id = std::string(devcard::product::kInstanceLockName) + "-ui";
    config.exit_on_last_window_closed = true;
    config.crash_app_id = std::string(devcard::product::kGeneration);
    config.crash_app_version = DEVCARD_VERSION;
    config.about.app_version = DEVCARD_VERSION;
    config.about.build_number = DEVCARD_BUILD_STR;
    config.about.diagnostics_path = options.data_dir / "logs";

    fns::kernel::Runtime runtime(config, make_platform());
    if (!runtime.initialize()) {
      std::fprintf(stderr, "DevCard 2: 桌面窗口初始化失败\n");
      return 1;
    }
    devcard::shell::configure_runtime(
        runtime, backend, options.data_dir, launch.distribution);
    return runtime.run();
  } catch (const std::exception& error) {
    std::fprintf(stderr, "DevCard 2 启动失败: %s\n", error.what());
    return 1;
  }
}
