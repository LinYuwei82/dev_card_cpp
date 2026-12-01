// Windows 壳「打开 / 保存文件」异步通道。
//
// 页面（web/js/native_io.js）每次调用生成 request_id，经壳桥发来
// {action:"nativeIo", request_id, op, payload}。本文件只做三件事：
//   1. 在 UI 线程弹系统对话框（系统要求模态，不能移出 UI 线程）；
//   2. 把整文件读写、base64 编解码、临时文件搬运丢进固定线程池；
//   3. 工作线程完成后经 PostMessageW 回到 UI 线程，用 PostWebMessageAsJson
//      把结果帧推回页面，前端按 request_id 匹配 Promise。
//
// 同一文件路径的读写共用串行 key，不会并行抢；cancel 只把请求标记作废，
// 工作线程完成时 finish() 返回空，结果不再回推。
// 兼容 1.4.x 旧前端：仍保留同步的 SaveFileFromBridge（旧服务端内嵌旧页面时使用）。
#include "save_file.h"

#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <wrl.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../common/native_io_ipc.h"
#include "downloads.h"
#include "shell_state.h"

using Microsoft::WRL::ComPtr;

namespace devcard {
namespace win {

namespace {

using NativeIoRequest = devcard::shell::NativeIoRequest;
using NativeIoRegistry = devcard::shell::NativeIoRequestRegistry;
using NativeIoRunner = devcard::shell::SerialTaskRunner;

NativeIoRegistry& NativeIoRegistryInstance() {
  static NativeIoRegistry registry;
  return registry;
}

NativeIoRunner& NativeIoRunnerInstance() {
  static NativeIoRunner runner(2);
  return runner;
}

struct NativeIoResultPayload {
  std::string json;
};

int Base64Value(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

// 标准 base64（页面用 btoa，带 '=' padding）；容忍换行与空白。
bool DecodeBase64(const std::string& text, std::vector<unsigned char>* out) {
  out->clear();
  out->reserve(text.size() * 3 / 4 + 3);
  std::uint32_t value = 0;
  int bits = 0;
  bool padded = false;
  for (const char c : text) {
    if (c == '\n' || c == '\r' || c == ' ' || c == '\t') continue;
    if (c == '=') {
      padded = true;
      continue;
    }
    if (padded) return false;  // padding 之后不能再有数据
    const int digit = Base64Value(c);
    if (digit < 0) return false;
    value = (value << 6) | static_cast<std::uint32_t>(digit);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out->push_back(static_cast<unsigned char>((value >> bits) & 0xFF));
    }
  }
  return true;
}

// 标准 base64 编码（带 '=' padding）；整文件读取后在 worker 里调用。
std::string EncodeBase64(const unsigned char* data, std::size_t size) {
  static const char kAlphabet[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve((size + 2) / 3 * 4);
  std::size_t i = 0;
  for (; i + 2 < size; i += 3) {
    const std::uint32_t chunk = (static_cast<std::uint32_t>(data[i]) << 16) |
                                (static_cast<std::uint32_t>(data[i + 1]) << 8) |
                                static_cast<std::uint32_t>(data[i + 2]);
    out.push_back(kAlphabet[(chunk >> 18) & 0x3F]);
    out.push_back(kAlphabet[(chunk >> 12) & 0x3F]);
    out.push_back(kAlphabet[(chunk >> 6) & 0x3F]);
    out.push_back(kAlphabet[chunk & 0x3F]);
  }
  const std::size_t remain = size - i;
  if (remain == 1) {
    const std::uint32_t chunk = static_cast<std::uint32_t>(data[i]) << 16;
    out.push_back(kAlphabet[(chunk >> 18) & 0x3F]);
    out.push_back(kAlphabet[(chunk >> 12) & 0x3F]);
    out.push_back('=');
    out.push_back('=');
  } else if (remain == 2) {
    const std::uint32_t chunk = (static_cast<std::uint32_t>(data[i]) << 16) |
                                (static_cast<std::uint32_t>(data[i + 1]) << 8);
    out.push_back(kAlphabet[(chunk >> 18) & 0x3F]);
    out.push_back(kAlphabet[(chunk >> 12) & 0x3F]);
    out.push_back(kAlphabet[(chunk >> 6) & 0x3F]);
    out.push_back('=');
  }
  return out;
}

std::wstring LowerExtension(const std::filesystem::path& path) {
  std::wstring ext = path.extension().wstring();
  for (wchar_t& c : ext) {
    if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
  }
  return ext;
}

// 按扩展名给保存对话框配筛选器；默认扩展名供用户没写后缀时自动补全。
void ConfigureSaveFilters(IFileSaveDialog* dialog, const std::wstring& ext) {
  if (ext == L".xlsx") {
    const COMDLG_FILTERSPEC types[] = {{L"Excel 工作簿 (*.xlsx)", L"*.xlsx"}};
    dialog->SetFileTypes(1, types);
    dialog->SetDefaultExtension(L"xlsx");
  } else if (ext == L".pdf") {
    const COMDLG_FILTERSPEC types[] = {{L"PDF 文件 (*.pdf)", L"*.pdf"}};
    dialog->SetFileTypes(1, types);
    dialog->SetDefaultExtension(L"pdf");
  } else {
    const COMDLG_FILTERSPEC types[] = {{L"所有文件 (*.*)", L"*.*"}};
    dialog->SetFileTypes(1, types);
    if (ext.size() > 1) dialog->SetDefaultExtension(ext.c_str() + 1);
  }
}

void SetDownloadsFolder(IFileDialog* dialog) {
  const std::filesystem::path dir = DownloadsDir();
  std::error_code ec;
  if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return;
  ComPtr<IShellItem> folder;
  if (SUCCEEDED(SHCreateItemFromParsingName(dir.c_str(), nullptr, IID_PPV_ARGS(&folder))) &&
      folder) {
    dialog->SetFolder(folder.Get());
  }
}

bool PickSavePath(const std::filesystem::path& suggested, const std::wstring& title,
                  std::filesystem::path* out, std::wstring* error) {
  ComPtr<IFileSaveDialog> dialog;
  const HRESULT created =
      CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER,
                       IID_PPV_ARGS(&dialog));
  if (FAILED(created)) {
    *error = L"保存对话框创建失败（" + HResultText(created) + L"）";
    return false;
  }
  DWORD options = 0;
  if (SUCCEEDED(dialog->GetOptions(&options))) {
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT);
  }
  dialog->SetTitle(title.c_str());
  const std::wstring ext = LowerExtension(suggested);
  ConfigureSaveFilters(dialog.Get(), ext);
  dialog->SetFileName(suggested.filename().c_str());
  // 默认目录与浏览器下载一致：用户的「下载」文件夹。
  SetDownloadsFolder(dialog.Get());

