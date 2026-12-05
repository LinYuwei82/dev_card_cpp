#include "commands_app.h"

#include "json_codec.h"

namespace devcard::shell {

void register_app_commands(fns::kernel::CommandRegistry& commands,
                           fns::kernel::Runtime& runtime) {
  fns::kernel::CommandDescriptor about;
  about.name = "devcard.app.about";
  about.capability = about.name;
  about.exec_on = fns::kernel::ExecOn::Main;
  about.handler = [&runtime](std::string_view) {
    return runtime.show_about_window()
        ? json_result({{"opened", true}})
        : failure_result("about_failed", "无法打开关于窗口");
  };
  (void)commands.add(std::move(about));

  fns::kernel::CommandDescriptor quit;
  quit.name = "devcard.app.quit";
  quit.capability = quit.name;
  quit.exec_on = fns::kernel::ExecOn::Main;
  quit.handler = [&runtime](std::string_view) {
    runtime.quit();
    return json_result({{"quitting", true}});
  };
  (void)commands.add(std::move(quit));
}

}  // namespace devcard::shell
