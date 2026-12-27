#ifndef PPW_LINK_DIRECT_START_H
#define PPW_LINK_DIRECT_START_H

#include <cstdint>

// Acceso a la memoria del juego en marcha.
struct GameBus {
    virtual ~GameBus() = default;
    virtual uint8_t load8(uint32_t address) = 0;
    virtual void store8(uint32_t address, uint8_t value) = 0;
    uint16_t load16(uint32_t a) { return static_cast<uint16_t>(load8(a) | load8(a + 1) << 8); }
    uint32_t load32(uint32_t a) { return load16(a) | static_cast<uint32_t>(load16(a + 2)) << 16; }
    void store16(uint32_t a, uint16_t v) {
        store8(a, static_cast<uint8_t>(v));
        store8(a + 1, static_cast<uint8_t>(v >> 8));
    }
    void store32(uint32_t a, uint32_t v) {
        store16(a, static_cast<uint16_t>(v));
        store16(a + 2, static_cast<uint16_t>(v >> 16));
    }
};

// Pokémon Emerald (USA, Europe): ver docs/reverse-engineering/emerald.md.
// Las funciones llevan el bit Thumb.
namespace emerald {
constexpr uint32_t kCallback1 = 0x030022C0, kOverworldInput = 0x08085E05; // gMain.callback1
constexpr uint32_t kCallback2 = 0x030022C4, kOverworld = 0x08085E5D;
constexpr uint32_t kControlsLocked = 0x03000F2C, kScriptStatus = 0x03000E38, kScriptContext = 0x03000E40;
constexpr uint8_t kScriptStopped = 2;
constexpr uint32_t kScriptCommands = 0x081DB67C, kScriptCommandsEnd = 0x081DBA08;
constexpr uint32_t kFreeRam = 0x0203FF00; // sin usar por el juego: aquí va el guion
constexpr uint32_t kPartyCount = 0x020244E9;
constexpr uint32_t kLinkType = 0x020229C6, kSpecialVar8004 = 0x020375E0;
constexpr uint32_t kReceivedPlayers = 0x03003124, kLinkStatus = 0x030030E0, kAdvanceLink = 0x03003144;
constexpr uint32_t kLinkCallback = 0x03003140;
constexpr uint32_t kLinkPlayers = 0x020229E8, kSavedLinkPlayers = 0x02022A74;
constexpr uint32_t kSavedPlayerCount = 0x03003100, kSavedMultiplayerId = 0x03003120;
constexpr uint32_t kTasks = 0x03005E00;
constexpr uint32_t kSavePlayerParty = 0x08076D8D, kHealPlayerParty = 0x080F9181, kOpenLink = 0x08009735;
constexpr uint32_t kCloseLink = 0x080097E9, kSetCloseLinkCallback = 0x0800AC35;
constexpr uint32_t kTradeTask = 0x080B37FD, kBattleTask = 0x080B32B5;
} // namespace emerald

// Empieza un intercambio o un combate desde el mapa haciendo lo mismo que el
// mostrador del cable, y devuelve al jugador donde estaba.
class DirectStart {
public:
    enum class Phase { Idle, Linking, Playing, Closing, Done, Failed };

    // Caminando libre: ni menú, ni escena, ni combate, ni otro enlace.
    static bool isFree(GameBus& bus) {
        using namespace emerald;
        return bus.load32(kCallback1) == kOverworldInput && bus.load32(kCallback2) == kOverworld && !bus.load8(kControlsLocked) &&
               bus.load8(kScriptStatus) == kScriptStopped && bus.load8(kPartyCount) > 0 &&
               !bus.load8(kReceivedPlayers);
    }

    Phase phase() const { return phase_; }

    void start(GameBus& bus, bool battle, int localId, int delayFrames) {
        using namespace emerald;
        battle_ = battle;
        localId_ = localId;
        delay_ = delayFrames;
        bus.store16(kLinkType, battle ? 0x2233 : 0x1133);
        bus.store16(kSpecialVar8004, 1); // combate individual
        // lockall, guardar el equipo, (curarlo), abrir el enlace y esperar.
        uint32_t at = kFreeRam;
        bus.store8(at++, 0x69);
        at = native(bus, at, kSavePlayerParty);
        if (battle) at = native(bus, at, kHealPlayerParty);
        at = native(bus, at, kOpenLink);
        bus.store8(at++, 0x27); // waitstate: el juego lo reanuda al volver al mapa
        bus.store8(at++, 0x6B); // releaseall
        bus.store8(at, 0x02);
        run(bus);
        enter(Phase::Linking);
    }

    // El cable se quita: si el jugador estaba detenido esperando, recupera el control.
    void abort(GameBus& bus) {
        if (phase_ == Phase::Linking) giveUp(bus);
        enter(Phase::Idle);
    }

