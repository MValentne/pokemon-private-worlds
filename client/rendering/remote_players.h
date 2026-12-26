#ifndef PPW_CLIENT_RENDERING_REMOTE_PLAYERS_H
#define PPW_CLIENT_RENDERING_REMOTE_PLAYERS_H

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "client/networking/session.h"

// Cómo animar a un jugador remoto en un instante.
struct PlayerMotion {
    bool moving = false;   // animar (avanza o camina contra una pared)
    bool stepping = false; // se está desplazando entre casillas
    uint64_t elapsed_ms = 0;
};

// Mantiene la presencia de jugadores remotos y calcula qué sprites
// deben dibujarse sobre el frame del emulador (solo en el mismo mapa).
class RemotePlayerLayer {
public:
    void updateLocal(const GameState& local, uint64_t now_ms = 0);
    // Posición (en casillas) de la cámara: la del jugador local, suavizada.
    std::pair<double, double> cameraPosition(uint64_t now_ms) const;
    PlayerMotion motion(const std::string& playerId, uint64_t now_ms) const;
    void onPlayerStateUpdate(const PlayerState& player);
    void removePlayer(const std::string& playerId);
    void pruneStale(uint64_t now_ms, uint64_t timeout_ms = 3000);
    std::vector<PlayerState> visiblePlayers() const;
    std::pair<double, double> interpolate(const PlayerState& player, uint64_t now_ms) const;

private:
    // Desplazamiento en curso entre dos casillas, y desde cuándo se mueve.
    struct Track {
        double fromX = 0, fromY = 0, toX = 0, toY = 0;
        uint64_t startMs = 0;
        uint64_t durationMs = 0;
        uint64_t movingSinceMs = 0;

        std::pair<double, double> at(uint64_t now_ms) const;
        // Margen tras el paso para cubrir el desfase entre mensajes.
        bool stepping(uint64_t now_ms) const { return durationMs > 0 && now_ms < startMs + durationMs + 100; }
    };

    static void advance(Track& track, const GameState& previous, const GameState& next, uint64_t now_ms);

    GameState local_{};
    bool hasLocal_ = false;
    Track camera_;
    std::map<std::string, PlayerState> players_;
    std::map<std::string, Track> tracks_;
};

#endif // PPW_CLIENT_RENDERING_REMOTE_PLAYERS_H
