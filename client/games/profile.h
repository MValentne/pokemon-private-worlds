#ifndef PPW_CLIENT_GAMES_PROFILE_H
#define PPW_CLIENT_GAMES_PROFILE_H

#include <QColor>
#include <QString>
#include <cstdint>
#include <string>
#include <vector>

#include "adapters/gba/gen3/gen3_adapter.h"

// De dónde sale el cuadro quieto de un modo.
enum class StandFrames {
    Sheet, // cuadros 0, 1 y 2 del gráfico: abajo, arriba, izquierda
    None,  // comparte los de otro modo (correr usa los de caminar)
    Anim,  // el último cuadro de cada animación (p. ej. pesca)
};

struct PlayerModeSprites {
    std::string mode; // walk, run, mach_bike, acro_bike, surf, field_move, fishing
    uint32_t maleEntry = 0;
    uint32_t femaleEntry = 0;
    uint32_t anim = 0; // animación hacia abajo; le siguen arriba, izquierda y derecha
    bool directional = true;
    StandFrames stand = StandFrames::Sheet;
    uint32_t lookEntry = 0; // puesto de este modo dentro de cada aspecto elegible
};

// Un aspecto elegible además de los dos géneros (Radical Red).
struct PlayerLook {
    uint16_t value = 0; // lo que guarda el juego al elegirlo
    uint32_t gfx = 0;   // primer puntero de sus gráficos, uno por lookEntry
};

struct PlayerSprites {
    uint32_t gfxTable = 0;
    uint32_t paletteTable = 0;
    uint32_t surfMountTemplate = 0;
    uint16_t surfMountPaletteTag = 0; // 0: la que diga la plantilla
    uint16_t surfMountFemalePaletteTag = 0; // 0: la misma que él
    std::vector<PlayerModeSprites> modes;
    std::vector<PlayerLook> looks;
};

// Todo lo que el cliente necesita saber de una ROM concreta.
struct GameProfile {
    QString id;      // package_id que se envía al servidor
    QString name;    // nombre que ve el jugador
    QString version; // package_version
    QString sha256;  // ROM que se ejecuta
    QString savePrefix;
    QColor color;    // distintivo en la lista de salas
    GameMemory memory;
    PlayerSprites sprites;
    uint32_t bikeStepMs = 64; // lo que tarda la bici en avanzar una casilla
    bool link = false; // intercambio y combate por cable probados
};

#endif
