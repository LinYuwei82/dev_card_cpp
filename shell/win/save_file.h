// Windows 壳「打开 / 保存文件」异步通道。
//
// 页面发 {action:"nativeIo", request_id, op, payload}；对话框仍在 UI 线程弹，
// 整文件读写 / base64 编解码在固定线程池完成，结果帧经 PostWebMessageAsJson
// 按 request_id 回推（前端 web/js/native_io.js）。串行与取消语义见
// shell/common/native_io_ipc.h 与 docs/改造技术方案.md §4.4.1。
#pragma once

#include <windows.h>

#include <string>

namespace devcard {
namespace win {

// 工作线程回传结果帧的自定义消息：主窗口过程收到后调用
// HandleNativeIoResultMessage，在 UI 线程执行 WebView2 调用。
constexpr UINT kNativeIoResultMessage = WM_APP + 10;

// 在 UI 线程把结果 JSON 推给页面；返回 true 表示消息已消费。
bool HandleNativeIoResultMessage(LPARAM lparam);

// 关窗时作废全部在途请求：工作线程完成时不再回推结果。
void ShutdownNativeIo();

// saveFile：filename/title/content_base64 均为 UTF-8；content 为整文件 base64。
void StartSaveFileRequest(const std::string& request_id, const std::string& filename,
                          const std::string& title,
                          const std::string& content_base64);

// openFile：filter_name/filter_spec 为 UTF-8（如 "Excel 文件" / "*.xlsx"）。
void StartOpenFileRequest(const std::string& request_id,
                          const std::string& filter_name,
                          const std::string& filter_spec);

// 标记 request_id 作废；返回 false 表示请求已结束或不存在。
bool CancelNativeIoRequest(const std::string& request_id);

// 未识别/参数非法时直接按原 request_id 回错误帧（不登记任务）。
void FailNativeIoRequest(const std::string& request_id, const std::string& op,
                         const char* code, const std::string& message);

// 兼容 1.4.x 旧前端（服务端内嵌页面可独立更新）：同步保存通道。
void SaveFileFromBridge(const std::string& filename, const std::string& title,
                        const std::string& content_base64);

}  // namespace win
}  // namespace devcard
