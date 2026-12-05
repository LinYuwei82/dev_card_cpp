#include "json_codec.h"

#include <array>

namespace devcard::shell {
namespace {

constexpr std::string_view kAlphabet =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int value_of(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

}  // namespace

std::optional<std::vector<std::uint8_t>> decode_base64(std::string_view text) {
  if (text.size() % 4 != 0) return std::nullopt;
  std::vector<std::uint8_t> out;
  out.reserve(text.size() * 3 / 4);
  for (std::size_t i = 0; i < text.size(); i += 4) {
    const bool last = i + 4 == text.size();
    const char c0 = text[i];
    const char c1 = text[i + 1];
    const char c2 = text[i + 2];
    const char c3 = text[i + 3];
    const bool pad2 = c2 == '=';
    const bool pad3 = c3 == '=';
    if ((pad2 || pad3) && !last) return std::nullopt;
    if (pad2 && !pad3) return std::nullopt;
    const int v0 = value_of(c0);
    const int v1 = value_of(c1);
    const int v2 = pad2 ? 0 : value_of(c2);
    const int v3 = pad3 ? 0 : value_of(c3);
    if (v0 < 0 || v1 < 0 || v2 < 0 || v3 < 0) return std::nullopt;
    // 规范 Base64 的未使用尾位必须为零，避免同一内容有多种编码。
    if (pad2 && (v1 & 0x0f) != 0) return std::nullopt;
    if (!pad2 && pad3 && (v2 & 0x03) != 0) return std::nullopt;
    out.push_back(static_cast<std::uint8_t>((v0 << 2) | (v1 >> 4)));
    if (!pad2) out.push_back(static_cast<std::uint8_t>((v1 << 4) | (v2 >> 2)));
    if (!pad3) out.push_back(static_cast<std::uint8_t>((v2 << 6) | v3));
  }
  return out;
}

std::string encode_base64(const std::vector<std::uint8_t>& bytes) {
  std::string out;
  out.reserve((bytes.size() + 2) / 3 * 4);
  for (std::size_t i = 0; i < bytes.size(); i += 3) {
    const std::uint32_t b0 = bytes[i];
    const std::uint32_t b1 = i + 1 < bytes.size() ? bytes[i + 1] : 0;
    const std::uint32_t b2 = i + 2 < bytes.size() ? bytes[i + 2] : 0;
    const std::uint32_t bits = (b0 << 16) | (b1 << 8) | b2;
    out.push_back(kAlphabet[(bits >> 18) & 63]);
    out.push_back(kAlphabet[(bits >> 12) & 63]);
    out.push_back(i + 1 < bytes.size() ? kAlphabet[(bits >> 6) & 63] : '=');
    out.push_back(i + 2 < bytes.size() ? kAlphabet[bits & 63] : '=');
  }
  return out;
}

}  // namespace devcard::shell
