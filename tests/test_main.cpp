#include "core_test_fixture.h"


void run_device_tests(const std::filesystem::path& file);
void run_legacy_database_case();
void run_generic_import_case();
void run_password_hashing_case();
void run_user_service_case(const std::filesystem::path& dir);
void run_path_encoding_case(const std::filesystem::path& dir);
void run_backup_case(const std::filesystem::path& dir);
void run_company_name_case(const std::filesystem::path& dir);
void run_xlsx_template_case(const std::filesystem::path& dir);
void run_xlsx_reimport_case(const std::filesystem::path& dir);
void run_xlsx_invalid_row_case(const std::filesystem::path& dir);
void run_dedupe_case(const std::filesystem::path& dir);

int run_all_tests() {
  const std::filesystem::path file = temp_db();
  run_device_tests(file);

  run_generic_import_case();

  run_legacy_database_case();

  run_password_hashing_case();

  {
    const std::filesystem::path dir = temp_db().parent_path();
    run_user_service_case(dir);
    check_db_closed(dir);
    std::filesystem::remove_all(dir);
    CHECK(!std::filesystem::exists(dir));
  }

  {
    // 中文路径：种子文件名按「磁盘上的目录项码元」比，不看界面显示。
    const std::filesystem::path dir = temp_db().parent_path();
    run_path_encoding_case(dir);
    check_db_closed(dir);
    std::filesystem::remove_all(dir);
    CHECK(!std::filesystem::exists(dir));
  }

  {
    // 备份与恢复：删除一条后可从备份恢复。
    const std::filesystem::path dir = temp_db().parent_path();
    run_backup_case(dir);
    check_db_closed(dir);
    std::filesystem::remove_all(dir);
    CHECK(!std::filesystem::exists(dir));
  }

  {
    // 公司名：默认值回落；自定义按 13 个显示宽度截断（汉字 1，ASCII 0.5）。
    const std::filesystem::path dir = temp_db().parent_path();
    run_company_name_case(dir);
    check_db_closed(dir);
    std::filesystem::remove_all(dir);
    CHECK(!std::filesystem::exists(dir));
  }

  {
    // 导入模板：第一个工作表只有表头，且与导入校验共用同一份常量。
    const std::filesystem::path dir = temp_db().parent_path();
    run_xlsx_template_case(dir);
    check_db_closed(dir);
    std::filesystem::remove_all(dir);
    CHECK(!std::filesystem::exists(dir));
  }

  {
    // M2 硬验收②：同一文件连续导入两次，不覆盖、不合并、不跳过。
    const std::filesystem::path dir = temp_db().parent_path();
    run_xlsx_reimport_case(dir);
    check_db_closed(dir);
    std::filesystem::remove_all(dir);
    CHECK(!std::filesystem::exists(dir));
  }

  {
    // 必填项缺失：只跳过该行并报行号，其余行照常入库。
    const std::filesystem::path dir = temp_db().parent_path();
    run_xlsx_invalid_row_case(dir);
    check_db_closed(dir);
    std::filesystem::remove_all(dir);
    CHECK(!std::filesystem::exists(dir));
  }

  {
    // 合并重复：每组保留最早一条、补空电话、幂等。
    const std::filesystem::path dir = temp_db().parent_path();
    run_dedupe_case(dir);
    check_db_closed(dir);
    std::filesystem::remove_all(dir);
    CHECK(!std::filesystem::exists(dir));
  }

  std::filesystem::remove_all(file.parent_path());
  std::cout << "断言 " << checks << " 条执行，失败 " << failures << " 条，跳过 "
            << skips << " 条\n";
  if (failures) {
    std::cerr << failures << " 项失败\n";
    return 1;
  }
  std::cout << "core tests passed\n";
  return 0;
}

int main() {
  // 未捕获的异常在这里落成一行可读输出：否则 0xC0000409 的 fail-fast
  // 只会留下一个退出码，看不出坏在哪条路径上。
  try {
    return run_all_tests();
  } catch (const std::exception& error) {
    std::cerr << "未捕获异常：" << error.what() << "\n";
    return 1;
  }
}
