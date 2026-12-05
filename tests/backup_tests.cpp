#include "core_test_fixture.h"

// 场景函数：Db 是局部对象，函数返回即析构，调用方随后删目录才不会撞上打开的库。
void run_backup_case(const std::filesystem::path& dir) {
  auto db_owner = devcard::open_sqlite_db(dir / "devicedb.db");
  devcard::Db& db = *db_owner;
  devcard::migrate(db);

  devcard::DeviceService service(db);
  devcard::Device seed;
  seed.dev_name = "备份样例";
  seed.location = "B1栋";
  seed.control_range = "1层";
  seed.phone = "13800000001";
  const devcard::Device created = service.create(seed);

  devcard::DeviceDao devices;
  CHECK(devices.count(db, devcard::DeviceQuery{}) == 1);

  // 先改一次，让备份里的 version/updated_by 不是列默认值。
  devcard::Device edited = created;
  edited.phone = "13800000002";
  db.write([&](devcard::Conn& conn) { CHECK(devices.update(conn, edited, "测试员")); });
  devcard::Device snapshot;
  CHECK(devices.find(db, created.id, snapshot));
  CHECK(snapshot.version == created.version + 1);
  CHECK(snapshot.updated_by == "测试员");

  // 备份与恢复：删除一条后可从备份恢复。
  const devcard::BackupEntry backup =
      devcard::create_backup(db, dir, "test");
  CHECK(std::filesystem::exists(devcard::path_from_utf8(backup.path)));
  CHECK(backup.bytes > 0);
  service.remove(created.id, snapshot.version);
  CHECK(devices.count(db, devcard::DeviceQuery{}) == 0);
  devcard::restore_backup(db, dir, backup.name);
  CHECK(devices.count(db, devcard::DeviceQuery{}) == 1);

  // 恢复必须带回 version/updated_by，否则乐观锁与「被谁修改」提示都会退化。
  devcard::Device restored;
  CHECK(devices.find(db, created.id, restored));
  CHECK(restored.version == snapshot.version);
  CHECK(restored.updated_by == "测试员");

  bool bad_name = false;
  try {
    devcard::restore_backup(db, dir, "../devicedb.db");
  } catch (const devcard::AppError& error) {
    bad_name = std::string(error.code()) == "bad_backup";
  }
  CHECK(bad_name);

  // Windows 盘符相对路径（C:foo.db）与 NTFS 数据流（foo.db:stream）不含
  // 斜杠，但拼到 backups/ 下会逃出数据目录，必须按非法文件名拒绝。
  for (const char* name : {"C:devicedb.db", "devicedb.db:stream"}) {
    bool rejected = false;
    try {
      devcard::restore_backup(db, dir, name);
    } catch (const devcard::AppError& error) {
      rejected = std::string(error.code()) == "bad_backup";
    }
    CHECK(rejected);
  }

}
