#include "routes.h"

#include <filesystem>
#include <fstream>
#include <string>

#include "devcard/product_identity.h"
#include "devcard/settings.h"
#include "logo_store.h"
#include "web_assets.h"

namespace devcard {
namespace detail {
namespace {

std::string read_file(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) return {};
  return std::string(std::istreambuf_iterator<char>(input),
                     std::istreambuf_iterator<char>());
}

bool safe_relative_path(std::string_view path) {
  if (path.empty() || path.front() != '/') return false;
  const auto relative = std::filesystem::path(path.substr(1));
  if (relative.is_absolute()) return false;
  for (const auto& part : relative) {
    if (part == ".." || part == "." || part.empty()) return false;
  }
  return true;
}

void set_cache_headers(httplib::Response& response, std::string_view path) {
  const bool immutable = path.find("/assets/") == 0;
  response.set_header("Cache-Control", immutable
      ? "public, max-age=31536000, immutable"
      : "no-cache, no-store, must-revalidate");
  response.set_header("X-Content-Type-Options", "nosniff");
}

bool serve_disk_asset(const ServerState& state, const std::string& path,
                      httplib::Response& response) {
  if (state.web_dir.empty() || !safe_relative_path(path)) return false;
  const auto root = std::filesystem::weakly_canonical(state.web_dir);
  const auto candidate = std::filesystem::weakly_canonical(root / path.substr(1));
  auto nested = candidate;
  bool inside = false;
  while (nested != nested.root_path()) {
    if (nested == root) { inside = true; break; }
    nested = nested.parent_path();
  }
  if (!inside || !std::filesystem::is_regular_file(candidate)) return false;
  const std::string bytes = read_file(candidate);
  if (bytes.empty()) return false;
  response.set_content(bytes, detail::mime_for_path(path));
  set_cache_headers(response, path);
  return true;
}

void serve_embedded_asset(const std::string& path, httplib::Response& response) {
  std::string bytes;
  std::string mime;
  if (!load_embedded_asset(path, bytes, mime)) {
    throw AppError("not_found", "资源不存在");
  }
  response.set_content(bytes, mime);
  set_cache_headers(response, path);
}

}  // namespace

std::string inject_desktop_runtime(std::string html, const ServerState& state,
                                   bool fenestra_ipc) {
  if (state.network && !fenestra_ipc) return html;
  const std::string marker = "<head>";
  const std::string meta =
      "<meta name=\"" + std::string(product::kLocalTokenMeta) +
      "\" content=\"" + state.local_token + "\">";
  const auto position = html.find(marker);
  if (position == std::string::npos) html = meta + html;
  else html.insert(position + marker.size(), meta);
  if (fenestra_ipc) {
    // Fenestra 的 CSP 禁止内联脚本；固定 IPC 客户端作为同源外部资源。
    const std::string client = "<script src=\"/fns-ipc.js\"></script>";
    const auto head_end = html.find("</head>");
    if (head_end == std::string::npos) html += client;
    else html.insert(head_end, client);
  }
  return html;
}

void register_asset_routes(ServerState& state, bool fenestra_ipc) {
  const auto handler = [&state, fenestra_ipc](const httplib::Request& request,
                                httplib::Response& response) {
    const std::string path = request.path;
    if (path == "/fns-ipc.js" && !state.desktop_ipc_client_js.empty()) {
      response.set_content(state.desktop_ipc_client_js,
                           "text/javascript; charset=utf-8");
      response.set_header("Cache-Control", "public, max-age=86400");
      response.set_header("X-Content-Type-Options", "nosniff");
      return;
    }

    if (path == "/company-logo") {
      const auto setting = get_setting(*state.db, kLogoSettingKey);
      const auto custom = state.data_dir / setting;
      const auto bytes = safe_logo_relative(setting)
          ? read_file_bytes(custom) : std::string{};
      if (!bytes.empty()) {
        const bool png = setting.ends_with(".png");
        response.set_content(bytes, png ? "image/png" : "image/jpeg");
        response.set_header("Cache-Control", "no-cache");
        return;
      }
      response.set_content(logo_jpeg(), "image/jpeg");
      response.set_header("Cache-Control", "no-cache");
      return;
    }
    if (path.rfind("/fonts/", 0) == 0) {
      const auto name = std::filesystem::path(path).filename().string();
      if (name.find("..") != std::string::npos || name.find('/') != std::string::npos) {
        throw AppError("bad_path", "非法字体路径");
      }
      const auto file = state.font_dir / name;
      const auto bytes = read_file(file);
      if (bytes.empty()) throw AppError("font_missing", "字体不存在");
      response.set_content(bytes, "font/ttf");
      response.set_header("Cache-Control", "public, max-age=86400");
      return;
    }

    if (path == "/" || path == "/index.html") {
      const auto index_path = state.web_dir.empty()
          ? std::filesystem::path{}
          : state.web_dir / "index.html";
      std::string html = index_path.empty() ? "" : read_file(index_path);
      if (html.empty() && !index_path.empty()) {
        throw AppError("web_assets_missing", "开发前端目录缺少 index.html");
      }
      if (html.empty()) {
        std::string mime;
        if (!load_embedded_asset("/index.html", html, mime)) {
          throw AppError("web_assets_missing", "内嵌 index.html 损坏");
        }
      }
      response.set_content(inject_desktop_runtime(html, state, fenestra_ipc),
                           "text/html; charset=utf-8");
      set_cache_headers(response, "/index.html");
      return;
    }

    if (serve_disk_asset(state, path, response)) return;
    serve_embedded_asset(path, response);
  };

  (void)handler;
  state.server.Get(R"(/(?!api/).*)", handler);
}

}  // namespace detail
}  // namespace devcard
