#include "web_assets.h"

#include <array>
#include <cctype>

#include "devcard/sha256.h"

namespace devcard {
namespace {

int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool decode_hex(const char* hex, std::size_t expected_size, std::string& output) {
  output.clear();
  output.reserve(expected_size);
  for (std::size_t i = 0; i < expected_size * 2; i += 2) {
    const int high = hex_digit(hex[i]);
    const int low = hex_digit(hex[i + 1]);
    if (high < 0 || low < 0 || hex[i + 2] != '\0' && i + 3 == expected_size * 2) {
      return false;
    }
    output.push_back(static_cast<char>((high << 4) | low));
  }
  return hex[expected_size * 2] == '\0';
}

const EmbeddedWebAsset* find_asset(std::string_view path) {
  for (std::size_t i = 0; i < embedded_web_asset_count(); ++i) {
    const auto& asset = embedded_web_assets()[i];
    if (path == asset.path) return &asset;
  }
  return nullptr;
}

}  // namespace

bool load_embedded_asset(std::string_view path, std::string& bytes,
                         std::string& mime) {
  const auto* asset = find_asset(path);
  if (!asset) return false;
  if (!decode_hex(asset->hex, asset->size, bytes)) return false;
  if (sha256_hex(bytes) != asset->sha256) return false;
  mime = asset->mime;
  return true;
}

std::string embedded_assets_error() {
  if (embedded_web_asset_count() == 0) return "前端资源表为空";
  bool has_index = false;
  for (std::size_t i = 0; i < embedded_web_asset_count(); ++i) {
    const auto& asset = embedded_web_assets()[i];
    if (std::string_view(asset.path).empty() || asset.path[0] != '/') {
      return "资源路径必须以 / 开头";
    }
    std::string bytes;
    std::string mime;
    if (!load_embedded_asset(asset.path, bytes, mime)) {
      return std::string("资源损坏或 SHA256 不符: ") + asset.path;
    }
    has_index = has_index || std::string_view(asset.path) == "/index.html";
  }
  return has_index ? "" : "缺少 /index.html";
}

}  // namespace devcard
