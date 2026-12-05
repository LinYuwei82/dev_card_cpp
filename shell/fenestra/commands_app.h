#pragma once

#include "fns/kernel/command.h"
#include "fns/kernel/runtime.h"

namespace devcard::shell {

void register_app_commands(fns::kernel::CommandRegistry& commands,
                           fns::kernel::Runtime& runtime);

}  // namespace devcard::shell
