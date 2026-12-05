#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <termios.h>
#include <unistd.h>
#endif

#include "config.h"
#include "devcard/backup.h"
#include "devcard/db.h"
#include "devcard/backend/sqlite_db.h"
#include "devcard/error.h"
#include "devcard/paths.h"
#include "devcard/migrations.h"
#include "devcard/server.h"
#include "devcard/settings.h"
#include "devcard/service/user_service.h"

namespace {

std::string trim_line(std::string line) {
  while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
    line.pop_back();
  }
  return line;
}

std::string prompt_password(const std::string& label) {
  std::cout << label << std::flush;
#ifndef _WIN32
  termios old_settings{};
  const bool tty = ::isatty(STDIN_FILENO) != 0;
  if (tty) {
    ::tcgetattr(STDIN_FILENO, &old_settings);
    termios settings = old_settings;
    settings.c_lflag &= static_cast<tcflag_t>(~ECHO);
    ::tcsetattr(STDIN_FILENO, TCSANOW, &settings);
  }
#endif
  std::string line;
  std::getline(std::cin, line);
#ifndef _WIN32
  if (tty) {
    ::tcsetattr(STDIN_FILENO, TCSANOW, &old_settings);
    std::cout << "\n";
  }
#endif
  return trim_line(line);
}

struct OpenedDatabase {
  std::unique_ptr<devcard::Db> db;
};

OpenedDatabase open_database(const std::filesystem::path& data_dir) {
  OpenedDatabase opened;
  opened.db = devcard::open_sqlite_db(data_dir / "devicedb.db");
  devcard::migrate(*opened.db);
  devcard::seed_default_users(*opened.db, data_dir);
  return opened;
}

void print_usage() {
  std::cout
      << "devcard-server [选项]\n"
      << "  --server               以网络版启动：允许内网浏览器访问\n"
      << "  --listen IP            监听地址（默认自动选一块私有 IPv4）\n"
      << "  --port N               监听端口（默认 18080）\n"
      << "  --allow-any            允许 --listen 0.0.0.0（默认拒绝）\n"
      << "  --data-dir PATH        数据目录（命令行 → DEVCARD2_DATA_DIR → 配置 → 形态默认）\n"
      << "  --distribution ID      dev / nsis / green（显式标识安装与数据形态）\n"
      << "  --config PATH          配置文件（默认 exe 同目录 devcard2-server.json）\n"
      << "  --web-dir PATH         开发态：静态页直读该目录（改完刷新即生效，无需重新构建）\n"
      << "  --set-password USER    重置本机账号密码后退出（密码从标准输入读取）\n"
      << "  --backup               立即备份后退出\n"
      << "  --restore NAME         从 backups/ 下的备份恢复后退出\n"
      << "  --version              输出版本\n"
      << "  --help                 显示本帮助\n";
}

int parse_port_arg(const std::string& text) {
  try {
    const std::size_t used = text.find_first_not_of("0123456789");
    if (used != std::string::npos) throw std::invalid_argument("port");
    const int port = std::stoi(text);
    if (port < 1 || port > 65535) throw std::out_of_range("port");
    return port;
  } catch (const std::exception&) {
    throw devcard::AppError("bad_config",
                            "--port 必须是 1–65535 的整数，收到: " + text);
  }
}

}  // namespace

