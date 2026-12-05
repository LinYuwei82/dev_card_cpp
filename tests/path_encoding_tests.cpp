#include "core_test_fixture.h"

// 中文路径判据：只看磁盘上实际的目录项码元，不看 path / 界面怎么显示。
// Windows 上 path 的窄字符构造按 ACP（简中即 GBK）解释字节，源码里的 UTF-8
// 会落成 13 个乱码码元（9352 6FC6 E750 7490 FE40 5F7F 9359 FF44 62A4 002E ...），
// 而正确值是 10 个码元。这条用例在 Windows 上必须红过一次，否则等于没测。
void run_path_encoding_case(const std::filesystem::path& dir) {
  const std::string expected = "初始账号密码.txt";
  CHECK(utf8_codepoints(expected) == 10);
  // 夹具目录必须真的带非 ASCII 段，否则下面几条在 ASCII 路径下等于没测。
  CHECK(devcard::path_to_utf8(dir).find("样张-📇") != std::string::npos);
  CHECK(std::filesystem::exists(dir));

  // 1) 内存里来回一趟不能变形（Windows 上这里就会暴露 ACP 解释）。
  CHECK(devcard::path_to_utf8(devcard::path_from_utf8(expected)) == expected);
  // ACP（GBK）表达不了 emoji：这条能区分「按 UTF-8 转」和「按 ACP 转」。
  const std::string emoji = "样张-📇.pdf";
  CHECK(devcard::path_to_utf8(devcard::path_from_utf8(emoji)) == emoji);

  {
    auto db_owner = devcard::open_sqlite_db(dir / "devicedb.db");
    devcard::Db& db = *db_owner;
    devcard::migrate(db);
    const devcard::SeedResult seed = devcard::seed_default_users(db, dir);
    CHECK(seed.seeded);

    // 2) 种子文件名的码元必须与常量逐码点一致。
    CHECK(devcard::path_to_utf8(seed.password_file.filename()) == expected);

    // 3) 再对着枚举出来的目录项核一遍：这是「落盘」而不是「内存里看着对」。
    bool found = false;
    bool mojibake = false;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
      const std::string name = devcard::path_to_utf8(entry.path().filename());
      if (name == expected) found = true;
      if (name.find("初始账号密码.txt") == std::string::npos &&
          name.find(".txt") != std::string::npos) {
        mojibake = true;
      }
    }
    CHECK(found);
    CHECK(!mojibake);
  }

  // 5) 宽→窄→宽往返的退化检查（`path.string() + "-wal"` vs 在 path 上 `+=`）。
  //    POSIX：窄编码就是 UTF-8，两种写法必然相等；
  //    Windows/ACP：`.string()` 走当前码页，ACP 表达不了的段不是「改坏」，而是
  //    直接抛 std::system_error（实测 what()：No mapping for the Unicode character
  //    exists in the target multi-byte code page）——本夹具带 emoji，必走 catch。
  //    不接住会把整个二进制带崩（0xC0000409），红的原因反而看不出是编码问题。
  const std::filesystem::path db_file = dir / "devicedb.db";
  std::filesystem::path direct_wal = db_file;
  direct_wal += "-wal";
  // 旧写法在非 ASCII 路径上有两种退化：POSIX 上返回错误字节，Windows 上
  // .string() 直接抛「目标代码页无法表示的字符」。两种都算旧写法不可用，
  // 不能让它把整个用例打崩，更不能把「抛错」当成「通过」。
  bool legacy_threw = false;
  std::filesystem::path legacy_wal;
  try {
    legacy_wal = std::filesystem::path(db_file.string() + "-wal");
  } catch (const std::exception&) {
    // MSVC 的窄转换失败抛的是 system_error 一系，不是 filesystem_error；
    // 按 std::exception 兜住，免得整条用例 fail-fast 成 0xC0000409。
    legacy_threw = true;
  }
  if (legacy_threw) {
    // 这条分支不断言（旧写法在该平台直接抛），但必须计数：否则「断言数」与实际
    // 执行数对不上，看输出也分不清是跳过还是漏跑。
    ++skips;
    std::cout << "SKIP 宽→窄→宽：Windows 上 path::string() 对非 ASCII 路径直接抛错，"
                 "旧写法不可用" << std::endl;
  } else {
    CHECK(legacy_wal == direct_wal);
  }
  CHECK(direct_wal.parent_path() == db_file.parent_path());
  CHECK(devcard::path_to_utf8(direct_wal.parent_path()) ==
        devcard::path_to_utf8(db_file.parent_path()));

  // 6) `+=` 的结果要落在真实目录里：写出来再按目录项核对，而不是只看内存。
  {
    std::ofstream probe(direct_wal, std::ios::binary);
    probe << "x";
    probe.close();
    bool wal_found = false;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
      if (devcard::path_to_utf8(entry.path().filename()) == "devicedb.db-wal") {
        wal_found = true;
      }
    }
    CHECK(wal_found);
    std::filesystem::remove(direct_wal);
  }

  // 4) 删除也要按同一套码元命中，不能删出个「看起来删了」。
  devcard::remove_seed_password_file(dir);
  CHECK(!std::filesystem::exists(dir / devcard::path_from_utf8(expected)));
}
