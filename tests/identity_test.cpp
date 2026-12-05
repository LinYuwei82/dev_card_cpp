// DevCard 2.x identity isolation: legacy env, database, backup and port 0.
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <memory>
#include <string>

#include <httplib.h>
#include <sqlite3.h>

#include "devcard/backend/sqlite_db.h"
#include "devcard/db.h"
#include "devcard/dao/backup_dao.h"
#include "devcard/error.h"
#include "devcard/migrations.h"
#include "devcard/paths.h"
#include "devcard/product_identity.h"
#include "devcard/server.h"
#include "config.h"

namespace fs = std::filesystem;
using devcard::AppError;

namespace {

int failures = 0;

#define CHECK(condition)                                                        \
  do {                                                                          \
    if (!(condition)) {                                                         \
      std::cerr << "FAIL " << __FILE__ << ':' << __LINE__ << ": " #condition    \
                << '\n';                                                        \
      ++failures;                                                               \
    }                                                                           \
  } while (false)

#ifdef _WIN32
void set_env(const char* name, const std::string& value) {
  _putenv_s(name, value.c_str());
}
void unset_env(const char* name) { _putenv_s(name, ""); }
#else
void set_env(const char* name, const std::string& value) {
  setenv(name, value.c_str(), 1);
}
void unset_env(const char* name) { unsetenv(name); }
#endif

class TempDir {
 public:
  TempDir() {
    static int counter = 0;
    path_ = fs::temp_directory_path() /
            ("devcard2-identity-" + std::to_string(++counter));
    fs::remove_all(path_);
    fs::create_directories(path_);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path_, ec);
  }
  const fs::path& path() const { return path_; }

 private:
  fs::path path_;
};

void exec_raw(const fs::path& file, const std::string& sql) {
  sqlite3* raw = nullptr;
  if (sqlite3_open(file.string().c_str(), &raw) != SQLITE_OK) {
    throw std::runtime_error("sqlite3_open failed");
  }
  char* message = nullptr;
  const int rc = sqlite3_exec(raw, sql.c_str(), nullptr, nullptr, &message);
  if (rc != SQLITE_OK) {
    std::string text = message ? message : "sqlite3_exec failed";
    sqlite3_free(message);
    sqlite3_close(raw);
    throw std::runtime_error(text);
  }
  sqlite3_close(raw);
}

template <typename Fn>
void expect_app_error(Fn&& fn, const std::string& code, const char* label) {
  try {
    fn();
    std::cerr << "FAIL " << label << ": no exception, expected " << code << '\n';
    ++failures;
  } catch (const AppError& error) {
    CHECK(error.code() == code);
  }
}

void test_environment_namespace() {
  TempDir temp;
  const std::string old_dir = (temp.path() / "old-1x").string();
  const std::string new_dir = (temp.path() / "new-2x").string();
  set_env("DEVCARD_DATA_DIR", old_dir);
  unset_env("DEVCARD2_DATA_DIR");

  devcard::CliOverrides cli;
  cli.config = temp.path() / "server.json";
  {
    std::ofstream config(cli.config.value());
    config << "{}\n";
  }
  const auto inherited = devcard::resolve_config(cli, true);
  CHECK(inherited.data_dir != fs::path(old_dir));
  CHECK(inherited.port == 18080);
  CHECK(devcard::resolve_config(cli, false).port == 0);

  set_env("DEVCARD2_DATA_DIR", new_dir);
  const auto explicit_v2 = devcard::resolve_config(cli, false);
  CHECK(explicit_v2.data_dir == fs::path(new_dir));
  CHECK(explicit_v2.data_dir_source.find("DEVCARD2_DATA_DIR") !=
        std::string::npos);
  unset_env("DEVCARD2_DATA_DIR");
  unset_env("DEVCARD_DATA_DIR");

  cli.port = 18123;
  CHECK(devcard::resolve_config(cli, false).port == 18123);
  cli.distribution = "green";
  const auto green = devcard::resolve_config(cli, false);
  CHECK(green.distribution == "green");
  CHECK(green.data_dir == devcard::executable_dir() / "data");
}

void test_database_identity() {
  TempDir temp;
  const fs::path current = temp.path() / "current.db";
  auto db = devcard::open_sqlite_db(current);
  devcard::migrate(*db);
  db->read([](devcard::Conn& conn) {
    devcard::Stmt id(conn, "PRAGMA application_id");
    CHECK(id.step());
    CHECK(id.i64(0) == devcard::product::kDatabaseApplicationId);
  });
  db.reset();

  const fs::path legacy = temp.path() / "legacy.db";
  exec_raw(legacy,
           "CREATE TABLE schema_migration (version INTEGER PRIMARY KEY,"
           "name TEXT NOT NULL, checksum TEXT NOT NULL, applied_at TEXT NOT NULL);"
           "PRAGMA application_id=0;");
  expect_app_error(
      [&] {
        auto old_db = devcard::open_sqlite_db(legacy);
        devcard::migrate(*old_db);
      },
      "database_identity", "1.x database must be rejected");

  const fs::path other = temp.path() / "other.db";
  exec_raw(other,
           "CREATE TABLE schema_migration (version INTEGER PRIMARY KEY,"
           "name TEXT NOT NULL, checksum TEXT NOT NULL, applied_at TEXT NOT NULL);"
           "PRAGMA application_id=12345;");
  expect_app_error(
      [&] {
        auto other_db = devcard::open_sqlite_db(other);
        devcard::migrate(*other_db);
      },
      "database_identity", "foreign database must be rejected");
}

