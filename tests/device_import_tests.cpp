#include "core_test_fixture.h"

void run_generic_import_case() {
  {
    const std::filesystem::path import_file = temp_db();
    {
      auto db_owner = devcard::open_sqlite_db(import_file);
      devcard::Db& db = *db_owner;
      devcard::migrate(db);
      devcard::DeviceService service(db);

      const std::vector<std::vector<std::string>> rows = {
          {"设备名称", "位置", "控制范围", "维护电话"},
          {"1号泵", "B1栋", "1-3层", "13800000001"},
          {"2号泵", "B1栋", "1-3层", "13800000002"},
          {"风机", "A2栋", "屋顶", "13800000003"},
          {"", "", "", ""},
          {"一二三四五六七八九十十一", "A2栋", "1层", "13800000004"},
      };

      const devcard::ImportReport first = service.import_rows(rows);
      CHECK(first.imported == 4);
      CHECK(first.skipped_empty == 1);
      CHECK(first.truncated == 1);
      CHECK(first.duplicates == 0);

      const devcard::ImportReport second = service.import_rows(rows);
      CHECK(second.imported == 4);
      CHECK(second.duplicates == 4);
      CHECK(second.skipped_empty == 1);

      devcard::DeviceQuery query;
      query.page_size = 1000;
      CHECK(service.list(query).total == 8);

      // 表头不对整批拒绝，且不允许错位对齐。
      bool bad_header = false;
      try {
        service.import_rows({{"位置", "设备名称", "控制范围", "维护电话"},
                             {"B1栋", "3号泵", "1层", "138"}});
      } catch (const devcard::AppError& error) {
        bad_header = std::string(error.code()) == "bad_header";
      }
      CHECK(bad_header);
      CHECK(service.list(query).total == 8);

      const auto exported = service.export_rows();
      CHECK(exported.size() == 9);
      CHECK(exported.front() == devcard::DeviceService::expected_header());
      const std::string bytes = devcard::xlsx::write(exported);
      CHECK(!bytes.empty());
      const auto roundtrip = devcard::xlsx::read(bytes);
      CHECK(roundtrip.size() == exported.size());
      CHECK(roundtrip.front() == exported.front());
      CHECK(roundtrip[1] == exported[1]);
      CHECK(roundtrip.back() == exported.back());
    }
    std::filesystem::remove_all(import_file.parent_path());
  }
}

// 场景函数：Db 是局部对象，函数返回即析构，调用方随后删目录才不会撞上打开的库。
void run_xlsx_template_case(const std::filesystem::path& dir) {
  const std::filesystem::path file = dir / "devicedb.db";
  auto db_owner = devcard::open_sqlite_db(file);
  devcard::Db& db = *db_owner;
  devcard::migrate(db);
  devcard::DeviceService service(db);

  devcard::xlsx::Sheet data;
  data.name = "设备台账";
  data.rows.push_back(devcard::DeviceService::expected_header());
  devcard::xlsx::Sheet help;
  help.name = "填写说明";
  help.rows = {{"设备名称", "必填"}, {"示例（假号码）", "13800000001"}};

  const std::string bytes = devcard::xlsx::write_workbook({data, help});
  CHECK(!bytes.empty());
  const auto rows = devcard::xlsx::read(bytes);
  CHECK(rows.size() == 1);
  CHECK(rows[0] == devcard::DeviceService::expected_header());

  // 模板原样上传 = 0 行导入，不会带入假数据。
  const devcard::ImportReport report = service.import_rows(rows);
  CHECK(report.imported == 0);
  CHECK(report.skipped_empty == 0);
  CHECK(report.duplicates == 0);
  CHECK(service.export_rows().size() == 1);  // 只剩表头

}

// M2 硬验收②：同一份文件连续导入两次——不去重、不合并、不跳过、不覆盖。
// 判据按文档原话：第二次仍新增 N 条、重复只计数提示、两次后总数 2N，
// 且重复行各自持有新的 id（COUNT(DISTINCT 三字段) 不变）。
void run_xlsx_reimport_case(const std::filesystem::path& dir) {
  const std::filesystem::path file = dir / "devicedb.db";
  auto db_owner = devcard::open_sqlite_db(file);
  devcard::Db& db = *db_owner;
  devcard::migrate(db);
  devcard::DeviceService service(db);

  devcard::xlsx::Sheet data;
  data.name = "设备台账";
  data.rows.push_back(devcard::DeviceService::expected_header());
  data.rows.push_back({"1号水泵", "B1栋", "1-3层", "13800000001"});
  data.rows.push_back({"排风机", "B1栋", "屋顶", "13800000002"});
  data.rows.push_back({"", "", "", ""});  // 四字段全空：跳过
  data.rows.push_back({"消防泵", "A栋", "B1层", "13800000003"});
  const std::string bytes = devcard::xlsx::write_workbook({data});
  CHECK(!bytes.empty());

  // 两次都从同一份字节重新解析，模拟「同一个文件上传两次」。
  const auto first_rows = devcard::xlsx::read(bytes);
  CHECK(first_rows.size() == 5);
  const devcard::ImportReport first = service.import_rows(first_rows);
  CHECK(first.imported == 3);
  CHECK(first.skipped_empty == 1);
  CHECK(first.duplicates == 0);
  CHECK(service.export_rows().size() == 4);  // 表头 + 3

  const auto second_rows = devcard::xlsx::read(bytes);
  const devcard::ImportReport second = service.import_rows(second_rows);
  CHECK(second.imported == 3);     // 不阻断、不跳过
  CHECK(second.skipped_empty == 1);
  CHECK(second.duplicates == 3);   // 仅提示
  CHECK(service.export_rows().size() == 7);  // 表头 + 2N

  // 主键必须各自独立：6 条不同 id，且三字段组合仍是 3 种。
  devcard::DeviceDao dao;
  devcard::DeviceQuery query;
  const auto all = dao.list(db, query);
  CHECK(all.size() == 6);
  std::set<std::int64_t> ids;
  std::set<std::string> triples;
  for (const auto& item : all) {
    ids.insert(item.id);
    triples.insert(item.dev_name + "|" + item.location + "|" + item.control_range);
  }
  CHECK(ids.size() == 6);
  CHECK(triples.size() == 3);

  // 先插入的 3 条没有被覆盖：第一次导入的内容原样还在。
  bool found_pump = false;
  for (const auto& item : all) {
    if (item.dev_name == "1号水泵" && item.phone == "13800000001" &&
        item.control_range == "1-3层") {
      found_pump = true;
    }
  }
  CHECK(found_pump);
}