  const HRESULT shown = dialog->Show(g.hwnd);
  if (shown == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
    error->clear();  // 取消不是错误
    return false;
  }
  if (FAILED(shown)) {
    *error = L"保存对话框打不开（" + HResultText(shown) + L"）";
    return false;
  }
  ComPtr<IShellItem> item;
  if (FAILED(dialog->GetResult(&item)) || !item) {
    *error = L"保存对话框没有返回路径";
    return false;
  }
  PWSTR raw = nullptr;
  if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)) || !raw) {
    *error = L"保存路径无法解析为文件系统路径";
    return false;
  }
  *out = std::filesystem::path(raw);
  CoTaskMemFree(raw);
  return true;
}

bool PickOpenPath(const std::string& filter_name, const std::string& filter_spec,
                  std::filesystem::path* out, std::wstring* error) {
  ComPtr<IFileOpenDialog> dialog;
  const HRESULT created =
      CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                       IID_PPV_ARGS(&dialog));
  if (FAILED(created)) {
    *error = L"打开对话框创建失败（" + HResultText(created) + L"）";
    return false;
  }
  DWORD options = 0;
  if (SUCCEEDED(dialog->GetOptions(&options))) {
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST |
                       FOS_PATHMUSTEXIST);
  }
  dialog->SetTitle(L"选择要导入的文件");
  const std::wstring name = Widen(filter_name.empty() ? "文件" : filter_name);
  const std::wstring spec = Widen(filter_spec.empty() ? "*.*" : filter_spec);
  const COMDLG_FILTERSPEC types[] = {{name.c_str(), spec.c_str()}};
  dialog->SetFileTypes(1, types);
  SetDownloadsFolder(dialog.Get());

  const HRESULT shown = dialog->Show(g.hwnd);
  if (shown == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
    error->clear();  // 取消不是错误
    return false;
  }
  if (FAILED(shown)) {
    *error = L"打开对话框打不开（" + HResultText(shown) + L"）";
    return false;
  }
  ComPtr<IShellItem> item;
  if (FAILED(dialog->GetResult(&item)) || !item) {
    *error = L"打开对话框没有返回路径";
    return false;
  }
  PWSTR raw = nullptr;
  if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)) || !raw) {
    *error = L"文件路径无法解析为文件系统路径";
    return false;
  }
  *out = std::filesystem::path(raw);
  CoTaskMemFree(raw);
  return true;
}

