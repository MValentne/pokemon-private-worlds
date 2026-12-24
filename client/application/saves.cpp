#include "application/saves.h"

#include <chrono>
#include <filesystem>
#include <system_error>

namespace {

std::string timestampSuffix() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

} // namespace

bool backupSave(const std::string& savePath) {
    if (savePath.empty()) {
        return false;
    }

    std::error_code ec;
    const std::filesystem::path source(savePath);
    if (!std::filesystem::is_regular_file(source, ec) || ec) {
        return false;
    }
    if (std::filesystem::file_size(source, ec) == 0 || ec) {
        return false;
    }

    const std::string backup = source.string() + ".bak." + timestampSuffix();
    std::filesystem::copy_file(source, backup, std::filesystem::copy_options::overwrite_existing, ec);
    return !ec;
}
