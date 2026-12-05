#include "core_test_fixture.h"

void run_device_tests(const std::filesystem::path& file) {
  {
    auto db_owner = devcard::open_sqlite_db(file);
    devcard::Db& db = *db_owner;
    CHECK(db.schema_version() == 0);
    devcard::migrate(db);
    CHECK(db.schema_version() == devcard::target_schema_version());
    devcard::migrate(db);  // 幂等
    CHECK(db.schema_version() == devcard::target_schema_version());

    devcard::DeviceDao dao;
    devcard::Device pump;
    pump.dev_name = "1号水泵";
    pump.location = "B1栋";
    pump.control_range = "1-3层";
    pump.phone = "13800000001";
    db.write([&](devcard::Conn& conn) { dao.insert(conn, pump); });
    CHECK(pump.id == 1);

    devcard::Device fan;
    fan.dev_name = "排风机";
    fan.location = "B1栋";
    fan.control_range = "屋顶";
    fan.phone = "13800000002";
    db.write([&](devcard::Conn& conn) { dao.insert(conn, fan); });

    devcard::DeviceQuery query;
    CHECK(dao.count(db, query) == 2);
    auto all = dao.list(db, query);
    CHECK(all.size() == 2);
    CHECK(all.front().dev_name == "1号水泵");

    query.keyword = "水泵";
    CHECK(dao.count(db, query) == 1);
    query.keyword.clear();
    query.name = "排风机";
    CHECK(dao.count(db, query) == 1);

    devcard::Device found;
    CHECK(dao.find(db, fan.id, found));
    CHECK(found.location == "B1栋");

    found.location = "A2栋";
    db.write([&](devcard::Conn& conn) { dao.update(conn, found); });
    devcard::Device updated;
    CHECK(dao.find(db, fan.id, updated));
    CHECK(updated.location == "A2栋");

    db.write([&](devcard::Conn& conn) { dao.erase(conn, pump.id, pump.version); });
    CHECK(dao.count(db, devcard::DeviceQuery{}) == 1);

    query.name.clear();
    query.page_size = 1000;
    query.sort = "dev_name; DROP TABLE device";
    CHECK(dao.list(db, query).size() == 1);  // 非法排序被忽略

    bool rejected = false;
    try {
      devcard::Device bad;
      bad.dev_name = "";
      db.write([&](devcard::Conn& conn) { dao.insert(conn, bad); });
    } catch (const devcard::AppError&) {
      rejected = true;
    }
    CHECK(rejected);
  }

  {
    auto db_owner = devcard::open_sqlite_db(file);
    devcard::Db& db = *db_owner;
    CHECK(db.schema_version() == devcard::target_schema_version());
  }

  {
    const std::filesystem::path service_file = temp_db();
    {
      auto db_owner = devcard::open_sqlite_db(service_file);
      devcard::Db& db = *db_owner;
      devcard::migrate(db);
      devcard::DeviceService service(db);

      auto make = [](std::string name, std::string location,
                     std::string range, std::string phone) {
        devcard::Device device;
        device.dev_name = std::move(name);
        device.location = std::move(location);
        device.control_range = std::move(range);
        device.phone = std::move(phone);
        return device;
      };

      const devcard::Device first =
          service.create(make(" 1号水泵 ", "B1栋", "1-3层", "13800000001"));
      CHECK(first.dev_name == "1号水泵");
      CHECK(first.id > 0);
      service.create(make("2号水泵", "B1栋", "1-3层", "13800000002"));
      service.create(make("排风机", "B1栋", "屋顶", "13800000003"));
      service.create(make("空调机组", "A2栋", "2层", "13800000004"));
      service.create(make("照明配电箱", "A2栋", "1层", "13800000005"));

      bool duplicate = false;
      try {
        service.create(make("1号水泵", "B1栋", "1-3层", "13800000009"));
      } catch (const devcard::AppError& error) {
        duplicate = std::string(error.code()) == "duplicate";
      }
      CHECK(duplicate);

      bool too_long = false;
      try {
        service.create(make(std::string(21, 'a'), "B1栋", "1层", "138"));
      } catch (const devcard::AppError& error) {
        too_long = std::string(error.code()) == "invalid_device";
      }
      CHECK(too_long);

      bool empty_field = false;
      try {
        service.create(make("设备", "   ", "1层", "138"));
      } catch (const devcard::AppError& error) {
        empty_field = std::string(error.code()) == "invalid_device";
      }
      CHECK(empty_field);

      const devcard::DeviceOptions options = service.options();
      CHECK(options.locations.size() == 2);
      CHECK(options.locations.front() == "A2栋");
      CHECK(options.locations.back() == "B1栋");
      CHECK(options.names.size() == 5);

      devcard::DeviceQuery query;
      query.page_size = 2;
      const devcard::DevicePage page0 = service.list(query);
      CHECK(page0.total == 5);
      CHECK(page0.items.size() == 2);
      query.page = 2;
      const devcard::DevicePage page2 = service.list(query);
      CHECK(page2.items.size() == 1);
      CHECK(page2.page == 2);

      // 极端页码不能因 int 乘法溢出回绕成第一页。（不能叫 far：MSVC 里是关键字）
      devcard::DeviceQuery last_page;
      last_page.page = 2147483647;
      last_page.page_size = 1000;
      CHECK(service.list(last_page).items.empty());

      devcard::DeviceQuery by_location;
      by_location.location = "A2栋";
      CHECK(service.list(by_location).total == 2);

      devcard::DeviceQuery by_keyword;
      by_keyword.keyword = "水泵";
      by_keyword.field = "dev_name";
      CHECK(service.list(by_keyword).total == 2);

      devcard::Device edited = first;
      edited.phone = "13900000000";
      const devcard::Device saved = service.update(first.id, edited);
      CHECK(saved.phone == "13900000000");
      CHECK(service.get(first.id).phone == "13900000000");

      bool missing_update = false;
      try {
        devcard::Device absent =
            make("不存在", "B1栋", "1层", "138");
        absent.version = 1;  // 有版本才谈得上「记录不存在」，否则先被 bad_version 拦住
        service.update(99999, absent);
      } catch (const devcard::AppError& error) {
        missing_update = std::string(error.code()) == "not_found";
      }
      CHECK(missing_update);

      // 真并发：两个线程拿同一个版本同时改同一条，只能一个成功。
      {
        const devcard::Device base = service.get(first.id);
        struct Outcome {
          bool ok = false;
          bool conflict = false;
          devcard::Device current;
          std::vector<std::string> fields;
          std::string phone;
        };
        Outcome left;
        Outcome right;
        auto attempt = [&](Outcome& out, const char* phone) {
          devcard::Device edit = base;
          edit.phone = phone;
          out.phone = phone;
          try {
            service.update(base.id, edit);
            out.ok = true;
          } catch (const devcard::ConflictError& error) {
            out.conflict = true;
            out.current = error.snapshot().current;
            out.fields = error.snapshot().fields;
          }
        };
        std::thread one(attempt, std::ref(left), "13911112222");
        std::thread two(attempt, std::ref(right), "13933334444");
        one.join();
        two.join();

        CHECK(left.ok != right.ok);
        CHECK(left.conflict != right.conflict);
        const Outcome& loser = left.conflict ? left : right;
        const Outcome& winner = left.ok ? left : right;
        CHECK(loser.conflict);
        CHECK(loser.current.version == base.version + 1);
        CHECK(loser.current.phone == winner.phone);
        CHECK(loser.fields.size() == 1);
        CHECK(!loser.fields.empty() && loser.fields.front() == "phone");

        const devcard::Device merged = service.get(base.id);
        CHECK(merged.version == base.version + 1);
        CHECK(merged.phone == winner.phone);
      }

      const std::int64_t remove_version = service.get(first.id).version;
      service.remove(first.id, remove_version);
      CHECK(service.list(devcard::DeviceQuery{}).total == 4);
      bool missing_remove = false;
      try {
        service.remove(first.id, remove_version);
      } catch (const devcard::AppError& error) {
        missing_remove = std::string(error.code()) == "not_found";
      }
      CHECK(missing_remove);
    }
    std::filesystem::remove_all(service_file.parent_path());
  }
}

void run_legacy_database_case() {
  {
    const std::filesystem::path legacy_file = temp_db();
    {
      auto db_owner = devcard::open_sqlite_db(legacy_file);
      devcard::Db& db = *db_owner;
      db.write_raw([](devcard::Conn& conn) {
        devcard::exec_sql(
            conn,
            "CREATE TABLE tb_device(dev_id INTEGER PRIMARY KEY, dev_name TEXT)");
      });
      bool rejected = false;
      try {
        devcard::migrate(db);
      } catch (const devcard::AppError& error) {
        rejected = std::string(error.code()) == "legacy_db";
      }
      CHECK(rejected);
    }
    std::filesystem::remove_all(legacy_file.parent_path());
  }
}