// 先写同目录临时文件再改名替换：中途失败不会留下半个 xlsx。
bool WriteAtomically(const std::filesystem::path& target,
                     const std::vector<unsigned char>& bytes,
                     std::wstring* error) {
  std::filesystem::path temp = target;
  temp += L".devcard-" + std::to_wstring(GetCurrentProcessId()) + L".tmp";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) {
      *error = L"无法创建目标文件（目录不可写或路径过长）";
      return false;
    }
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    out.flush();
    if (!out) {
      out.close();
      std::error_code ec;
      std::filesystem::remove(temp, ec);
      *error = L"写入文件失败（磁盘空间或权限不足）";
      return false;
    }
  }
  if (!MoveFileExW(temp.c_str(), target.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    const DWORD code = GetLastError();
    std::error_code ec;
    std::filesystem::remove(temp, ec);
    *error = L"无法写入目标文件（" + HResultText(HRESULT_FROM_WIN32(code)) + L"）";
    return false;
  }
  return true;
}

enum class FileReadError { none, read_failed, file_too_large };

struct FileReadResult {
  std::vector<unsigned char> bytes;
  FileReadError error = FileReadError::none;
};

// 读整个文件（导入上限 100MB）。空文件是合法的，不能和读取失败混为一谈。
FileReadResult ReadWholeFile(const std::filesystem::path& path) {
  FileReadResult result;
  HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    result.error = FileReadError::read_failed;
    return result;
  }
  LARGE_INTEGER size{};
  if (!GetFileSizeEx(handle, &size)) {
    CloseHandle(handle);
    result.error = FileReadError::read_failed;
    return result;
  }
  if (size.QuadPart > 100LL * 1024 * 1024) {
    CloseHandle(handle);
    result.error = FileReadError::file_too_large;
    return result;
  }
  result.bytes.resize(static_cast<std::size_t>(size.QuadPart));
  if (size.QuadPart > 0) {
    DWORD read = 0;
    if (!ReadFile(handle, result.bytes.data(),
                  static_cast<DWORD>(result.bytes.size()), &read, nullptr) ||
        static_cast<LONGLONG>(read) != size.QuadPart) {
      CloseHandle(handle);
      result.bytes.clear();
      result.error = FileReadError::read_failed;
      return result;
    }
  }
  CloseHandle(handle);
  return result;
}