// 必填项缺失只跳过该行，不整批回滚，并带回行号。
void run_xlsx_invalid_row_case(const std::filesystem::path& dir) {
  const std::filesystem::path file = dir / "devicedb.db";
  auto db_owner = devcard::open_sqlite_db(file);
  devcard::Db& db = *db_owner;
  devcard::migrate(db);
  devcard::DeviceService service(db);

  devcard::xlsx::Sheet data;
  data.name = "设备台账";
  data.rows.push_back(devcard::DeviceService::expected_header());
  data.rows.push_back({"1号水泵", "B1栋", "1-3层", "13800000001"});
  data.rows.push_back({"只填了电话", "", "", "13800000002"});  // 第 3 行缺必填
  data.rows.push_back({"排风机", "B1栋", "屋顶", "13800000003"});
  data.rows.push_back({"缺电话", "B2栋", "1-3层", ""});  // 第 5 行：维护电话必填
  const std::string bytes = devcard::xlsx::write_workbook({data});
  CHECK(!bytes.empty());

  const devcard::ImportReport report =
      service.import_rows(devcard::xlsx::read(bytes));
  CHECK(report.imported == 2);
  CHECK(report.skipped_invalid == 2);
  CHECK(report.invalid_rows.size() == 2);
  if (report.invalid_rows.size() == 2) {
    CHECK(report.invalid_rows[0] == 3);
    CHECK(report.invalid_rows[1] == 5);
  }
  devcard::DeviceDao dao;
  CHECK(dao.count(db, devcard::DeviceQuery{}) == 2);
}

// 合并重复：三字段完全相同的记录每组只留最早一条；保留行电话为空时从重复行补齐，
// 已有电话不覆盖；电话没变的行版本号不动，旧页面仍能正常编辑。
void run_dedupe_case(const std::filesystem::path& dir) {
  const std::filesystem::path file = dir / "devicedb.db";
  auto db_owner = devcard::open_sqlite_db(file);
  devcard::Db& db = *db_owner;
  devcard::migrate(db);
  devcard::DeviceService service(db);

  // 空白维护电话现在会被导入跳过（与手工新增的必填规则一致），
  // 这里直接落库，保留「去重时从重复行补电话」的覆盖。
  devcard::DeviceDao dao;
  struct SeedRow {
    const char* name;
    const char* location;
    const char* range;
    const char* phone;
  };
  const SeedRow seed[] = {
      {"1号水泵", "B1栋", "1-3层", ""},             // 保留行，电话为空
      {"1号水泵", "B1栋", "1-3层", "13800000001"},  // 重复：补电话
      {"排风机", "B1栋", "屋顶", "13800000002"},    // 保留行，已有电话
      {"排风机", "B1栋", "屋顶", "13900000000"},    // 重复：不覆盖
      {"消防泵", "A栋", "B1层", "13800000003"},     // 唯一：不动
  };
  db.write([&](devcard::Conn& conn) {
    for (const SeedRow& row : seed) {
      devcard::Device device;
      device.dev_name = row.name;
      device.location = row.location;
      device.control_range = row.range;
      device.phone = row.phone;
      dao.insert(conn, device);
    }
  });

  const devcard::DedupeReport merged = service.dedupe(devcard::AuditContext{});
  CHECK(merged.removed == 2);
  CHECK(merged.remaining == 3);

  const auto all = dao.list(db, devcard::DeviceQuery{});
  CHECK(all.size() == 3);
  for (const auto& item : all) {
    if (item.dev_name == "1号水泵") {
      CHECK(item.phone == "13800000001");  // 空电话从重复行补齐
      CHECK(item.version == 2);            // 内容变了，版本必须前移
    } else if (item.dev_name == "排风机") {
      CHECK(item.phone == "13800000002");  // 不覆盖已有值
      CHECK(item.version == 1);            // 内容没变，版本不动
    } else {
      CHECK(item.version == 1);
    }
  }

  // 幂等：没有重复时一条都不删。
  const devcard::DedupeReport again = service.dedupe(devcard::AuditContext{});
  CHECK(again.removed == 0);
  CHECK(again.remaining == 3);
}
