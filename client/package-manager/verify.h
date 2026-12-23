#ifndef PPW_PACKAGE_VERIFIER_H
#define PPW_PACKAGE_VERIFIER_H

#include <string>

// Verificación local del SHA-256 del ROM resultante antes de cargarlo.
class PackageVerifier {
public:
    bool matches(const std::string& path, const std::string& expectedSHA256);
};

#endif // PPW_PACKAGE_VERIFIER_H