// 同一文件的读写共用一个串行 key；Windows 路径大小写不敏感，先折叠。
std::string NormalizeResourceKey(const std::filesystem::path& path) {
  std::string key = Narrow(path.wstring());
  for (char& ch : key) {
    const unsigned char c = static_cast<unsigned char>(ch);
    if (c >= 'A' && c <= 'Z') ch = static_cast<char>(c - 'A' + 'a');
  }
  return key;
}

double ElapsedMs(std::chrono::steady_clock::time_point from,
                 std::chrono::steady_clock::time_point to) {
  return std::chrono::duration<double, std::milli>(to - from).count();
}

nlohmann::json MakeFrame(const std::string& request_id, const std::string& op,
                         const char* status, const char* code,
                         const std::string& message, nlohmann::json payload,
                         double queue_ms, double io_ms) {
  nlohmann::json frame = {
      {"event", devcard::shell::kNativeIoEvent},
      {"request_id", request_id},
      {"op", op},
      {"status", status},
      {"code", code},
  };
  frame["timing"] = {{"queue_ms", queue_ms}, {"io_ms", io_ms}};
  if (!message.empty()) frame["message"] = message;
  if (!payload.is_null()) frame["payload"] = std::move(payload);
  return frame;
}

// 工作线程只做 UTF-8 序列化与 PostMessage；WebView2（STA）调用留在 UI 线程。
void PostNativeIoJson(HWND hwnd, const std::string& json) {
  auto* payload = new NativeIoResultPayload{json};
  if (!hwnd || !PostMessageW(hwnd, kNativeIoResultMessage, 0,
                             reinterpret_cast<LPARAM>(payload))) {
    delete payload;
  }
}

void PushFrame(HWND hwnd, nlohmann::json frame) {
  PostNativeIoJson(hwnd, frame.dump());
}

// finish() 内部做「取消 / 完成」的原子判定；返回空表示结果必须丢弃。
void FinishNativeIo(HWND hwnd, const std::shared_ptr<NativeIoRequest>& request,
                    const char* status, const char* code,
                    const std::string& message = {},
                    nlohmann::json payload = nlohmann::json::object(),
                    double queue_ms = 0, double io_ms = 0) {
  if (!NativeIoRegistryInstance().finish(request->id)) return;
  PushFrame(hwnd, MakeFrame(request->id, request->op, status, code, message,
                            std::move(payload), queue_ms, io_ms));
}

void FinishNativeIoError(HWND hwnd, const std::shared_ptr<NativeIoRequest>& request,
                         const char* code, const std::string& message) {
  FinishNativeIo(hwnd, request, devcard::shell::kNativeIoStatusError, code, message);
}

void FinishNativeIoCancel(HWND hwnd, const std::shared_ptr<NativeIoRequest>& request) {
  FinishNativeIo(hwnd, request, devcard::shell::kNativeIoStatusCanceled,
                 devcard::shell::kNativeIoCodeUserCancel);
}

// 登记失败（空/重复 ID）时没有 request 对象，直接按原 ID 回错误帧。
void RejectUnregistered(HWND hwnd, const std::string& request_id, const std::string& op,
                        const char* code, const std::string& message) {
  PushFrame(hwnd, MakeFrame(request_id, op, devcard::shell::kNativeIoStatusError, code,
                            message, nlohmann::json::object(), 0, 0));
}

// 旧版前端的同步结果回传（window.__devcardSaveResult）。
void FinishSave(const char* status, const std::string& path,
                const std::string& message) {
  nlohmann::json payload;
  payload["status"] = status;
  if (!path.empty()) payload["path"] = path;
  if (!message.empty()) payload["message"] = message;
  const std::wstring script =
      L"window.__devcardSaveResult && window.__devcardSaveResult(" +
      Widen(payload.dump()) + L");";
  if (g.webview) {
    g.webview->ExecuteScript(script.c_str(), nullptr);
  }
}

}  // namespace

