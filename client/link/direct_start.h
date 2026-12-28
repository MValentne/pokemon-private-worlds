#ifndef PPW_LINK_DIRECT_START_H
#define PPW_LINK_DIRECT_START_H

#include <cstdint>
#include <string>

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

// Direcciones de cada juego: ver docs/reverse-engineering/. Las funciones llevan
// el bit Thumb.
struct DirectGame {
    uint32_t callback1; // gMain.callback1
    uint32_t overworldInput; // valor de callback1 al caminar
    uint32_t callback2;
    uint32_t overworld; // valor de callback2 en el mapa
    uint32_t controlsLocked;
    uint32_t scriptStatus;
    uint32_t scriptContext;
    uint32_t scriptCommands;
    uint32_t scriptCommandsEnd;
    uint32_t freeRam; // sin usar por el juego: aquí va el guion
    uint32_t partyCount;
    uint32_t linkType;
    uint32_t specialVar8004;
    uint32_t receivedPlayers;
    uint32_t linkStatus;
    uint32_t advanceLink;
    uint32_t linkCallback;
    uint32_t linkPlayers;
    uint32_t savedLinkPlayers;
    uint32_t savedPlayerCount;
    uint32_t savedMultiplayerId;
    uint32_t tasks;
    uint32_t savePlayerParty;
    uint32_t healPlayerParty;
    uint32_t openLink;
    uint32_t closeLink;
    uint32_t setCloseLinkCallback;
    uint32_t tradeTask;
    uint32_t battleTask;
    uint32_t loadPlayerBag; // copia la mochila que el juego repone tras el combate
    uint32_t trainerCards; // fichas de los dos jugadores
    uint32_t trainerCardSize;
    uint32_t saveBlock1; // puntero a la partida en memoria
    // Solo en los juegos que borran el tipo de combate antes de avisar por el
    // cable que terminó (ver keepBattleLinked).
    uint32_t battleType = 0;
    uint32_t battleOutcome = 0;
};

// Pokémon Emerald (USA, Europe)
inline constexpr DirectGame kEmeraldDirect{
    /*callback1*/ 0x030022C0,
    /*overworldInput*/ 0x08085E05,
    /*callback2*/ 0x030022C4,
    /*overworld*/ 0x08085E5D,
    /*controlsLocked*/ 0x03000F2C,
    /*scriptStatus*/ 0x03000E38,
    /*scriptContext*/ 0x03000E40,
    /*scriptCommands*/ 0x081DB67C,
    /*scriptCommandsEnd*/ 0x081DBA08,
    /*freeRam*/ 0x0203FF00,
    /*partyCount*/ 0x020244E9,
    /*linkType*/ 0x020229C6,
    /*specialVar8004*/ 0x020375E0,
    /*receivedPlayers*/ 0x03003124,
    /*linkStatus*/ 0x030030E0,
    /*advanceLink*/ 0x03003144,
    /*linkCallback*/ 0x03003140,
    /*linkPlayers*/ 0x020229E8,
    /*savedLinkPlayers*/ 0x02022A74,
    /*savedPlayerCount*/ 0x03003100,
    /*savedMultiplayerId*/ 0x03003120,
    /*tasks*/ 0x03005E00,
    /*savePlayerParty*/ 0x08076D8D,
    /*healPlayerParty*/ 0x080F9181,
    /*openLink*/ 0x08009735,
    /*closeLink*/ 0x080097E9,
    /*setCloseLinkCallback*/ 0x0800AC35,
    /*tradeTask*/ 0x080B37FD,
    /*battleTask*/ 0x080B32B5,
    /*loadPlayerBag*/ 0x08076ECD,
    /*trainerCards*/ 0x02039B58,
    /*trainerCardSize*/ 0x64,
    /*saveBlock1*/ 0x03005D8C,
};

