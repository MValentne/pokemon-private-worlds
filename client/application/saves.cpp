#include "application/saves.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <system_error>
#include <vector>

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

bool backupBeforeCable(const std::string& savePath, size_t keep) {
    const SaveFileStatus status = validateSaveFile(savePath);
    if (status == SaveFileStatus::Missing || status == SaveFileStatus::Empty) return true;
    if (status != SaveFileStatus::Valid) return false;

    std::error_code ec;
    const std::filesystem::path source(savePath);
    const std::string prefix = source.filename().string() + ".cable.";
    std::filesystem::copy_file(source, source.string() + ".cable." + timestampSuffix(),
                               std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) return false;

    // Solo se borran copias del cable; las de cada carga no se tocan.
    std::vector<std::filesystem::path> copies;
    const std::filesystem::path folder = source.has_parent_path() ? source.parent_path() : ".";
    for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (entry.path().filename().string().rfind(prefix, 0) == 0) copies.push_back(entry.path());
    }
    std::sort(copies.begin(), copies.end()); // la marca de tiempo ordena por antigüedad
    for (size_t i = 0; i + keep < copies.size(); ++i) std::filesystem::remove(copies[i], ec);
    return true;
}
