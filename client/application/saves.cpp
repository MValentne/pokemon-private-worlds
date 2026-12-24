#include "application/saves.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <system_error>

namespace {

constexpr uintmax_t kMaxGBASaveBytes = 256u * 1024u;

std::string timestampSuffix() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

} // namespace

SaveFileStatus validateSaveFile(const std::string& savePath) {
    if (savePath.empty()) {
        return SaveFileStatus::IOError;
    }

    std::error_code ec;
    const std::filesystem::path source(savePath);
    const auto status = std::filesystem::status(source, ec);
    if (ec) {
        if (ec == std::errc::no_such_file_or_directory) {
            return SaveFileStatus::Missing;
        }
        return SaveFileStatus::IOError;
    }
    if (!std::filesystem::exists(status)) {
        return SaveFileStatus::Missing;
    }
    if (!std::filesystem::is_regular_file(status)) {
        return SaveFileStatus::NotRegular;
    }
    const uintmax_t size = std::filesystem::file_size(source, ec);
    if (ec) {
        return SaveFileStatus::IOError;
    }
    if (size == 0) {
        return SaveFileStatus::Empty;
    }
    if (size > kMaxGBASaveBytes) {
        return SaveFileStatus::TooLarge;
    }
    return SaveFileStatus::Valid;
}

bool backupSave(const std::string& savePath) {
    if (validateSaveFile(savePath) != SaveFileStatus::Valid) {
        return false;
    }

    std::error_code ec;
    const std::filesystem::path source(savePath);
    const std::string backup = source.string() + ".bak." + timestampSuffix();
    std::filesystem::copy_file(source, backup, std::filesystem::copy_options::overwrite_existing, ec);
    return !ec;
}
