#include "core_test_fixture.h"

// 场景函数：Db 是局部对象，函数返回即析构，调用方随后删目录才不会撞上打开的库。
void run_user_service_case(const std::filesystem::path& dir) {
  const std::filesystem::path file = dir / "devicedb.db";
  auto db_owner = devcard::open_sqlite_db(file);
  devcard::Db& db = *db_owner;
  devcard::migrate(db);

  const devcard::SeedResult seed = devcard::seed_default_users(db, dir);
  CHECK(seed.seeded);
  CHECK(seed.accounts.size() == 2);
  CHECK(std::filesystem::exists(seed.password_file));
  CHECK(!devcard::seed_default_users(db, dir).seeded);  // 幂等：已有账号不再重建

  devcard::UserService users(db);
  CHECK(users.count() == 2);

  const std::string root_password = seed.accounts[0].second;
  const devcard::User root = users.authenticate("root", root_password);
  CHECK(root.must_change_password);
  CHECK(users.local_user() == "root");

  bool bad_login = false;
  try {
    users.authenticate("root", "definitely-wrong");
  } catch (const devcard::AppError& error) {
    bad_login = std::string(error.code()) == "invalid_credentials";
  }
  CHECK(bad_login);

  for (int i = 0; i < 4; ++i) {
    try {
      users.authenticate("root", "definitely-wrong");
    } catch (const devcard::AppError&) {
    }
  }
  bool locked = false;
  try {
    users.authenticate("root", root_password);
  } catch (const devcard::AppError& error) {
    locked = std::string(error.code()) == "locked";
  }
  CHECK(locked);

  // 命令行恢复通道：重置后清锁、强制改密。
  users.reset_password("root", "ResetPassw0rd");
  const devcard::User reset = users.authenticate("root", "ResetPassw0rd");
  CHECK(reset.must_change_password);

  users.change_password("root", "ResetPassw0rd", "ChangedPassw0rd");
  CHECK(!users.get("root").must_change_password);
  bool old_rejected = false;
  try {
    users.authenticate("root", "ResetPassw0rd");
  } catch (const devcard::AppError&) {
    old_rejected = true;
  }
  CHECK(old_rejected);
  CHECK(users.authenticate("root", "ChangedPassw0rd").user_name == "root");

  // 首次登录 / 重置后的强制改密不要求旧密码；但只有服务端标记
  // must_change_password 时才放行，普通状态仍必须走 change_password。
  users.reset_password("root", "ResetPassw0rd2");
  users.complete_forced_change("root", "ForcedPassw0rd");
  CHECK(!users.get("root").must_change_password);
  CHECK(users.authenticate("root", "ForcedPassw0rd").user_name == "root");
  bool forced_guard = false;
  try {
    users.complete_forced_change("root", "SneakyPassw0rd");
  } catch (const devcard::AppError& error) {
    forced_guard = std::string(error.code()) == "old_password_required";
  }
  CHECK(forced_guard);

  bool weak = false;
  try {
    users.create("short", "123", "", "user");
  } catch (const devcard::AppError& error) {
    weak = std::string(error.code()) == "weak_password";
  }
  CHECK(weak);

  const devcard::User normal =
      users.create("tester", "TesterPassw0rd", "测试员", "user");
  CHECK(normal.role == "user");
  CHECK(normal.must_change_password);

  bool last_admin = false;
  try {
    users.remove("root", "tester");
  } catch (const devcard::AppError& error) {
    last_admin = std::string(error.code()) == "last_admin";
  }
  CHECK(last_admin);

  users.remove("tester", "root");
  CHECK(users.count() == 2);

  // 两个默认账号都改密后，一次性密码文件可删除。
  users.change_password("安业物业", seed.accounts[1].second, "AnyePassw0rd");
  CHECK(!users.any_must_change());
  devcard::remove_seed_password_file(dir);
  CHECK(!std::filesystem::exists(seed.password_file));

}

void run_password_hashing_case() {
  {
    // Argon2id：编码串、正确/错误密码。
    const std::string hash = devcard::hash_password("Passw0rd!");
    CHECK(hash.rfind("$argon2id$", 0) == 0);
    CHECK(devcard::verify_password(hash, "Passw0rd!"));
    CHECK(!devcard::verify_password(hash, "passw0rd!"));
    CHECK(!devcard::verify_password("", "Passw0rd!"));
  }
}
