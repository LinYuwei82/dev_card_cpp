#pragma once

// devcard_core_tests 跨翻译单元共享的断言计数与临时目录夹具。
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "devcard/backup.h"
#include "devcard/dao/device_dao.h"
#include "devcard/db.h"
#include "devcard/backend/sqlite_db.h"
#include "devcard/error.h"
#include "devcard/migrations.h"
#include "devcard/password.h"
#include "devcard/paths.h"
#include "devcard/service/device_service.h"
#include "devcard/service/user_service.h"
#include "devcard/settings.h"
#include "devcard/xlsx.h"

inline int failures = 0;
// 断言计数：没有这个数，输出只有「core tests passed」，无法确认哪些断言真的跑过
// （Windows 下整段 #ifndef _WIN32 的用例根本不编译）。
inline int checks = 0;
inline int skips = 0;

#define CHECK(cond)                                                        \
  do {                                                                     \
    ++checks;                                                              \
    if (!(cond)) {                                                         \
      std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  " #cond     \
                << "\n";                                                   \
      ++failures;                                                          \
    }                                                                      \
  } while (0)

inline std::filesystem::path temp_db() {
  static std::uint64_t counter = 0;
  const auto stamp =
      std::chrono::steady_clock::now().time_since_epoch().count();
  // 根目录故意带非 ASCII 段：纯 ASCII 下 `.string()` 给出的字节与 UTF-8 相同，
  // 编码错误测不出来（Windows 上会落成 ACP 乱码）。夹具自己也走 path_from_utf8。
  const auto root = std::filesystem::temp_directory_path() /
                    devcard::path_from_utf8("devcard-test-样张-📇");
  const auto dir = root / ("run-" + std::to_string(stamp) + "-" +
                           std::to_string(counter++));
  std::filesystem::create_directories(dir);
  return dir / "devicedb.db";
}


// 删目录之前，连接必须已经关掉。
// 判据用 WAL 残留：库开了 journal_mode=WAL，连接还活着时 -wal/-shm 一定在，
// 正常关闭（最后一个连接）会 checkpoint 并删掉它们。POSIX 允许删打开中的文件，
// 所以「目录删得掉」不能当判据，-wal 残留才可以——这一条在 macOS 上也会红。
inline void check_db_closed(const std::filesystem::path& dir) {
  // 侧车文件直接在 path 上追加 ASCII 后缀，不经过 .string()：
  // Windows 上窄字符往返走 ACP，中文目录会被改写。
  std::filesystem::path db = dir / "devicedb.db";
  std::filesystem::path wal = db;
  wal += "-wal";
  std::filesystem::path shm = db;
  shm += "-shm";
  CHECK(!std::filesystem::exists(wal));
  CHECK(!std::filesystem::exists(shm));
}

// UTF-8 码点数：续字节（10xxxxxx）不计。
inline int utf8_codepoints(const std::string& text) {
  int count = 0;
  for (const unsigned char byte : text) {
    if ((byte & 0xC0) != 0x80) ++count;
  }
  return count;
}
