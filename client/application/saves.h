#ifndef PPW_APPLICATION_SAVES_H
#define PPW_APPLICATION_SAVES_H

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

#endif // PPW_APPLICATION_SAVES_H
