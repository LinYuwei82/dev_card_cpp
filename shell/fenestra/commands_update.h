#pragma once

#include <memory>

#include "fns/kernel/command.h"
#include "update_service.h"

namespace devcard::shell {

void register_update_commands(fns::kernel::CommandRegistry& commands,
                              std::shared_ptr<UpdateService> service);

}  // namespace devcard::shell
