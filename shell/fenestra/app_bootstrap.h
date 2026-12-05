#pragma once

#include <memory>

#include "fns/kernel/app.h"
#include "devcard/server.h"
#include "file_transfer.h"
#include "print_service.h"
#include "update_service.h"

namespace devcard::shell {

struct DesktopContext {
  std::unique_ptr<devcard::ServerHandle> server;
  std::shared_ptr<FileTransferService> files;
  std::shared_ptr<PrintService> print;
  std::shared_ptr<UpdateService> updates;
};

// Builds runtime configuration and registers commands. Kept separate from
// main so process arguments and platform selection stay tiny and testable.
DesktopContext start_backend(const devcard::ServerOptions& options);
void configure_runtime(fns::kernel::Runtime& runtime, DesktopContext& context,
                       const std::filesystem::path& data_dir,
                       const std::string& distribution);

}  // namespace devcard::shell