void test_backup_identity() {
  TempDir temp;
  const fs::path database = temp.path() / "backup-source.db";
  auto db = devcard::open_sqlite_db(database);
  devcard::migrate(*db);
  const fs::path backup = temp.path() / "backup-2.db";
  const std::string backup_utf8 = devcard::path_to_utf8(backup);
  db->backup().vacuum_into(*db, backup_utf8);
  db->backup().verify_backup_file(backup);

  exec_raw(backup, "PRAGMA application_id=0;");
  expect_app_error(
      [&] { db->backup().verify_backup_file(backup); },
      "backup_identity", "1.x backup must be rejected before restore");
}

struct HttpSession {
  std::string cookie;
  std::string csrf = "X-Requested-With: DevCard";

  httplib::Headers headers() const {
    httplib::Headers headers{{"X-Requested-With", "DevCard"}};
    if (!cookie.empty()) headers.emplace("Cookie", cookie);
    return headers;
  }
};

std::string session_cookie(const httplib::Response& response) {
  const auto values = response.headers.equal_range("Set-Cookie");
  for (auto it = values.first; it != values.second; ++it) {
    const auto prefix = it->second.find("devcard2_sid=");
    if (prefix == std::string::npos) continue;
    const auto end = it->second.find(';', prefix);
    return it->second.substr(0, end);
  }
  return {};
}

void test_desktop_local_password_exemption() {
  TempDir temp;
  set_env("DEVCARD2_FONT_DIR", DEVCARD_WEB_FONTS_DIR);
  devcard::ServerOptions options;
  options.data_dir = temp.path() / "desktop-data";
  options.host = "127.0.0.1";
  options.port = 0;
  auto server = devcard::start_server(options);
  CHECK(server != nullptr);
  if (!server || server->port() <= 0) return;

  httplib::Client client("127.0.0.1", server->port());
  client.set_connection_timeout(2, 0);
  const std::string payload = "{\"token\":\"" + server->local_token() + "\"}";
  const auto local = client.Post("/api/session/local",
                                 httplib::Headers{{"X-Requested-With", "DevCard"}},
                                 payload, "application/json");
  CHECK(local && local->status == 200);
  if (!local) return;
  HttpSession session{session_cookie(*local)};
  CHECK(!session.cookie.empty());
  CHECK(local->body.find("\"must_change_password\":false") != std::string::npos);

  const auto bootstrap = client.Get("/api/bootstrap", session.headers());
  CHECK(bootstrap && bootstrap->status == 200);
  CHECK(bootstrap->body.find("\"must_change_password\":false") !=
        std::string::npos);
  const auto devices = client.Get("/api/devices?page=0&page_size=20",
                                  session.headers());
  CHECK(devices && devices->status == 200);

  // 无会话仍是 401；错误密码不能建立本地豁免会话。
  const auto denied = client.Get("/api/devices?page=0&page_size=20");
  CHECK(denied && denied->status == 401);
  const auto login = client.Post(
      "/api/session/login", session.headers(),
      "{\"username\":\"root\",\"password\":\"wrong-password\"}",
      "application/json");
  CHECK(login && login->status == 401);

  // 服务重启后旧 cookie 的 desktop_local 标记不持久化；仅靠旧会话不能绕过改密。
  const auto persisted_cookie = session.cookie;
  server.reset();
  options.port = 0;
  server = devcard::start_server(options);
  CHECK(server != nullptr);
  if (!server) return;
  httplib::Client restarted("127.0.0.1", server->port());
  restarted.set_connection_timeout(2, 0);
  const auto old_session = restarted.Get(
      "/api/bootstrap", httplib::Headers{{"Cookie", persisted_cookie}});
  CHECK(old_session && old_session->status == 200);
  CHECK(old_session->body.find("\"must_change_password\":true") !=
        std::string::npos);
  const auto blocked = restarted.Get(
      "/api/devices?page=0&page_size=20",
      httplib::Headers{{"Cookie", persisted_cookie},
                       {"X-Requested-With", "DevCard"}});
  CHECK(blocked && blocked->status == 403);
}

void test_dynamic_loopback_port() {
  TempDir temp;
  set_env("DEVCARD2_FONT_DIR", DEVCARD_WEB_FONTS_DIR);
  devcard::ServerOptions options;
  options.data_dir = temp.path() / "server-data";
  options.host = "127.0.0.1";
  options.port = 0;
  auto server = devcard::start_server(options);
  CHECK(server != nullptr);
  CHECK(server->port() > 0);
  if (!server || server->port() <= 0) return;

  httplib::Client client("127.0.0.1", server->port());
  client.set_connection_timeout(2, 0);
  const auto health = client.Get("/api/health");
  CHECK(health && health->status == 200);
}

}  // namespace

int main() {
  try {
    test_environment_namespace();
    test_database_identity();
    test_backup_identity();
    test_desktop_local_password_exemption();
    test_dynamic_loopback_port();
  } catch (const std::exception& error) {
    std::cerr << "FAIL unexpected exception: " << error.what() << '\n';
    return 1;
  }
  if (failures) {
    std::cerr << failures << " identity assertions failed\n";
    return 1;
  }
  std::cout << "identity tests passed\n";
  return 0;
}
