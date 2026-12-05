// 通用 dist 资源的真实 HTTP 契约：内嵌/磁盘、MIME、缓存、令牌和路径安全。
#include <string>
#include <string_view>

#include "asset_test_support.h"
#include "devcard/product_identity.h"
#include "routes.h"
#include "web_assets.h"

namespace {

void expect_content_type(std::string_view path, std::string_view expected) {
  DEVCARD_CHECK(devcard::detail::mime_for_path(path) == expected);
  DEVCARD_CHECK(devcard::detail::mime_for_path(std::string(path) + "?v=1") ==
                expected);
}

void test_mime_types() {
  expect_content_type("/index.html", "text/html; charset=utf-8");
  expect_content_type("/assets/a.js", "text/javascript; charset=utf-8");
  expect_content_type("/assets/a.mjs", "text/javascript; charset=utf-8");
  expect_content_type("/assets/a.css", "text/css; charset=utf-8");
  expect_content_type("/data.json", "application/json; charset=utf-8");
  expect_content_type("/site.webmanifest",
                      "application/manifest+json; charset=utf-8");
  expect_content_type("/icon.svg", "image/svg+xml");
  expect_content_type("/icon.png", "image/png");
  expect_content_type("/logo.jpg", "image/jpeg");
  expect_content_type("/logo.jpeg", "image/jpeg");
  expect_content_type("/favicon.ico", "image/x-icon");
  expect_content_type("/font.woff2", "font/woff2");
  expect_content_type("/font.ttf", "font/ttf");
  expect_content_type("/robots.txt", "text/plain; charset=utf-8");
  expect_content_type("/blob.bin", "application/octet-stream");
}

void test_embedded_http() {
  devcard::test::TempDirectory data("frontend-http-embedded");
  devcard::test::TestServer server(data.path() / "data", 18500);
  DEVCARD_CHECK(server.ok());
  if (!server.ok()) {
    std::cerr << "server startup: " << server.last_error() << '\n';
    return;
  }

  auto client = server.client();
  const auto index = client.Get("/");
  DEVCARD_CHECK(index && index->status == 200);
  if (index) {
    const std::string token_meta =
        "<meta name=\"" +
        std::string(devcard::product::kLocalTokenMeta) +
        "\" content=\"" + server.local_token() + "\">";
    DEVCARD_CHECK(index->body.find(token_meta) != std::string::npos);
    DEVCARD_CHECK(index->get_header_value("Cache-Control") ==
                  "no-cache, no-store, must-revalidate");
    DEVCARD_CHECK(index->get_header_value("X-Content-Type-Options") == "nosniff");
    const auto csp = index->get_header_value("Content-Security-Policy");
    DEVCARD_CHECK(csp.find("connect-src 'self' https: http:") !=
                  std::string::npos);
  }

  for (std::size_t i = 0; i < devcard::embedded_web_asset_count(); ++i) {
    const auto& row = devcard::embedded_web_assets()[i];
    const auto response = client.Get(row.path);
    DEVCARD_CHECK(response && response->status == 200);
    if (!response) continue;
    if (std::string_view(row.path) != "/index.html") {
      if (response->body.size() != row.size) {
        std::cerr << "size mismatch " << row.path << ": "
                  << response->body.size() << " != " << row.size << '\n';
      }
      DEVCARD_CHECK(response->body.size() == row.size);
    }
    DEVCARD_CHECK(response->get_header_value("Content-Type") == row.mime);
    const std::string cache = response->get_header_value("Cache-Control");
    const bool is_font = std::string_view(row.path).starts_with("/fonts/");
    const bool cache_ok = std::string_view(row.path).starts_with("/assets/")
        ? cache == "public, max-age=31536000, immutable"
        : is_font ? cache == "public, max-age=86400"
                  : cache == "no-cache, no-store, must-revalidate";
    if (!cache_ok) {
      std::cerr << "cache mismatch " << row.path << ": " << cache << '\n';
    }
    DEVCARD_CHECK(cache_ok);
  }

  const auto missing = client.Get("/assets/not-present.js");
  DEVCARD_CHECK(missing && missing->status == 404);
  if (missing) {
    DEVCARD_CHECK(missing->body.find("not_found") != std::string::npos);
    DEVCARD_CHECK(missing->get_header_value("Content-Type").find("application/json") == 0);
  }
  for (const char* path : {"/../server/src/web_assets.cpp",
                           "/%2e%2e/server/src/web_assets.cpp",
                           "/..%2fserver/src/web_assets.cpp"}) {
    const auto traversal = client.Get(path);
    DEVCARD_CHECK(traversal && traversal->status == 404);
  }
}

void test_network_does_not_inject_token() {
  if (devcard::private_ipv4_addresses().empty()) return;
  devcard::test::TempDirectory data("frontend-http-network");
  devcard::test::TestServer server(data.path() / "data", 18530, true);
  DEVCARD_CHECK(server.ok());
  if (!server.ok()) return;
  const auto response = server.client().Get("/index.html");
  DEVCARD_CHECK(response && response->status == 200);
  if (response) {
    DEVCARD_CHECK(response->body.find(
                      std::string(devcard::product::kLocalTokenMeta)) ==
                  std::string::npos);
  }
}

void test_disk_mode_and_symlink_escape() {
  devcard::test::TempDirectory root("frontend-http-disk");
  const auto web = root.path() / "dist";
  DEVCARD_CHECK(devcard::test::write_bytes(
      web / "index.html", "<html><head></head><body>disk</body></html>"));
  DEVCARD_CHECK(devcard::test::write_bytes(web / "assets/a.js", "console.log(1)"));
  DEVCARD_CHECK(devcard::test::write_bytes(root.path() / "secret.txt", "secret"));

  devcard::test::TestServer server(root.path() / "data", 18560, false, web);
  DEVCARD_CHECK(server.ok());
  if (!server.ok()) return;
  auto client = server.client();
  const auto index = client.Get("/");
  DEVCARD_CHECK(index && index->status == 200);
  DEVCARD_CHECK(index && index->body.find(">disk<") != std::string::npos);
  const auto script = client.Get("/assets/a.js");
  DEVCARD_CHECK(script && script->status == 200);
  if (script) {
    DEVCARD_CHECK(script->body == "console.log(1)");
    DEVCARD_CHECK(script->get_header_value("Content-Type") ==
                  "text/javascript; charset=utf-8");
  }
  const auto missing = client.Get("/missing.js");
  DEVCARD_CHECK(missing && missing->status == 404);
  const auto traversal = client.Get("/../secret.txt");
  DEVCARD_CHECK(traversal && traversal->status == 404);

  std::error_code error;
  std::filesystem::create_symlink(root.path() / "secret.txt",
                                  web / "linked.txt", error);
  if (!error) {
    const auto linked = client.Get("/linked.txt");
    DEVCARD_CHECK(linked && linked->status == 404);
  } else {
    std::cout << "symlink case skipped: " << error.message() << '\n';
  }
}

}  // namespace

int main() {
  devcard::test::set_font_dir(DEVCARD_WEB_FONTS_DIR);
  try {
    test_mime_types();
    test_embedded_http();
    test_network_does_not_inject_token();
    test_disk_mode_and_symlink_escape();
  } catch (const std::exception& error) {
    std::cerr << "FAIL exception: " << error.what() << '\n';
    return 1;
  }
  if (devcard::test::failures) return 1;
  std::cout << "frontend HTTP tests passed: " << devcard::test::checks
            << " checks\n";
  return 0;
}
