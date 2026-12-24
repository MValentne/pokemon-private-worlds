#ifndef PPW_APPLICATION_SAVES_H
#define PPW_APPLICATION_SAVES_H

#include <string>

// Crea una copia <savePath>.bak.<timestamp_ms> antes de escribir un guardado.
// Devuelve false si el archivo no existe, está vacío o no se pudo copiar.
bool backupSave(const std::string& savePath);

#endif // PPW_APPLICATION_SAVES_H
