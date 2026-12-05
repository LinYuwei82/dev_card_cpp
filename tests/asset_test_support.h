#pragma once

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>

#include "devcard/server.h"
#include "config.h"
#include "httplib.h"

// httplib.h 必须先于 <windows.h>：新版 Windows SDK 下先包含 windows.h 会
// 间接引入 winsock.h，随后 httplib 的 winsock2.h/ws2tcpip.h 产生结构体重定义。
#ifdef _WIN32
#include <windows.h>
#else
#include <cstdlib>
#endif

namespace devcard::test {

namespace fs = std::filesystem;

inline int failures = 0;
inline int checks = 0;

#define DEVCARD_CHECK(condition)                                               \
  do {                                                                         \
    ++devcard::test::checks;                                                   \
    if (!(condition)) {                                                        \
      std::cerr << "FAIL " << __FILE__ << ':' << __LINE__ << ": " #condition   \
                << '\n';                                                       \
      ++devcard::test::failures;                                               \
    }                                                                          \
  } while (false)

inline std::string read_bytes(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(input),
                     std::istreambuf_iterator<char>());
}

inline bool write_bytes(const fs::path& path, const std::string& bytes) {
  std::error_code error;
  fs::create_directories(path.parent_path(), error);
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  return output.good();
}

inline std::string unique_directory(const std::string& name) {
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  return (fs::temp_directory_path() /
          ("devcard-" + name + "-" + std::to_string(stamp))).string();
}

inline void set_font_dir(const fs::path& path) {
#ifdef _WIN32
  _putenv_s("DEVCARD2_FONT_DIR", path.string().c_str());
#else
  setenv("DEVCARD2_FONT_DIR", path.c_str(), 1);
#endif
}

class TempDirectory {
 public:
  explicit TempDirectory(std::string name) : path_(unique_directory(name)) {
    std::error_code error;
    fs::remove_all(path_, error);
    fs::create_directories(path_, error);
  }

  ~TempDirectory() {
    std::error_code error;
    fs::remove_all(path_, error);
  }

  TempDirectory(const TempDirectory&) = delete;
  TempDirectory& operator=(const TempDirectory&) = delete;

  const fs::path& path() const { return path_; }

 private:
  fs::path path_;
};

class TestServer {
 public:
  TestServer(fs::path data_dir, int base_port, bool network = false,
             fs::path web_dir = {}) {
    if (network && devcard::private_ipv4_addresses().empty()) {
      last_error_ = "没有可用的私有 IPv4 地址";
      return;
    }
    for (int port = 0; port <= 20; ++port) {
      devcard::ServerOptions options;
      options.data_dir = data_dir;
      options.host = network ? private_address() : "127.0.0.1";
      options.port = port == 0 ? 0 : base_port + port - 1;
      options.network = network;
      options.web_dir = web_dir;
      try {
        server_ = devcard::start_server(options);
        if (server_) {
          host_ = options.host;
          break;
        }
      } catch (const std::exception& error) {
        last_error_ = error.what();
      }
    }
  }

  bool ok() const { return server_ != nullptr; }
  const std::string& host() const { return host_; }
  int port() const { return server_ ? server_->port() : 0; }
  std::string local_token() const {
    return server_ ? server_->local_token() : std::string{};
  }
  const std::string& last_error() const { return last_error_; }

  httplib::Client client() const {
    httplib::Client client(host_, port());
    client.set_connection_timeout(5, 0);
    client.set_read_timeout(5, 0);
    client.set_keep_alive(false);
    return client;
  }

  static std::string private_address() {
    const auto addresses = devcard::private_ipv4_addresses();
    return addresses.empty() ? "127.0.0.1" : addresses.front();
  }

 private:
  std::unique_ptr<devcard::ServerHandle> server_;
  std::string host_ = "127.0.0.1";
  std::string last_error_;
};

}  // namespace devcard::test
