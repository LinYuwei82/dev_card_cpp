#include "commands_shell.h"

#include <string>
#include <string_view>

#include "fns/kernel/runtime.h"
#include "json_codec.h"
#include "shell_paths.h"

namespace devcard::shell {
namespace {

fns::kernel::CommandResult open_data_dir(std::string_view payload) {
  Json request;
  try {
    request = Json::parse(payload);
  } catch (const Json::exception& error) {
    return error_result("bad_json", error.what());
  }
  const std::string path = request.value("path", "");
  if (path.empty()) return error_result("path_required", "缺少数据目录");
  try {
    open_in_file_manager(path);
    return json_result({{"opened", true}});
  } catch (const std::exception& error) {
    return failure_result("open_failed", error.what());
  }
}

fns::kernel::CommandResult open_link(std::string_view payload) {
  Json request;
  try {
    request = Json::parse(payload);
  } catch (const Json::exception& error) {
    return error_result("bad_json", error.what());
  }
  try {
    open_external_url(request.value("url", ""));
    return json_result({{"opened", true}});
  } catch (const std::exception& error) {
    return error_result("bad_url", error.what());
  }
}

fns::kernel::CommandResult app_info(std::string_view) {
  return json_result({
      {"name", "DevCard 2"},
      {"generation", "devcard2"},
      {"version", DEVCARD_VERSION},
      {"build", DEVCARD_BUILD_STR},
  });
}

}  // namespace

void register_shell_commands(fns::kernel::CommandRegistry& commands) {
  auto add = [&](const char* name, fns::kernel::CommandHandler handler,
                 bool main_thread = false) {
    fns::kernel::CommandDescriptor descriptor;
    descriptor.name = name;
    descriptor.capability = name;
    descriptor.exec_on = main_thread ? fns::kernel::ExecOn::Main
                                     : fns::kernel::ExecOn::Worker;
    descriptor.handler = std::move(handler);
    (void)commands.add(std::move(descriptor));
  };
  add("devcard.shell.open_data_dir", open_data_dir);
  add("devcard.shell.open_link", open_link);
  add("devcard.app.info", app_info, true);
}

}  // namespace devcard::shell