bool HandleNativeIoResultMessage(LPARAM lparam) {
  std::unique_ptr<NativeIoResultPayload> payload(
      reinterpret_cast<NativeIoResultPayload*>(lparam));
  if (!payload) return true;
  if (g.webview) {
    const std::wstring json = Widen(payload->json);
    g.webview->PostWebMessageAsJson(json.c_str());
  }
  return true;
}

void ShutdownNativeIo() { NativeIoRegistryInstance().clear(); }

void StartSaveFileRequest(const std::string& request_id, const std::string& filename,
                          const std::string& title,
                          const std::string& content_base64) {
  const HWND hwnd = g.hwnd;
  if (request_id.empty()) {
    RejectUnregistered(hwnd, request_id, "saveFile",
                       devcard::shell::kNativeIoCodeInvalidRequest, "缺少 request_id");
    return;
  }
  auto request = NativeIoRegistryInstance().begin(request_id, "saveFile");
  if (!request) {
    RejectUnregistered(hwnd, request_id, "saveFile",
                       devcard::shell::kNativeIoCodeInvalidRequest, "request_id 重复或已失效");
    return;
  }
  if (filename.empty()) {
    FinishNativeIoError(hwnd, request, devcard::shell::kNativeIoCodeInvalidRequest,
                        "缺少文件名");
    return;
  }
  if (content_base64.empty()) {
    FinishNativeIoError(hwnd, request, devcard::shell::kNativeIoCodeDecodeFailed,
                        "导出内容为空");
    return;
  }

  // 对话框只用到文件名；base64 解码与写盘都在线程池里做。
  std::filesystem::path suggested = std::filesystem::path(Widen(filename)).filename();
  if (suggested.empty()) suggested = L"设备台账.xlsx";
  const std::wstring dialog_title = title.empty() ? L"保存文件" : Widen(title);
  std::filesystem::path target;
  std::wstring error;
  if (!PickSavePath(suggested, dialog_title, &target, &error)) {
    if (error.empty()) {
      FinishNativeIoCancel(hwnd, request);
    } else {
      FinishNativeIoError(hwnd, request, devcard::shell::kNativeIoCodeInternal,
                          Narrow(error));
    }
    return;
  }

  const std::string key = NormalizeResourceKey(target);
  const auto queued_at = std::chrono::steady_clock::now();
  NativeIoRunnerInstance().post(key, [request, target, content_base64, queued_at, hwnd] {
    if (!NativeIoRegistryInstance().is_live(request->id)) {
      NativeIoRegistryInstance().finish(request->id);
      return;
    }
    const auto started_at = std::chrono::steady_clock::now();
    std::vector<unsigned char> bytes;
    if (content_base64.empty() || !DecodeBase64(content_base64, &bytes) ||
        bytes.empty()) {
      FinishNativeIoError(hwnd, request, devcard::shell::kNativeIoCodeDecodeFailed,
                          "导出内容不是合法的 base64");
      return;
    }
    std::wstring write_error;
    if (!WriteAtomically(target, bytes, &write_error)) {
      FinishNativeIoError(hwnd, request, devcard::shell::kNativeIoCodeWriteFailed,
                          Narrow(write_error));
      return;
    }
    FinishNativeIo(hwnd, request, devcard::shell::kNativeIoStatusOk,
                   devcard::shell::kNativeIoCodeOk, "",
                   nlohmann::json{{"bytes", bytes.size()}},
                   ElapsedMs(queued_at, started_at),
                   ElapsedMs(started_at, std::chrono::steady_clock::now()));
  });
}

