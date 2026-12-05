#include "file_transfer.h"

#include <condition_variable>
#include <deque>
#include <fstream>
#include <mutex>
#include <vector>

#include "json_codec.h"

namespace devcard::shell {
namespace {

constexpr std::size_t kMaxExcelBytes = 20 * 1024 * 1024;

std::string read_binary(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) throw std::runtime_error("无法打开文件");
  std::string data((std::istreambuf_iterator<char>(input)),
                   std::istreambuf_iterator<char>());
  if (input.bad()) throw std::runtime_error("读取文件失败");
  return data;
}

void write_binary_atomic(const std::filesystem::path& path, const std::string& data) {
  const auto parent = path.parent_path();
  const auto temporary = parent / (path.filename().string() + ".devcard2.tmp");
  {
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("无法写入目标目录");
    output.write(data.data(), static_cast<std::streamsize>(data.size()));
    output.flush();
    if (!output) throw std::runtime_error("写入文件失败");
  }
  std::filesystem::rename(temporary, path);
}

}  // namespace

struct FileTransferService::Request {
  std::string id;
  std::size_t window = fns::kernel::current_command_context().window_index.value_or(0);
  std::string filename;
  std::string title;
  std::string content;
};

class FileTransferService::IoQueue {
 public:
  IoQueue() : worker_([this] { run(); }) {}
  ~IoQueue() { shutdown(); }

  void post(std::function<void()> task) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (stopping_) return;
      tasks_.push_back(std::move(task));
    }
    ready_.notify_one();
  }

  void shutdown() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stopping_ = true;
    }
    ready_.notify_all();
    if (worker_.joinable()) worker_.join();
  }

 private:
  void run() {
    while (true) {
      std::function<void()> task;
      {
        std::unique_lock<std::mutex> lock(mutex_);
        ready_.wait(lock, [this] { return stopping_ || !tasks_.empty(); });
        if (stopping_) return;
        task = std::move(tasks_.front());
        tasks_.pop_front();
      }
      task();
    }
  }

  std::mutex mutex_;
  std::condition_variable ready_;
  std::deque<std::function<void()>> tasks_;
  bool stopping_ = false;
  std::thread worker_;
};

FileTransferService::FileTransferService(fns::kernel::Runtime& runtime)
    : runtime_(runtime), queue_(std::make_shared<IoQueue>()) {}

FileTransferService::~FileTransferService() { shutdown(); }

void FileTransferService::shutdown() { queue_->shutdown(); }

fns::kernel::CommandResult FileTransferService::save(std::string_view payload) {
  Json request;
  try {
    request = Json::parse(payload);
  } catch (const Json::exception& error) {
    return error_result("bad_json", error.what());
  }
  auto decoded = decode_base64(request.value("content_base64", ""));
  if (!decoded || decoded->empty() || decoded->size() > kMaxExcelBytes) {
    return error_result("bad_content", "文件为空、超过 20 MiB 或 Base64 无效");
  }
  auto request_state = std::make_shared<Request>();
  request_state->id = std::to_string(next_id_++);
  request_state->filename = request.value("filename", "设备台账.xlsx");
  request_state->title = request.value("title", "保存文件");
  request_state->content.assign(decoded->begin(), decoded->end());
  begin_dialog(request_state, true);
  return json_result({{"request_id", request_state->id}, {"pending", true}});
}

fns::kernel::CommandResult FileTransferService::open_excel(std::string_view payload) {
  Json request = Json::parse(payload.empty() ? "{}" : payload);
  auto request_state = std::make_shared<Request>();
  request_state->id = std::to_string(next_id_++);
  request_state->title = "导入 Excel";
  begin_dialog(request_state, false);
  return json_result({{"request_id", request_state->id}, {"pending", true}});
}

void FileTransferService::begin_dialog(std::shared_ptr<Request> request, bool save) {
  fns::kernel::FileDialogOptions options;
  options.title = request->title;
  options.save = save;
  options.default_path = std::filesystem::path(request->filename).filename();
  options.default_extension = "xlsx";
  options.filters.push_back({"Excel 工作簿", {"*.xlsx"}});
  const auto accepted = runtime_.request_file_dialog(
      options, [this, request](const fns::kernel::FileDialogResult& result) {
        on_dialog_result(request, result);
      });
  if (!accepted) {
    reply(request, false, "dialog_failed", accepted.error().detail, {});
  }
}

void FileTransferService::on_dialog_result(
    std::shared_ptr<Request> request, const fns::kernel::FileDialogResult& result) {
  if (!result.confirmed || result.paths.empty()) {
    reply(request, true, "canceled", {}, {{"canceled", true}});
    return;
  }
  request->filename = result.paths.front().string();
  queue_->post([this, request] {
    if (!request->content.empty()) write_file(request);
    else read_file(request);
  });
}

void FileTransferService::write_file(std::shared_ptr<Request> request) {
  try {
    write_binary_atomic(request->filename, request->content);
    reply(request, true, {}, {}, {{"canceled", false}, {"path", request->filename}});
  } catch (const std::exception& error) {
    reply(request, false, "write_failed", error.what(), {});
  }
}

void FileTransferService::read_file(std::shared_ptr<Request> request) {
  try {
    const auto bytes = read_binary(request->filename);
    if (bytes.size() > kMaxExcelBytes) throw std::runtime_error("文件超过 20 MiB");
    const std::vector<std::uint8_t> raw(bytes.begin(), bytes.end());
    reply(request, true, {}, {}, {
        {"canceled", false},
        {"name", std::filesystem::path(request->filename).filename().string()},
        {"content_base64", encode_base64(raw)},
    });
  } catch (const std::exception& error) {
    reply(request, false, "read_failed", error.what(), {});
  }
}

void FileTransferService::reply(std::shared_ptr<Request> request, bool ok,
                                const std::string& code, const std::string& detail,
                                const Json& data) {
  if (!request) return;
  Json payload = data;
  payload["request_id"] = request->id;
  payload["ok"] = ok;
  if (!code.empty()) payload["code"] = code;
  if (!detail.empty()) payload["detail"] = detail;
  runtime_.deliver_topic_to_window(request->window, "devcard.file.result", payload.dump());
}

void register_file_commands(fns::kernel::CommandRegistry& commands,
                            std::shared_ptr<FileTransferService> service) {
  auto add = [&](const char* name, bool save) {
    fns::kernel::CommandDescriptor descriptor;
    descriptor.name = name;
    descriptor.capability = name;
    descriptor.exec_on = fns::kernel::ExecOn::Main;
    descriptor.interactive = true;
    descriptor.handler = [service, save](std::string_view payload) {
      return save ? service->save(payload) : service->open_excel(payload);
    };
    (void)commands.add(std::move(descriptor));
  };
  add("devcard.files.save", true);
  add("devcard.files.open_excel", false);
}

}  // namespace devcard::shell
