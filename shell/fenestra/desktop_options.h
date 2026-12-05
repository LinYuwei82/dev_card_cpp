#pragma once

#include <string>
#include <vector>

#include "devcard/server.h"

namespace devcard::shell {

struct DesktopLaunch {
  devcard::ServerOptions server;
  std::string distribution = "dev";
};

// Parses only desktop-supported overrides. Unknown arguments are rejected
// instead of silently changing network/data behavior.
DesktopLaunch parse_desktop_launch(int argc, char** argv);
DesktopLaunch parse_desktop_launch(const std::vector<std::string>& args);

}  // namespace devcard::shell
