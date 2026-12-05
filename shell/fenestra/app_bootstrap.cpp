#include "app_bootstrap.h"

#include "print_service.h"
#include "commands_app.h"
#include "commands_shell.h"
#include "commands_update.h"
#include "devcard/product_identity.h"

namespace devcard::shell {

DesktopContext start_backend(const devcard::ServerOptions& options) {
  DesktopContext context;
  auto mutable_options = options;
  mutable_options.host = "127.0.0.1";
  mutable_options.network = false;
  context.server = devcard::start_server(mutable_options);
  return context;
}

void configure_runtime(fns::kernel::Runtime& runtime, DesktopContext& context,
                       const std::filesystem::path& data_dir,
                       const std::string& distribution) {
  auto& commands = runtime.commands();
  context.files = std::make_shared<FileTransferService>(runtime);
  context.print = std::make_shared<PrintService>(runtime, 0);
  register_file_commands(commands, context.files);
  register_print_commands(commands, context.print);
  register_shell_commands(commands);
  register_app_commands(commands, runtime);
  register_update_commands(commands, context.updates);

  // Fenestra 默认拒绝非空 capability；仅放行 DevCard 页面实际使用的命令。
  for (const char* command : {
           "devcard.files.open_excel", "devcard.files.save",
           "devcard.print.start", "devcard.print.export_pdf",
           "devcard.shell.open_data_dir", "devcard.shell.open_link",
           "devcard.app.info", "devcard.app.about", "devcard.app.quit",
           "devcard.updates.check", "devcard.updates.download",
           "devcard.updates.apply"}) {
    runtime.security().allow(command);
  }

  auto& about = runtime.about();
  fns::kernel::AboutBrand brand;
  brand.product_name = "DevCard 2";
  brand.icon_url = "/favicon-32x32.png";
  brand.copyright = "© 2026 Yuwei Lin";
  about.set_brand(brand);
  about.set_update_status([updates = context.updates] { return updates->about_status(); });
  fns::kernel::AboutExtensions extensions;
  extensions.extra_fields.push_back({"数据目录", data_dir.string()});
  extensions.extra_fields.push_back({"更新通道", context.updates->enabled() ? distribution : "未配置"});
  extensions.links.push_back({"使用手册", "https://example.invalid/devcard2/manual"});
  about.set_extensions(std::move(extensions));
}

}  // namespace devcard::shell
