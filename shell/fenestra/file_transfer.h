#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

#include "fns/kernel/command.h"
#include "fns/kernel/runtime.h"
#include "json_codec.h"

namespace devcard::shell {

// One request-scoped transfer: dialog -> worker IO -> directed event.
// No detached thread outlives the process; AppBootstrap owns the pool.
class FileTransferService : public std::enable_shared_from_this<FileTransferService> {
 public:
  explicit FileTransferService(fns::kernel::Runtime& runtime);
  ~FileTransferService();

  fns::kernel::CommandResult save(std::string_view payload);
  fns::kernel::CommandResult open_excel(std::string_view payload);
  void shutdown();

 private:
  struct Request;
  class IoQueue;

  void begin_dialog(std::shared_ptr<Request> request, bool save);
  void on_dialog_result(std::shared_ptr<Request> request,
                        const fns::kernel::FileDialogResult& result);
  void write_file(std::shared_ptr<Request> request);
  void read_file(std::shared_ptr<Request> request);
  void reply(std::shared_ptr<Request> request, bool ok, const std::string& code,
             const std::string& detail, const Json& data);

  fns::kernel::Runtime& runtime_;
  std::atomic<std::uint64_t> next_id_{1};
  std::shared_ptr<IoQueue> queue_;
};

void register_file_commands(fns::kernel::CommandRegistry& commands,
                            std::shared_ptr<FileTransferService> service);

}  // namespace devcard::shell