int main(int argc, char** argv) {
  devcard::CliOverrides cli;
  std::string set_password_user;
  std::string restore_name;
  bool backup_only = false;
  bool show_version = false;
  bool server_mode = false;
  // 开发态前端目录；相对路径按当前工作目录解析成绝对路径，
  // 避免切换工作目录后同一个参数指向不同位置。
  std::filesystem::path web_dir;

  try {
    for (int i = 1; i < argc; ++i) {
      const std::string arg = argv[i];
      auto next = [&](const char* name) -> std::string {
        if (i + 1 >= argc) {
          throw devcard::AppError("bad_config",
                                  std::string(name) + " 缺少参数");
        }
        return argv[++i];
      };
      if (arg == "--server") {
        server_mode = true;
      } else if (arg == "--allow-any") {
        cli.allow_any = true;
      } else if (arg == "--port") {
        cli.port = parse_port_arg(next("--port"));
      } else if (arg == "--listen") {
        cli.listen = next("--listen");
      } else if (arg == "--config") {
        cli.config = std::filesystem::path(next("--config"));
      } else if (arg == "--data-dir") {
        cli.data_dir = next("--data-dir");
      } else if (arg == "--distribution") {
        cli.distribution = next("--distribution");
      } else if (arg == "--web-dir") {
        web_dir = devcard::path_from_utf8(next("--web-dir"));
      } else if (arg == "--set-password") {
        set_password_user = next("--set-password");
      } else if (arg == "--restore") {
        restore_name = next("--restore");
      } else if (arg == "--backup") {
        backup_only = true;
      } else if (arg == "--version") {
        show_version = true;
      } else if (arg == "--help" || arg == "-h") {
        print_usage();
        return 0;
      } else {
        std::cerr << "未知参数: " << arg << "\n";
        return 2;
      }
    }

    if (show_version) {
      std::cout << DEVCARD_VERSION << std::endl;
      return 0;
    }

    const devcard::ServerConfig config =
        devcard::resolve_config(cli, server_mode);

    if (!set_password_user.empty()) {
      OpenedDatabase opened = open_database(config.data_dir);
      devcard::UserService users(*opened.db);
      const std::string first = prompt_password("新密码（8–128 个字符）: ");
      const std::string second = prompt_password("再次输入新密码: ");
      if (first != second) {
        std::cerr << "两次输入不一致，未修改" << std::endl;
        return 1;
      }
      devcard::validate_password(first);
      bool exists = true;
      try {
        users.get(set_password_user);
      } catch (const devcard::AppError&) {
        exists = false;
      }
      if (exists) {
        users.reset_password(set_password_user, first);
      } else {
        users.create(set_password_user, first, set_password_user, "admin");
        std::cout << "账号不存在，已创建管理员账号 " << set_password_user << std::endl;
      }
      std::cout << "已重置 " << set_password_user
                << " 的密码，下次登录必须修改" << std::endl;
      return 0;
    }

    if (backup_only) {
      OpenedDatabase opened = open_database(config.data_dir);
      const devcard::BackupEntry entry =
          devcard::create_backup(*opened.db, config.data_dir, "cli");
      std::cout << "备份完成: " << entry.path << " (" << entry.bytes << " 字节)"
                << std::endl;
      return 0;
    }

    if (!restore_name.empty()) {
      OpenedDatabase opened = open_database(config.data_dir);
      devcard::restore_backup(*opened.db, config.data_dir, restore_name);
      std::cout << "已从备份 " << restore_name << " 恢复（恢复前已自动备份当前库）"
                << std::endl;
      return 0;
    }

    // 监听地址：显式配置优先；网络模式未指定时自动选一块私有 IPv4，
    // 本地窗口模式（不带 --server）固定回环。
    std::string listen = config.listen;
    std::string listen_source = config.listen_source;
    if (listen.empty()) {
      if (server_mode) {
        listen = devcard::select_listen_address(config);
        listen_source = "自动选择私有网卡";
      } else {
        listen = "127.0.0.1";
        listen_source = "默认（本机窗口模式）";
      }
    } else if (!server_mode && listen != "127.0.0.1" && listen != "localhost" &&
               listen != "::1" && listen != "[::1]") {
      throw devcard::AppError(
          "bad_listen",
          "本地模式只允许监听回环地址（127.0.0.1 / localhost / ::1），收到: " +
              listen + "；需要内网访问请加 --server。");
    }

    if (devcard::is_wildcard_listen(listen)) {
      if (!config.allow_any) {
        throw devcard::AppError(
            "bad_listen",
            "拒绝监听 " + listen +
                "：这会对所有网卡开放。确认要这样做时，请同时显式加 --allow-any。");
      }
      std::cerr << "警告：监听 " << listen
                << " 将对所有网卡开放，请确保处在可信内网。" << std::endl;
    }

    devcard::ServerOptions options;
    options.data_dir = config.data_dir;
    options.host = listen;
    options.port = config.port;
    options.network = server_mode;
    options.allowed_hosts = config.allowed_hosts;
    if (!web_dir.empty()) {
      if (web_dir.is_relative()) web_dir = std::filesystem::absolute(web_dir);
      options.web_dir = web_dir;
    }
    options.rate_limit.enabled = config.rate_limit_enabled;
    options.rate_limit.max_failures = config.rate_limit_max_failures;
    options.rate_limit.window_seconds = config.rate_limit_window_seconds;
    options.rate_limit.lock_seconds = config.rate_limit_lock_seconds;

    auto server = devcard::start_server(options);

    std::cout << "DevCard " << (server_mode ? "网络版" : "本地版") << " "
              << DEVCARD_VERSION << "（schema "
              << devcard::target_schema_version() << "）\n";
    if (config.config_loaded) {
      std::cout << "配置文件: " << devcard::path_to_utf8(config.config_file) << "（来源："
                << config.config_source << "）\n";
    } else {
      std::cout << "配置文件: (未使用，exe 同目录无 devcard2-server.json)\n";
    }
    std::cout << "数据目录: " << devcard::path_to_utf8(config.data_dir) << "（来源："
              << config.data_dir_source << "）\n"
              << "安装形态: " << config.distribution
              << "\n"
              << "数据库:   " << devcard::path_to_utf8(config.data_dir / "devicedb.db") << "\n";
    if (!web_dir.empty()) {
      std::cout << "前端目录: " << devcard::path_to_utf8(web_dir)
                << "（来源：--web-dir，开发态直读磁盘）\n";
    }
    std::cout
              << "监听地址: " << listen << ":" << server->port() << "（来源："
              << listen_source << "，端口来源：" << config.port_source << "）\n";
    std::cout << "登录限流: ";
    if (config.rate_limit_enabled) {
      std::cout << config.rate_limit_max_failures << " 次 / "
                << config.rate_limit_window_seconds << " 秒 → 锁 "
                << config.rate_limit_lock_seconds << " 秒（内存计数，重启清零）";
    } else {
      std::cout << "已关闭";
    }
    std::cout << "（来源：" << config.rate_limit_source << "）\n";
    if (server_mode) {
      std::cout << "访问地址: http://" << listen << ":" << server->port() << "/"
                << std::endl;
    } else {
      std::cout << "访问地址: http://127.0.0.1:" << server->port() << "/"
                << std::endl;
    }
    std::cout.flush();

    // 网络版常驻：直到进程被终止（Ctrl+C / 系统关会话）。
    while (true) {
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
  } catch (const devcard::AppError& error) {
    // 机器码要单独打出来：判据靠它认「哪一类启动失败」，只有人读的说明没法断言。
    std::cerr << "启动失败[" << error.code() << "]: " << error.what()
              << std::endl;
    if (error.code() == "instance_in_use") return 3;
    if (error.code() == "bad_config" || error.code() == "bad_listen") return 2;
    return 1;
  } catch (const std::exception& error) {
    std::cerr << "启动失败: " << error.what() << std::endl;
    return 1;
  }
  return 0;
}