// Pokémon Unbound 2.1.1+: las rutinas del cable son las de FireRed
inline constexpr DirectGame kUnboundDirect{
    /*callback1*/ 0x030030F0,
    /*overworldInput*/ 0x08056535,
    /*callback2*/ 0x030030F4,
    /*overworld*/ 0x080565B5,
    /*controlsLocked*/ 0x03000F9C,
    /*scriptStatus*/ 0x03000EA8,
    /*scriptContext*/ 0x03000EB0,
    /*scriptCommands*/ 0x0815F9B4,
    /*scriptCommandsEnd*/ 0x0815FD08,
    /*freeRam*/ 0x0203FFA0,
    /*partyCount*/ 0x02024029,
    /*linkType*/ 0x0202271A,
    /*specialVar8004*/ 0x020370C0,
    /*receivedPlayers*/ 0x03003F64,
    /*linkStatus*/ 0x03003F20,
    /*advanceLink*/ 0x03003F84,
    /*linkCallback*/ 0x03003F80,
    /*linkPlayers*/ 0x0202273C,
    /*savedLinkPlayers*/ 0x020227C8,
    /*savedPlayerCount*/ 0x03003F40,
    /*savedMultiplayerId*/ 0x03003F60,
    /*tasks*/ 0x03005090,
    /*savePlayerParty*/ 0x0804C1F1,
    /*healPlayerParty*/ 0x080A0059,
    /*openLink*/ 0x08009805,
    /*closeLink*/ 0x080098B9,
    /*setCloseLinkCallback*/ 0x0800AAC1,
    /*tradeTask*/ 0x08081851,
    /*battleTask*/ 0x08081319,
    /*loadPlayerBag*/ 0x0804C321,
    /*trainerCards*/ 0x02039624,
    /*trainerCardSize*/ 0x60,
    /*saveBlock1*/ 0x03005008,
};

// Pokémon Radical Red 4.1: las mismas direcciones, con el cierre del combate roto
inline constexpr DirectGame kRadicalRedDirect = [] {
    DirectGame game = kUnboundDirect;
    game.battleType = 0x02022B4C;
    game.battleOutcome = 0x02023E8A;
    return game;
}();

// nullptr si ese juego no admite empezar desde cualquier lugar.
inline const DirectGame* directGame(const std::string& id) {
    if (id == "pokemon_emerald") return &kEmeraldDirect;
    if (id == "pokemon_unbound") return &kUnboundDirect;
    if (id == "pokemon_radical_red") return &kRadicalRedDirect;
    return nullptr;
}

// Empieza un intercambio o un combate desde el mapa haciendo lo mismo que el
// mostrador del cable, y devuelve al jugador donde estaba.
class DirectStart {
public:
    enum class Phase { Idle, Linking, Playing, Closing, Done, Failed };

    static constexpr uint8_t kScriptStopped = 2;

    explicit DirectStart(const DirectGame& game = kEmeraldDirect) : game_(game) {}

    // Caminando libre: ni menú, ni escena, ni combate, ni otro enlace.
    bool isFree(GameBus& bus) const {
        return bus.load32(game_.callback1) == game_.overworldInput && bus.load32(game_.callback2) == game_.overworld && !bus.load8(game_.controlsLocked) &&
               bus.load8(game_.scriptStatus) == kScriptStopped && bus.load8(game_.partyCount) > 0 &&
               !bus.load8(game_.receivedPlayers);
    }

    Phase phase() const { return phase_; }

    void start(GameBus& bus, bool battle, int localId, int delayFrames) {
        battle_ = battle;
        localId_ = localId;
        delay_ = delayFrames;
        bus.store16(game_.linkType, battle ? 0x2233 : 0x1133);
        bus.store16(game_.specialVar8004, 1); // combate individual
        // El asiento, como al sentarse en la sala del cable: va en la ficha local
        // (justo antes de gLinkPlayers), que cada enlace vuelve a enviar. Con los
        // dos en 0, el combate lee el nombre del rival de una ficha que no existe.
        bus.store16(game_.linkPlayers - kPlayerSize + kSeat, static_cast<uint16_t>(localId));
        // lockall, guardar el equipo, (copiar la mochila y curarlo), abrir el enlace y esperar.
        uint32_t at = game_.freeRam;
        bus.store8(at++, 0x69);
        at = native(bus, at, game_.savePlayerParty);
        if (battle) {
            // Al volver del combate el juego repone la mochila desde esta copia.
            at = native(bus, at, game_.loadPlayerBag);
            at = native(bus, at, game_.healPlayerParty);
        }
        at = native(bus, at, game_.openLink);
        bus.store8(at++, 0x27); // waitstate: el juego lo reanuda al volver al mapa
        bus.store8(at++, 0x6B); // releaseall
        bus.store8(at, 0x02);
        run(bus);
        enter(Phase::Linking);
    }

