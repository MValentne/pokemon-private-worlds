#ifndef PPW_LINK_LINK_PIPE_H
#define PPW_LINK_LINK_PIPE_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

// Lo que viaja entre los dos jugadores.
struct LinkPacket {
    enum class Kind : uint8_t { Hello, Start, Words };
    Kind kind = Kind::Hello;
    uint32_t epoch = 0; // cuántas veces se ha establecido el enlace
    uint32_t cycle = 0;
    std::array<uint16_t, 8> words{}; // Hello usa solo la primera
};

// Retraso en cuadros para una ida y vuelta medida (la peor, para cubrir la
// variación): la ida más 2 cuadros de margen, entre 2 y 60.
inline int linkDelayFrames(int roundTripMs) {
    const double frames = roundTripMs / 2.0 * 59.7275 / 1000.0;
    const int whole = static_cast<int>(frames);
    return std::clamp(whole + (frames > whole ? 3 : 2), 2, 60);
}

// Cuenta cuánto lleva el juego parado esperando al otro.
class LinkWatchdog {
public:
    bool expired(bool advanced, int64_t nowMs) {
        if (advanced) since_ = -1;
        else if (since_ < 0) since_ = nowMs;
        return since_ >= 0 && nowMs - since_ > 5000;
    }

private:
    int64_t since_ = -1;
};

// Cable link entre dos juegos que no comparten reloj, sin red ni emulador.
//
// El juego transmite en ciclos de 9 transferencias por cuadro: una suma de
// control y 8 palabras de orden. Las palabras del ciclo n de los dos jugadores
// se entregan a ambos en el ciclo n + delayFrames, así ven lo mismo.
class LinkPipe {
public:
    // localId 0 es el principal, 1 el secundario.
    LinkPipe(int localId, int delayFrames);
    int localId() const { return localId_; }

    // Palabra local de la transferencia en curso. Devuelve {principal, secundario},
    // o nullopt (sin cambiar nada) si todavía falta el paquete del otro.
    std::optional<std::array<uint16_t, 2>> transfer(uint16_t localWord);
    void receive(const LinkPacket& packet);
    std::vector<LinkPacket> takeOutgoing();

    bool handshaking() const;
    // El otro está saludando o ya avisó del arranque: el secundario puede transferir.
    bool peerGreeting() const;
    // false si el próximo cuadro tiene que esperar al otro. Cuenta el ciclo que
    // ese cuadro pueda empezar; necesita un retraso de 2 o más para no trabarse.
    bool ready() const;
    // El juego cerró el enlace.
    void close();
    // Llamar una vez por cuadro: olvida los saludos viejos.
    void tickFrame();

private:
    static constexpr uint16_t kSlaveHello = 0xB9A0;
    static constexpr uint16_t kStart = 0x8FFF;
    static constexpr int kHelloFrames = 30;
    using Key = std::pair<uint32_t, uint32_t>; // época, ciclo
    using Words = std::array<uint16_t, 8>;

    std::array<uint16_t, 2> greet(uint16_t localWord);
    void open(uint32_t epoch);
    bool hasPeerCycle(uint32_t cycle) const;

    int localId_;
    uint32_t delay_;
    bool established_ = false;
    uint32_t epoch_ = 0;
    uint32_t index_ = 0; // transferencias desde que se estableció
    uint16_t sum_ = 0;
    std::optional<uint16_t> peerHello_;
    int helloAge_ = 0;
    uint32_t pendingStart_ = 0;
    std::map<uint32_t, Words> own_;
    std::map<Key, Words> peer_;
    std::vector<LinkPacket> outgoing_;
};

#endif // PPW_LINK_LINK_PIPE_H
