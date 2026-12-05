#pragma once

#include "fns/kernel/command.h"

namespace devcard::shell {

void register_shell_commands(fns::kernel::CommandRegistry& commands);

}  // namespace devcard::shell
