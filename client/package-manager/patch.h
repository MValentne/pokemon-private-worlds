#ifndef PPW_PACKAGE_PATCH_H
#define PPW_PACKAGE_PATCH_H

#include <QString>
#include <string>

enum class PatchStatus {
    Ok,
    BaseUnreadable,
    BaseMismatch,
    PatchUnreadable,
    UnsupportedFormat,
    CorruptPatch,
    ResultMismatch,
    WriteFailed,
};

// Aplica un parche UPS1 local a la ROM base del usuario. Solo escribe outPath
// (de forma atómica) si los SHA-256 de la base y del resultado coinciden con los
// esperados; nunca sobrescribe la base ni el parche.
PatchStatus applyUPSPatch(const QString& basePath, const QString& patchPath, const QString& outPath,
                          const std::string& expectedBaseSHA256, const std::string& expectedResultSHA256);

#endif // PPW_PACKAGE_PATCH_H
