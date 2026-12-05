#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace devcard {

std::filesystem::path default_data_dir();

// 可执行文件所在目录：配置文件、随包字体都相对它解析，不依赖当前工作目录。
std::filesystem::path executable_dir();

// 随包分发的子集字体目录（frontend/public/fonts 在打包时复制到 Resources/fonts；
// Windows 放在 exe 旁 fonts/）。可用 DEVCARD2_FONT_DIR 覆盖。
std::filesystem::path default_font_dir();

// 登录与改密的失败限流。只管这两条接口，不做全局限流：
// 局域网里先被打死的是静态页与轮询，全局限流会连带把正常界面拖垮。
struct RateLimitOptions {
  bool enabled = true;
  int max_failures = 5;      // 同键连续失败次数阈值，达到即锁
  int window_seconds = 300;  // 计数窗口，超出窗口重新计数
  int lock_seconds = 60;     // 锁定时长，期间一律 429
};

struct ServerOptions {
  std::filesystem::path data_dir;
  std::string host = "127.0.0.1";
  // 桌面本地模式默认 0：绑定回环后由 httplib 回读实际端口并交给 WebView。
  // 网络版仍由 CLI/配置给出固定端口（默认 18080）。
  int port = 0;
  // --server 网络模式：允许内网来源、不注入本地自动登录令牌、
  // Host 白名单加入本机私有 IP 与 allowed_hosts。
  bool network = false;
  std::vector<std::string> allowed_hosts;
  RateLimitOptions rate_limit;
  // 开发态前端目录：非空时不使用编译期内嵌资源，每次请求直读磁盘。
  // 改页面/样式/脚本后刷新即可生效，不必重新 cmake --build。
  std::filesystem::path web_dir;
  // 桌面壳传入固定版本的 Fenestra IPC 客户端；非空时注入 index 并提供
  // /fns-ipc.js。服务端本身不依赖 Fenestra 头文件。
  std::string desktop_ipc_client_js;
};

class ServerHandle {
 public:
  ServerHandle();
  ~ServerHandle();

  ServerHandle(const ServerHandle&) = delete;
  ServerHandle& operator=(const ServerHandle&) = delete;

  int port() const { return port_; }

  // 进程级一次性本地会话令牌：壳通过页面注入的 meta 换取会话。
  const std::string& local_token() const;

 private:
  friend std::unique_ptr<ServerHandle> start_server(const ServerOptions&);

  struct Impl;
  std::unique_ptr<Impl> impl_;
  int port_ = 0;
};

std::unique_ptr<ServerHandle> start_server(const ServerOptions& options);

// 错误码 → HTTP 状态码的唯一来源。路由里 throw AppError(code, ...) 的 code
// 必须在这张表里有对应项；缺了会落 500，把本该 4xx 的用户错误报成服务端错误。
bool http_status_known(std::string_view code);
// 未登记时返回 500（并应由「清单与表一致」的测试提前拦下）。
int http_status_for(std::string_view code);
// 路由实际会抛出的错误码清单（服务启动阶段的错误码不在其中）。
const std::vector<std::string>& route_error_codes();
// 映射表里登记的全部错误码（用于反向检查：表里不许有孤儿项）。
const std::vector<std::string>& mapped_error_codes();

}  // namespace devcard
