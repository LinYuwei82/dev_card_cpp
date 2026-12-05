#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "fns/kernel/command.h"

namespace devcard::shell {

using Json = nlohmann::json;

inline fns::kernel::CommandResult json_result(const Json& value) {
  return value.dump();
}

inline fns::kernel::CommandResult error_result(std::string_view code,
                                                std::string detail) {
  return std::unexpected(fns::kernel::CommandError(
      fns::kernel::Status::InvalidArgument, std::string(code) + ": " + detail));
}

inline fns::kernel::CommandResult failure_result(std::string_view code,
                                                  std::string detail) {
  return std::unexpected(fns::kernel::CommandError(
      fns::kernel::Status::Failed, std::string(code) + ": " + detail));
}

inline fns::kernel::CommandResult not_supported(std::string_view feature) {
  return std::unexpected(fns::kernel::CommandError(
      fns::kernel::Status::NotSupported, std::string(feature) + " 当前平台不可用"));
}

std::optional<std::vector<std::uint8_t>> decode_base64(std::string_view text);
std::string encode_base64(const std::vector<std::uint8_t>& bytes);

}  // namespace devcard::shell
