#include "print_service.h"

#include "json_codec.h"

namespace devcard::shell {

PrintService::PrintService(fns::kernel::Runtime& runtime, std::size_t window)
    : runtime_(runtime), window_(window) {}

fns::kernel::CommandResult PrintService::start_print() {
  if (busy_) return failure_result("print_busy", "另一个打印或 PDF 任务尚未结束");
  busy_ = true;
  const bool ok = runtime_.print_page();
  busy_ = false;
  return ok ? json_result({{"started", true}})
            : failure_result("print_failed", "无法打开系统打印面板");
}

fns::kernel::CommandResult PrintService::export_pdf(std::string_view payload) {
  if (busy_) return failure_result("print_busy", "另一个打印或 PDF 任务尚未结束");
  Json request;
  try {
    request = Json::parse(payload);
  } catch (const Json::exception& error) {
    return error_result("bad_json", error.what());
  }

  fns::kernel::FileDialogOptions options;
  options.title = "导出 PDF";
  options.save = true;
  options.default_path = std::filesystem::path(
      request.value("filename", "设备管理卡.pdf")).filename();
  options.default_extension = "pdf";
  options.filters.push_back({"PDF 文档", {"*.pdf"}});

  auto self = shared_from_this();
  busy_ = true;
  const auto accepted = runtime_.request_file_dialog(
      options, [self](const fns::kernel::FileDialogResult& result) {
        if (!result.confirmed || result.paths.empty()) {
          self->finish(true, "canceled");
          return;
        }
        self->prepare_and_export(result.paths.front());
      }, window_);
  if (!accepted) {
    busy_ = false;
    return failure_result("dialog_failed", accepted.error().detail);
  }
  return json_result({{"pending", true}});
}

void PrintService::prepare_and_export(const std::filesystem::path& path) {
  const std::string script =
      "JSON.stringify(window.__devcardPrint ? window.__devcardPrint.ready() : "
      "{error:'print bridge missing'})";
  auto self = shared_from_this();
  runtime_.eval_script(script, [self, path](const fns::kernel::EvalResult& evaluated) {
    Json layout;
    try {
      const auto parsed = Json::parse(evaluated.value);
      layout = parsed.is_string() ? Json::parse(parsed.get<std::string>()) : parsed;
    } catch (...) {
      self->finish(false, "无法准备打印布局");
      return;
    }
    if (!evaluated.ok || layout.contains("error")) {
      self->finish(false, layout.value("error", "打印布局未就绪"));
      return;
    }
    const bool started = self->runtime_.export_pdf(
        path.string(), [self](const fns::kernel::PdfExportResult& result) {
          self->finish(result.ok, result.error);
        }, self->window_);
    if (!started) self->finish(false, "无法启动 PDF 导出");
  }, window_);
}

void PrintService::finish(bool ok, const std::string& error) {
  busy_ = false;
  Json payload = {{"operation", "pdf"}, {"ok", ok}};
  if (error == "canceled") payload["canceled"] = true;
  if (!ok) payload["error"] = error.empty() ? "PDF 导出失败" : error;
  const std::string message = payload.dump();
  runtime_.eval_script(
      "window.__devcardPrint && window.__devcardPrint.done()",
      [](const fns::kernel::EvalResult&) {}, window_);
  runtime_.deliver_topic_to_window(window_, "devcard.print.result", message);
}

void register_print_commands(fns::kernel::CommandRegistry& commands,
                             std::shared_ptr<PrintService> service) {
  fns::kernel::CommandDescriptor print;
  print.name = "devcard.print.start";
  print.capability = print.name;
  print.exec_on = fns::kernel::ExecOn::Main;
  print.handler = [service](std::string_view) { return service->start_print(); };
  (void)commands.add(std::move(print));

  fns::kernel::CommandDescriptor pdf;
  pdf.name = "devcard.print.export_pdf";
  pdf.capability = pdf.name;
  pdf.exec_on = fns::kernel::ExecOn::Main;
  pdf.interactive = true;
  pdf.timeout_ms = 120000;
  pdf.handler = [service](std::string_view payload) {
    return service->export_pdf(payload);
  };
  (void)commands.add(std::move(pdf));
}

}  // namespace devcard::shell
