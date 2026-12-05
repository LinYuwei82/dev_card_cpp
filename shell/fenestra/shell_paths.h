#pragma once

#include <filesystem>
#include <string>

namespace devcard::shell {

std::string quote_posix(const std::string& value);
void open_in_file_manager(const std::filesystem::path& path);
void open_external_url(const std::string& url);

}  // namespace devcard::shell
