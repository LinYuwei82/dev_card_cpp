#pragma once

#include <cstddef>
#include <memory>
#include <string>

#include "fns/kernel/runtime.h"

namespace devcard::shell {

class PrintService : public std::enable_shared_from_this<PrintService> {
 public:
  PrintService(fns::kernel::Runtime& runtime, std::size_t window);

  fns::kernel::CommandResult start_print();
  fns::kernel::CommandResult export_pdf(std::string_view payload);

 private:
  void prepare_and_export(const std::filesystem::path& path);
  void finish(bool ok, const std::string& error);

  fns::kernel::Runtime& runtime_;
  std::size_t window_;
  bool busy_ = false;
};

void register_print_commands(fns::kernel::CommandRegistry& commands,
                            std::shared_ptr<PrintService> service);

}  // namespace devcard::shell
