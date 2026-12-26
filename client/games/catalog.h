#ifndef PPW_CLIENT_GAMES_CATALOG_H
#define PPW_CLIENT_GAMES_CATALOG_H

#include <QByteArray>
#include <vector>

#include "client/games/profile.h"

// Juegos soportados, descritos en catalog.json. Añadir un hack o una ROM
// original de 3.ª generación es añadir una entrada allí.
const std::vector<GameProfile>& gameCatalog();
const GameProfile* findGameBySha256(const QString& sha256);
const GameProfile* findGameById(const QString& id);

// Las entradas incompletas se descartan.
std::vector<GameProfile> parseGameCatalog(const QByteArray& json);

#endif
