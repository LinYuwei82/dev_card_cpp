#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "json_codec.h"

namespace {

int failures = 0;

void expect(bool condition, const std::string& message) {
  if (!condition) {
    std::cerr << "FAIL " << message << '\n';
    ++failures;
  }
}

std::string bytes(const std::vector<std::uint8_t>& values) {
  return std::string(values.begin(), values.end());
}

}  // namespace

int main() {
  using devcard::shell::decode_base64;
  using devcard::shell::encode_base64;

  const std::vector<std::vector<std::uint8_t>> samples = {
      {}, {0x00}, {0xff}, {0x41}, {0x41, 0x42}, {0x41, 0x42, 0x43},
      {0x00, 0x01, 0xfe, 0xff, 0x10, 0x80},
  };
  for (const auto& sample : samples) {
    const auto encoded = encode_base64(sample);
    const auto decoded = decode_base64(encoded);
    expect(decoded.has_value(), "decode canonical: " + encoded);
    if (decoded) expect(*decoded == sample, "round trip: " + encoded);
  }

  expect(encode_base64({}) == "", "empty");
  expect(encode_base64({'f'}) == "Zg==", "one byte");
  expect(encode_base64({'f', 'o'}) == "Zm8=", "two bytes");
  expect(encode_base64({'f', 'o', 'o'}) == "Zm9v", "three bytes");
  expect(decode_base64("TWFu") == std::vector<std::uint8_t>{'M', 'a', 'n'},
         "Man vector");

  const std::vector<std::string> invalid = {
      "A", "AAA", "AAAAA", "====", "A===", "AA=A",
      "AB==", "AAB=", "Zm9v=AAAA", "Zm9v\n", "Zm 9v", "Zm9v====",
      "!!!!", "A///=",
  };
  for (const auto& text : invalid) {
    expect(!decode_base64(text).has_value(), "reject invalid: " + text);
  }

  if (failures == 0) std::cout << "base64 codec tests passed\n";
  return failures == 0 ? 0 : 1;
}
