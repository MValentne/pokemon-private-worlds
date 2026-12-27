#ifndef PPW_APPLICATION_SAVES_H
#define PPW_APPLICATION_SAVES_H

#include <cstddef>
#include <string>

enum class SaveFileStatus {
    Missing,
    Valid,
    Empty,
    NotRegular,
    TooLarge,
    IOError,
};

// Valida que la ruta de guardado GBA (.sav) sea ausente o un archivo regular
// con tamaño plausible antes de asociarla al core.
SaveFileStatus validateSaveFile(const std::string& savePath);

// Crea una copia <savePath>.bak.<timestamp_ms> antes de escribir un guardado.
// Devuelve false si el archivo no existe, está vacío o no se pudo copiar.
bool backupSave(const std::string& savePath);

// Copia <savePath>.cable.<timestamp_ms> antes de conectar el cable y deja solo
// las últimas keep. true también si no hay partida que copiar.
bool backupBeforeCable(const std::string& savePath, size_t keep = 5);

#endif // PPW_APPLICATION_SAVES_H
