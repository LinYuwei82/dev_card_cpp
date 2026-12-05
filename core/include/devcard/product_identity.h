#pragma once

#include <cstdint>
#include <string_view>

namespace devcard::product {

// DevCard 2.x independent identity. These values intentionally differ from
// 1.x so two installed generations cannot share sessions, locks or backups.
inline constexpr std::string_view kGeneration = "devcard2";
inline constexpr std::string_view kDisplayName = "DevCard 2";
inline constexpr std::string_view kConfigFileName = "devcard2-server.json";
inline constexpr std::string_view kCookieName = "devcard2_sid";
inline constexpr std::string_view kLocalTokenMeta = "devcard2-local-token";
inline constexpr std::string_view kInstanceLockName = "devcard2.lock";
inline constexpr std::string_view kDatabaseMutexPrefix = "Local\\DevCard2-Db-";
inline constexpr std::string_view kWindowsAppId = "DevCard2.YuweiLin";
inline constexpr std::string_view kMacBundleId = "com.yuwei.devcard2";
inline constexpr std::string_view kDataDirectoryName = "DevCard2";

// Stable SQLite application_id: ASCII "DC20" (0x44433230).
inline constexpr std::int32_t kDatabaseApplicationId = 0x44433230;
// A backup must carry both this application id and the expected schema.
inline constexpr int kMinimumBackupSchema = 1;

}  // namespace devcard::product