    // Una vez por cuadro emulado. handshaking: el cable aún se está saludando.
    void step(GameBus& bus, bool handshaking) {
        using namespace emerald;
        ++frames_;
        if (phase_ == Phase::Linking) {
            if (bus.load8(kReceivedPlayers)) {
                if (++settled_ > 120 + delay_ * 4) launch(bus);
            } else if (localId_ == 0 && handshaking && ((bus.load32(kLinkStatus) >> 2) & 7) > 1) {
                bus.store8(kAdvanceLink, 1);
            }
            if (phase_ == Phase::Linking && frames_ > 1800) giveUp(bus);
        } else if (phase_ == Phase::Playing) {
            const bool onMap = bus.load32(kCallback2) == kOverworld;
            left_ = left_ || !onMap;
            const bool back = left_ && onMap && !bus.load8(kControlsLocked) &&
                              bus.load8(kScriptStatus) == kScriptStopped;
            settled_ = back ? settled_ + 1 : 0;
            if (settled_ > 60) close(bus);
            else if (!left_ && frames_ > 900) giveUp(bus);
        } else if (phase_ == Phase::Closing) {
            settled_ = bus.load8(kReceivedPlayers) ? 0 : settled_ + 1;
            if (settled_ > 60 + delay_ * 2) {
                // El juego vuelve con la entrada de la sala del cable: se devuelve la normal.
                bus.store32(kCallback1, kOverworldInput);
                enter(Phase::Done);
            }
            else if (frames_ > 900) enter(Phase::Failed);
        }
    }

private:
    void enter(Phase phase) {
        phase_ = phase;
        frames_ = 0;
        settled_ = 0;
        left_ = false;
    }

    static uint32_t native(GameBus& bus, uint32_t at, uint32_t function) {
        bus.store8(at, 0x23); // callnative
        bus.store32(at + 1, function);
        return at + 5;
    }

    // Igual que ScriptContext_SetupScript con el guion de kFreeRam.
    static void run(GameBus& bus) {
        using namespace emerald;
        for (uint32_t i = 0; i < 0x74; ++i) bus.store8(kScriptContext + i, 0);
        bus.store8(kScriptContext + 1, 1); // modo bytecode
        bus.store32(kScriptContext + 8, kFreeRam);
        bus.store32(kScriptContext + 0x5C, kScriptCommands);
        bus.store32(kScriptContext + 0x60, kScriptCommandsEnd);
        bus.store8(kScriptStatus, 0);
        bus.store8(kControlsLocked, 1);
    }

    // El otro no llegó: se cierra el enlace y el jugador recupera el control.
    void giveUp(GameBus& bus) {
        using namespace emerald;
        bus.store8(native(bus, kFreeRam, kCloseLink), 0x02);
        run(bus);
        enter(Phase::Failed);
    }

    // Guarda quiénes están enlazados y crea la tarea del juego, como CreateTask.
    void launch(GameBus& bus) {
        using namespace emerald;
        bus.store8(kSavedPlayerCount, 2);
        bus.store8(kSavedMultiplayerId, static_cast<uint8_t>(localId_));
        for (uint32_t i = 0; i < 0x8C; ++i) bus.store8(kSavedLinkPlayers + i, bus.load8(kLinkPlayers + i));

        constexpr uint32_t kSize = 40, kHead = 0xFE, kTail = 0xFF, kPriority = 80;
        const auto task = [](uint32_t i) { return kTasks + kSize * i; };
        uint32_t slot = 16, next = kTail;
        for (uint32_t i = 0; i < 16; ++i) {
            if (!bus.load8(task(i) + 4)) {
                if (slot == 16) slot = i;
            } else if (bus.load8(task(i) + 5) == kHead) {
                next = i;
            }
        }
        if (slot == 16) return giveUp(bus);
        uint32_t previous = kHead;
        for (int seen = 0; seen < 16 && next < 16 && bus.load8(task(next) + 7) <= kPriority; ++seen) {
            previous = next;
            next = bus.load8(task(next) + 6);
        }
        for (uint32_t i = 0; i < kSize; ++i) bus.store8(task(slot) + i, 0);
        bus.store32(task(slot), battle_ ? kBattleTask : kTradeTask);
        bus.store8(task(slot) + 4, 1);
        bus.store8(task(slot) + 5, static_cast<uint8_t>(previous));
        bus.store8(task(slot) + 6, static_cast<uint8_t>(next));
        bus.store8(task(slot) + 7, kPriority);
        if (previous != kHead) bus.store8(task(previous) + 6, static_cast<uint8_t>(slot));
        if (next < 16) bus.store8(task(next) + 5, static_cast<uint8_t>(slot));
        enter(Phase::Playing);
    }

    // Al volver, el juego sigue enviando teclas como en la sala del cable:
    // se detiene eso y se cierra el enlace en los dos lados a la vez.
    void close(GameBus& bus) {
        using namespace emerald;
        bus.store32(kLinkCallback, 0);
        bus.store8(native(bus, kFreeRam, kSetCloseLinkCallback), 0x02);
        run(bus);
        enter(Phase::Closing);
    }

    Phase phase_ = Phase::Idle;
    bool battle_ = false;
    bool left_ = false;
    int localId_ = 0;
    int delay_ = 2;
    int frames_ = 0;
    int settled_ = 0;
};

#endif // PPW_LINK_DIRECT_START_H
