#include <QtTest/QtTest>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>

#include "adapters/gba/gen3/gen3_adapter.h"

namespace {

class FixtureMemory : public IMemoryReader {
public:
    std::array<uint8_t, 0x40000> ewram{};
    std::array<uint8_t, 0x8000> iwram{};

    uint32_t read8(uint32_t addr) override {
        if (addr >= 0x02000000 && addr < 0x02040000) return ewram[addr - 0x02000000] & 0xFFu;
        if (addr >= 0x03000000 && addr < 0x03008000) return iwram[addr - 0x03000000] & 0xFFu;
        return 0;
    }
    void set16(uint32_t addr, uint16_t value) {
        uint8_t* p = ptr(addr);
        if (!p) return;
        p[0] = static_cast<uint8_t>(value & 0xFF);
        p[1] = static_cast<uint8_t>(value >> 8);
    }
    void set32(uint32_t addr, uint32_t value) {
        uint8_t* p = ptr(addr);
        if (!p) return;
        for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>((value >> (8 * i)) & 0xFF);
    }
    void set8(uint32_t addr, uint8_t value) {
        uint8_t* p = ptr(addr);
        if (p) *p = value;
    }

private:
    uint8_t* ptr(uint32_t addr) {
        if (addr >= 0x02000000 && addr + 1 < 0x02040000) return &ewram[addr - 0x02000000];
        if (addr >= 0x03000000 && addr + 1 < 0x03008000) return &iwram[addr - 0x03000000];
        return nullptr;
    }
};

} // namespace

const GameMemory kUnbound{0x03005008, 0x0300500C, 0x03003118, true};
const GameMemory kEmerald{0x03005D8C, 0x03005D90, 0x030022EC, false};
const std::string kHash(64, 'b');

class Gen3AdapterTest : public QObject {
    Q_OBJECT

private slots:
    void TestTheChosenLookIsReadOnlyWhereTheGameHasOne() {
        FixtureMemory mem;
        GameMemory memory = kUnbound;
        mem.set32(memory.saveBlock1Ptr, 0x02025A00);
        mem.set16(0x0203B3B2, 0x205);
        QCOMPARE(Gen3Adapter(mem, memory, kHash).readGameState().look, uint16_t(0));
        memory.look = 0x0203B3B2;
        QCOMPARE(Gen3Adapter(mem, memory, kHash).readGameState().look, uint16_t(0x205));
    }

    void TestEmeraldUsesItsOwnAddressesAndRunsOnlyWithB() {
        FixtureMemory mem;
        mem.set32(kEmerald.saveBlock1Ptr, 0x02025A00);
        mem.set16(0x02025A00, 3);
        mem.set16(0x02025A00 + 2, 9);
        mem.set8(0x02025A00 + 4, 1);
        mem.set16(kEmerald.heldKeys, 0x0080); // DOWN
        Gen3Adapter adapter(mem, kEmerald, kHash);
        GameState s = adapter.readGameState();
        QVERIFY(s.valid);
        QCOMPARE(s.x, static_cast<uint16_t>(3));
        QCOMPARE(s.avatar_mode, std::string("walk"));
        mem.set16(kEmerald.heldKeys, 0x0082); // DOWN + B
        QCOMPARE(adapter.readGameState().avatar_mode, std::string("run"));
    }

    void TestAdapterReadsKnownStateFromFixture() {
        FixtureMemory mem;
        mem.set32(kUnbound.saveBlock1Ptr, 0x0202552C);
        mem.set32(kUnbound.saveBlock2Ptr, 0x02024588);
        mem.set16(0x0202552C + 0x00, 8);
        mem.set16(0x0202552C + 0x02, 4);
        mem.set8(0x0202552C + 0x04, 31); // mapGroup
        mem.set8(0x0202552C + 0x05, 5);  // mapNum
        mem.set8(0x0202552C + 0x06, 0xFF);
        mem.set8(0x02024588 + 0x08, 1);  // SaveBlock2.playerGender = female
        mem.set16(kUnbound.heldKeys, 0x0010); // RIGHT

        Gen3Adapter adapter(mem, kUnbound, kHash);
        const GameState s = adapter.readGameState();
        QVERIFY(s.valid);
        QCOMPARE(s.map_id, static_cast<uint32_t>((31u << 8) | 5u));
        QCOMPARE(s.x, static_cast<uint16_t>(8));
        QCOMPARE(s.y, static_cast<uint16_t>(4));
        QCOMPARE(s.direction, std::string("right"));
        QCOMPARE(s.movement, std::string("moving"));
        QCOMPARE(s.avatar_mode, std::string("run"));
        QCOMPARE(s.gender, std::string("female"));

        mem.set16(kUnbound.heldKeys, 0x0012); // RIGHT + B
        QCOMPARE(adapter.readGameState().avatar_mode, std::string("walk"));
        mem.set16(kUnbound.heldKeys, 0x0002); // B sin dirección mantiene idle visual
        QCOMPARE(adapter.readGameState().avatar_mode, std::string("walk"));

        mem.set8(0x02024588 + 0x08, 0); // male
        QCOMPARE(adapter.readGameState().gender, std::string("male"));
    }

    void TestAdapterMarksInvalidWhenOutOfRange() {
        FixtureMemory mem;
        mem.set32(kUnbound.saveBlock1Ptr, 0x00000000); // fuera de EWRAM
        Gen3Adapter adapter(mem, kUnbound, kHash);
        QVERIFY(!adapter.readGameState().valid);

        mem.set32(kUnbound.saveBlock1Ptr, 0x0202552C);
        mem.set16(0x0202552C + 0x00, 0xFFFF); // X fuera de rango
        mem.set8(0x0202552C + 0x04, 31);
        mem.set8(0x0202552C + 0x05, 5);
        QVERIFY(!adapter.readGameState().valid);
    }

    void TestAdapterRejectsUnknownROMHash() {
        FixtureMemory mem;
        Gen3Adapter adapter(mem, kUnbound, kHash);
        QVERIFY(adapter.isCompatible(kHash));
        std::string upper = kHash;
        for (char& c : upper) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
        QVERIFY(adapter.isCompatible(upper));
        QVERIFY(!adapter.isCompatible(std::string(64, '0')));
        QVERIFY(!adapter.isCompatible(""));
    }
};

QTEST_MAIN(Gen3AdapterTest)
#include "gen3_adapter_test.moc"
