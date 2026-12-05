#include <string>
#include <string_view>

namespace devcard::detail {

std::string mime_for_path(std::string_view path) {
  const auto question = path.find('?');
  if (question != std::string_view::npos) path = path.substr(0, question);
  const auto dot = path.rfind('.');
  const auto extension = dot == std::string_view::npos ? "" : path.substr(dot + 1);
  if (extension == "html") return "text/html; charset=utf-8";
  if (extension == "js" || extension == "mjs") return "text/javascript; charset=utf-8";
  if (extension == "css") return "text/css; charset=utf-8";
  if (extension == "json") return "application/json; charset=utf-8";
  if (extension == "webmanifest") return "application/manifest+json; charset=utf-8";
  if (extension == "svg") return "image/svg+xml";
  if (extension == "png") return "image/png";
  if (extension == "jpg" || extension == "jpeg") return "image/jpeg";
  if (extension == "gif") return "image/gif";
  if (extension == "webp") return "image/webp";
  if (extension == "ico") return "image/x-icon";
  if (extension == "woff") return "font/woff";
  if (extension == "woff2") return "font/woff2";
  if (extension == "ttf") return "font/ttf";
  if (extension == "txt") return "text/plain; charset=utf-8";
  return "application/octet-stream";
}

}  // namespace devcard::detail