    // El cable se quita: si el jugador estaba detenido esperando, recupera el control.
    void abort(GameBus& bus) {
        if (phase_ == Phase::Linking) giveUp(bus);
        // En plena actividad no se toca: el juego aún puede guardar.
        if (phase_ == Phase::Closing) restoreReturnPoint(bus);
        enter(Phase::Idle);
    }

    // Una vez por cuadro emulado. handshaking: el cable aún se está saludando.
    void step(GameBus& bus, bool handshaking) {
        ++frames_;
        if (phase_ == Phase::Linking) {
            if (bus.load8(game_.receivedPlayers)) {
                if (++settled_ > 120 + delay_ * 4) launch(bus);
            } else if (localId_ == 0 && handshaking && ((bus.load32(game_.linkStatus) >> 2) & 7) > 1) {
                bus.store8(game_.advanceLink, 1);
            }
            if (phase_ == Phase::Linking && frames_ > 1800) giveUp(bus);
        } else if (phase_ == Phase::Playing) {
            const bool onMap = bus.load32(game_.callback2) == game_.overworld;
            if (battle_ && !onMap) keepBattleLinked(bus);
            left_ = left_ || !onMap;
            const bool back = left_ && onMap && !bus.load8(game_.controlsLocked) &&
                              bus.load8(game_.scriptStatus) == kScriptStopped;
            settled_ = back ? settled_ + 1 : 0;
            if (settled_ > 60) close(bus);
            else if (!left_ && frames_ > 900) giveUp(bus);
        } else if (phase_ == Phase::Closing) {
            settled_ = bus.load8(game_.receivedPlayers) ? 0 : settled_ + 1;
            if (settled_ > 60 + delay_ * 2) {
                // El juego vuelve con la entrada de la sala del cable: se devuelve la normal.
                bus.store32(game_.callback1, game_.overworldInput);
                restoreReturnPoint(bus);
                enter(Phase::Done);
            }
            else if (frames_ > 900) {
                restoreReturnPoint(bus);
                enter(Phase::Failed);
            }
        }
    }

private:
    void enter(Phase phase) {
        phase_ = phase;
        frames_ = 0;
        settled_ = 0;
        left_ = false;
        battleType_ = 0;
    }

    // Radical Red pone a 0 el tipo de combate al decidirse el resultado, antes de
    // avisar al otro jugador: el aviso no sale y el secundario queda esperando
    // para siempre. Se repone una vez, para que el juego lo envíe.
    void keepBattleLinked(GameBus& bus) {
        if (!game_.battleType) return;
        constexpr uint32_t kLink = 2;
        const uint32_t type = bus.load32(game_.battleType);
        if (type & kLink) {
            battleType_ = type;
        } else if (type == 0 && battleType_ && bus.load8(game_.battleOutcome)) {
            bus.store32(game_.battleType, battleType_);
            battleType_ = 0;
        }
    }

    static uint32_t native(GameBus& bus, uint32_t at, uint32_t function) {
        bus.store8(at, 0x23); // callnative
        bus.store32(at + 1, function);
        return at + 5;
    }

    // Igual que ScriptContext_SetupScript con el guion de game_.freeRam.
    void run(GameBus& bus) const {
        for (uint32_t i = 0; i < 0x74; ++i) bus.store8(game_.scriptContext + i, 0);
        bus.store8(game_.scriptContext + 1, 1); // modo bytecode
        bus.store32(game_.scriptContext + 8, game_.freeRam);
        bus.store32(game_.scriptContext + 0x5C, game_.scriptCommands);
        bus.store32(game_.scriptContext + 0x60, game_.scriptCommandsEnd);
        bus.store8(game_.scriptStatus, 0);
        bus.store8(game_.controlsLocked, 1);
    }

