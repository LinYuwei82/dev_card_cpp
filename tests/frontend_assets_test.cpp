// Vite 通用资源 manifest 的完整性和路径契约。
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>

#include "devcard/product_identity.h"
#include "devcard/sha256.h"
#include "font_manifest.h"
#include "web_assets.h"

namespace {

int failures = 0;

#define CHECK(condition)                                                        \
  do {                                                                          \
    if (!(condition)) {                                                         \
      std::cerr << "FAIL " << __LINE__ << ": " #condition << '\n';             \
      ++failures;                                                               \
    }                                                                           \
  } while (false)

void test_manifest() {
  CHECK(devcard::embedded_assets_error().empty());
  CHECK(devcard::embedded_web_asset_count() >= 5);
  bool index = false;
  bool hashed_js = false;
  for (std::size_t i = 0; i < devcard::embedded_web_asset_count(); ++i) {
    const auto& row = devcard::embedded_web_assets()[i];
    const std::string path = row.path;
    CHECK(path.starts_with('/'));
    CHECK(path.find("..") == std::string::npos);
    std::string bytes;
    std::string mime;
    CHECK(devcard::load_embedded_asset(path, bytes, mime));
    CHECK(!mime.empty());
    index = index || path == "/index.html";
    hashed_js = hashed_js || (path.starts_with("/assets/") && path.ends_with(".js"));
  }
  CHECK(index);
  CHECK(hashed_js);
}

void test_missing_and_traversal() {
  std::string bytes;
  std::string mime;
  CHECK(!devcard::load_embedded_asset("/assets/not-present.js", bytes, mime));
  CHECK(!devcard::load_embedded_asset("/../server.cpp", bytes, mime));
  CHECK(!devcard::load_embedded_asset("", bytes, mime));
}

std::string read_file(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(input),
                     std::istreambuf_iterator<char>());
}

void test_font_sources_match_manifest() {
  for (const auto& spec : devcard::kEmbeddedFonts) {
    const auto source = std::filesystem::path(DEVCARD_WEB_FONTS_DIR) / spec.name;
    const std::string bytes = read_file(source);
    CHECK(bytes.size() == spec.bytes);
    CHECK(devcard::sha256_hex(bytes) == spec.sha256);
  }
}

void test_generated_rows_are_not_placeholders() {
  std::string html;
  std::string mime;
  CHECK(devcard::load_embedded_asset("/index.html", html, mime));
  CHECK(html.find("/src/main.ts") == std::string::npos);
  CHECK(html.find("/assets/") != std::string::npos);
  CHECK(html.find(devcard::product::kLocalTokenMeta) == std::string::npos);
}

}  // namespace

int main() {
  try {
    test_manifest();
    test_missing_and_traversal();
    test_font_sources_match_manifest();
    test_generated_rows_are_not_placeholders();
  } catch (const std::exception& error) {
    std::cerr << "FAIL exception: " << error.what() << '\n';
    return 1;
  }
  if (failures) return 1;
  std::cout << "frontend asset tests passed ("
            << devcard::embedded_web_asset_count() << " files)\n";
  return 0;
}
