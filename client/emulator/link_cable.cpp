#include "emulator/link_cable.h"
#include "link/link_pipe.h"

#include <mgba/core/core.h>
#include <mgba/core/timing.h>
#include <mgba/gba/interface.h>
#include <mgba/internal/gba/gba.h>
#include <mgba/internal/gba/io.h>
#include <mgba/internal/gba/sio.h>

#include <cstring>

namespace {
constexpr int32_t kFrameCycles = 280896;
// Separación entre las 9 transferencias de un cuadro (Timer3 del juego).
constexpr int32_t kTransferCycles = 19200;
// Cuadros que el secundario deja pasar tras el arranque, como en la consola.
constexpr int kStartDelayFrames = 3;
constexpr uint16_t kMultiIrq = 0x4000;
constexpr uint16_t kSecondary = 0x4, kRoleMask = 0x34; // secundario e identificador
constexpr uint16_t kSlaveSelect = 0x8; // SD en alto: hay alguien al otro lado
} // namespace

struct LinkCable::Impl {
    GBASIODriver driver; // primer miembro: mGBA nos devuelve su puntero
    Impl* self;
    mCore* core;
    GBA* gba;
    LinkPipe& pipe;
    int id;
    mTimingEvent tick{};
    int burst = 0;
    int startIn = 0;
    GBAIdleLoopOptimization idleOptimization;
    uint32_t idleLoop;

    static Impl& of(GBASIODriver* driver) { return *reinterpret_cast<Impl*>(driver); }

    Impl(mCore* core, LinkPipe& pipe, int id)
        : core(core), gba(static_cast<GBA*>(core->board)), pipe(pipe), id(id),
          idleOptimization(gba->idleOptimization), idleLoop(gba->idleLoop) {
        std::memset(&driver, 0, sizeof driver);
        self = this;
        // Saltarse los bucles de espera desajusta el ritmo del enlace.
        gba->idleOptimization = IDLE_LOOP_IGNORE;
        gba->idleLoop = GBA_IDLE_LOOP_NONE;
        driver.handlesMode = [](GBASIODriver*, GBASIOMode mode) { return mode == GBA_SIO_MULTI; };
        driver.connectedDevices = [](GBASIODriver*) { return 1; };
        driver.deviceId = [](GBASIODriver* d) { return of(d).id; };
        driver.writeSIOCNT = [](GBASIODriver* d, uint16_t value) -> uint16_t {
            if (!(value & kMultiIrq)) of(d).close();
            // mGBA arrastra el papel de antes de enchufar el cable: se fija aquí.
            const uint16_t role = of(d).id != 0 ? kSecondary | of(d).id << 4 : 0;
            return static_cast<uint16_t>((value & ~kRoleMask) | role | kSlaveSelect);
        };
        driver.setMode = [](GBASIODriver* d, GBASIOMode mode) {
            if (mode != GBA_SIO_MULTI) of(d).close();
        };
        // Solo el principal inicia transferencias.
        driver.start = [](GBASIODriver* d) { return of(d).id == 0; };
        driver.finishMultiplayer = [](GBASIODriver* d, uint16_t data[4]) { of(d).finishMaster(data); };
        core->setPeripheral(core, mPERIPH_GBA_LINK_PORT, &driver);
        if (id != 0) {
            tick.context = this;
            tick.name = "ppw-link-slave";
            tick.priority = 0x90;
            tick.callback = [](mTiming*, void* context, uint32_t late) {
                static_cast<Impl*>(context)->onTick(late);
            };
            mTimingSchedule(&gba->timing, &tick, kFrameCycles);
        }
    }

    ~Impl() {
        if (id != 0) mTimingDeschedule(&gba->timing, &tick);
        core->setPeripheral(core, mPERIPH_GBA_LINK_PORT, nullptr);
        gba->idleOptimization = idleOptimization;
        gba->idleLoop = idleLoop;
    }

    void close() {
        pipe.close();
        startIn = 0;
    }

    uint16_t localWord() const { return gba->memory.io[GBA_REG(SIODATA8)]; }

    bool listening() const { return gba->sio.mode == GBA_SIO_MULTI && (gba->sio.siocnt & kMultiIrq); }

    void finishMaster(uint16_t data[4]) {
        data[0] = data[1] = data[2] = data[3] = 0xFFFF;
        // Sin datos queda 0xFFFF; no pasa mientras se avance solo con ready().
        if (const auto words = pipe.transfer(localWord())) {
            data[0] = (*words)[0];
            data[1] = (*words)[1];
        }
    }

    bool transferToSlave() {
        const auto words = pipe.transfer(localWord());
        if (!words) return false;
        uint16_t data[4] = {(*words)[0], (*words)[1], 0xFFFF, 0xFFFF};
        GBASIOMultiplayerFinishTransfer(&gba->sio, data, 0);
        return true;
    }

    // Al secundario nadie le genera las transferencias: se hace aquí, con su reloj.
    void onTick(uint32_t late) {
        int32_t next = kFrameCycles;
        if (listening()) {
            if (pipe.handshaking()) {
                if (pipe.peerGreeting() && transferToSlave() && !pipe.handshaking()) {
                    startIn = kStartDelayFrames;
                    burst = 0;
                }
            } else if (startIn > 0) {
                --startIn;
            } else if (!transferToSlave()) {
                next = kTransferCycles;
            } else if (++burst < 9) {
                next = kTransferCycles;
            } else {
                burst = 0;
                next = kFrameCycles - 8 * kTransferCycles;
            }
        }
        const int32_t delay = next - static_cast<int32_t>(late);
        mTimingSchedule(&gba->timing, &tick, delay > 1 ? delay : 1);
    }
};

LinkCable::LinkCable(mCore* core, LinkPipe& pipe, int localId)
    : impl_(std::make_unique<Impl>(core, pipe, localId)) {}

LinkCable::~LinkCable() = default;