    // El otro no llegó: se cierra el enlace y el jugador recupera el control.
    void giveUp(GameBus& bus) {
        restoreReturnPoint(bus);
        bus.store8(native(bus, game_.freeRam, game_.closeLink), 0x02);
        run(bus);
        enter(Phase::Failed);
    }

    // En el mostrador los jugadores se pasan sus fichas; aquí se rellenan con lo
    // que ya trajo el enlace. El juego usa el nombre al anotar el resultado y, si
    // no tiene final (0xFF), desborda la pila.
    void fillTrainerCards(GameBus& bus) const {
        constexpr uint32_t kNameLength = 7;
        for (uint32_t i = 0; i < 2; ++i) {
            const uint32_t player = game_.linkPlayers + kPlayerSize * i;
            const uint32_t card = game_.trainerCards + game_.trainerCardSize * i;
            bus.store16(card + 0x0E, bus.load16(player + 4));
            for (uint32_t j = 0; j < kNameLength; ++j) bus.store8(card + 0x30 + j, bus.load8(player + 8 + j));
            bus.store8(card + 0x30 + kNameLength, 0xFF);
        }
    }

    // El juego guarda la partida durante la actividad y, al reabrirla, coloca al
    // jugador en este punto. Lo anota el mostrador; sin él sería el primer mapa.
    void setReturnPoint(GameBus& bus) {
        const uint32_t save = bus.load32(game_.saveBlock1); // cambia de sitio: se lee cada vez
        for (uint32_t i = 0; i < 2; ++i) previousReturn_[i] = bus.load32(save + kReturnPoint + 4 * i);
        returnPointSet_ = true;
        bus.store16(save + kReturnPoint, bus.load16(save + 4)); // mapa
        bus.store8(save + kReturnPoint + 2, 0xFF); // por coordenadas, no por puerta
        bus.store32(save + kReturnPoint + 4, bus.load32(save)); // posición
    }

    // Ascensores y otros sitios usan ese mismo dato para saber adónde salir.
    void restoreReturnPoint(GameBus& bus) {
        if (!returnPointSet_) return;
        returnPointSet_ = false;
        const uint32_t save = bus.load32(game_.saveBlock1);
        for (uint32_t i = 0; i < 2; ++i) bus.store32(save + kReturnPoint + 4 * i, previousReturn_[i]);
    }

    // Guarda quiénes están enlazados y crea la tarea del juego, como CreateTask.
    void launch(GameBus& bus) {
        bus.store8(game_.savedPlayerCount, 2);
        bus.store8(game_.savedMultiplayerId, static_cast<uint8_t>(localId_));
        for (uint32_t i = 0; i < 0x8C; ++i) bus.store8(game_.savedLinkPlayers + i, bus.load8(game_.linkPlayers + i));

        fillTrainerCards(bus);
        setReturnPoint(bus);

        constexpr uint32_t kSize = 40, kHead = 0xFE, kTail = 0xFF, kPriority = 80;
        const auto task = [this](uint32_t i) { return game_.tasks + kSize * i; };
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
        bus.store32(task(slot), battle_ ? game_.battleTask : game_.tradeTask);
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
        bus.store32(game_.linkCallback, 0);
        bus.store8(native(bus, game_.freeRam, game_.setCloseLinkCallback), 0x02);
        run(bus);
        enter(Phase::Closing);
    }

    static constexpr uint32_t kReturnPoint = 0x14; // dynamicWarp
    static constexpr uint32_t kPlayerSize = 0x1C, kSeat = 0x18; // struct LinkPlayer

    DirectGame game_;
    uint32_t previousReturn_[2] = {};
    bool returnPointSet_ = false;
    Phase phase_ = Phase::Idle;
    bool battle_ = false;
    bool left_ = false;
    uint32_t battleType_ = 0; // último tipo de combate por cable visto
    int localId_ = 0;
    int delay_ = 2;
    int frames_ = 0;
    int settled_ = 0;
};

#endif // PPW_LINK_DIRECT_START_H
