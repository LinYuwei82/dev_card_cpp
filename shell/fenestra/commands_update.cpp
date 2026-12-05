#include "commands_update.h"

#include <utility>

namespace devcard::shell {

void register_update_commands(fns::kernel::CommandRegistry& commands,
                              std::shared_ptr<UpdateService> service) {
  auto add = [&](const char* name, auto method) {
    fns::kernel::CommandDescriptor descriptor;
    descriptor.name = name;
    descriptor.capability = name;
    descriptor.exec_on = fns::kernel::ExecOn::Worker;
    descriptor.timeout_ms = 120000;
    descriptor.handler = [service, method](std::string_view) {
      return (service.get()->*method)();
    };
    (void)commands.add(std::move(descriptor));
  };
  add("devcard.updates.check", &UpdateService::check_now);
  add("devcard.updates.download", &UpdateService::start_download);
  add("devcard.updates.apply", &UpdateService::apply_downloaded);
}

}  // namespace devcard::shell
