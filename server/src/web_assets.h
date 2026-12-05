#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace devcard {

struct EmbeddedWebAsset {
  const char* path;
  const char* mime;
  // Hexadecimal bytes, generated from the exact dist file.
  const char* hex;
  std::size_t size;
  const char* sha256;
};

const EmbeddedWebAsset* embedded_web_assets();
std::size_t embedded_web_asset_count();

// Decodes one embedded asset. Returns false for an unknown path or malformed
// generated hex. The decoded bytes are checked against size and SHA256.
bool load_embedded_asset(std::string_view path, std::string& bytes,
                         std::string& mime);

// Validates every generated row and its hash before the server starts.
std::string embedded_assets_error();

}  // namespace devcard