void StartOpenFileRequest(const std::string& request_id, const std::string& filter_name,
                          const std::string& filter_spec) {
  const HWND hwnd = g.hwnd;
  if (request_id.empty()) {
    RejectUnregistered(hwnd, request_id, "openFile",
                       devcard::shell::kNativeIoCodeInvalidRequest, "缺少 request_id");
    return;
  }
  auto request = NativeIoRegistryInstance().begin(request_id, "openFile");
  if (!request) {
    RejectUnregistered(hwnd, request_id, "openFile",
                       devcard::shell::kNativeIoCodeInvalidRequest, "request_id 重复或已失效");
    return;
  }

  std::filesystem::path source;
  std::wstring error;
  if (!PickOpenPath(filter_name, filter_spec, &source, &error)) {
    if (error.empty()) {
      FinishNativeIoCancel(hwnd, request);
    } else {
      FinishNativeIoError(hwnd, request, devcard::shell::kNativeIoCodeInternal,
                          Narrow(error));
    }
    return;
  }

  const std::string key = NormalizeResourceKey(source);
  const auto queued_at = std::chrono::steady_clock::now();
  NativeIoRunnerInstance().post(key, [request, source, queued_at, hwnd] {
    if (!NativeIoRegistryInstance().is_live(request->id)) {
      NativeIoRegistryInstance().finish(request->id);
      return;
    }
    const auto started_at = std::chrono::steady_clock::now();
    FileReadResult read = ReadWholeFile(source);
    if (read.error == FileReadError::file_too_large) {
      FinishNativeIoError(hwnd, request, devcard::shell::kNativeIoCodeFileTooLarge,
                          "文件超过 100MB 上限");
      return;
    }
    if (read.error != FileReadError::none) {
      FinishNativeIoError(hwnd, request, devcard::shell::kNativeIoCodeReadFailed,
                          "读取文件失败");
      return;
    }
    std::wstring filename = source.filename().wstring();
    if (filename.empty()) filename = L"import.xlsx";
    nlohmann::json out = {
        {"name", Narrow(filename)},
        {"base64", EncodeBase64(read.bytes.data(), read.bytes.size())},
        {"size", read.bytes.size()},
    };
    FinishNativeIo(hwnd, request, devcard::shell::kNativeIoStatusOk,
                   devcard::shell::kNativeIoCodeOk, "", std::move(out),
                   ElapsedMs(queued_at, started_at),
                   ElapsedMs(started_at, std::chrono::steady_clock::now()));
  });
}

bool CancelNativeIoRequest(const std::string& request_id) {
  return NativeIoRegistryInstance().cancel(request_id);
}

void FailNativeIoRequest(const std::string& request_id, const std::string& op,
                         const char* code, const std::string& message) {
  RejectUnregistered(g.hwnd, request_id, op, code, message);
}

// 兼容 1.4.x 旧前端：同步保存通道。新前端不会调用，耗时 IO 仍走上面的线程池。
void SaveFileFromBridge(const std::string& filename, const std::string& title,
                        const std::string& content_base64) {
  std::vector<unsigned char> bytes;
  if (content_base64.empty() || !DecodeBase64(content_base64, &bytes) ||
      bytes.empty()) {
    FinishSave("error", std::string(), "导出内容为空或无法解码");
    return;
  }

  std::filesystem::path suggested =
      filename.empty() ? std::filesystem::path(L"设备台账.xlsx")
                       : std::filesystem::path(Widen(filename));
  suggested = suggested.filename();
  if (suggested.empty()) suggested = L"设备台账.xlsx";

  const std::wstring dialog_title = title.empty() ? L"保存文件" : Widen(title);
  std::filesystem::path target;
  std::wstring error;
  if (!PickSavePath(suggested, dialog_title, &target, &error)) {
    if (error.empty()) {
      FinishSave("cancel", std::string(), std::string());
    } else {
      FinishSave("error", std::string(), Narrow(error));
    }
    return;
  }
  if (!WriteAtomically(target, bytes, &error)) {
    FinishSave("error", Narrow(target.wstring()), Narrow(error));
    return;
  }
  FinishSave("ok", Narrow(target.wstring()), std::string());
}

}  // namespace win
}  // namespace devcard
