#include <QtTest/QtTest>
#include <QSet>

#include "client/games/catalog.h"

class CatalogTest : public QObject {
    Q_OBJECT
private slots:
    void TestBundledCatalogDescribesEveryGameCompletely() {
        const auto& games = gameCatalog();
        QVERIFY(games.size() >= 2);
        QSet<QString> ids, hashes, saves;
        for (const auto& game : games) {
            QCOMPARE(game.sha256.size(), 64);
            QVERIFY2(!game.name.isEmpty() && !game.version.isEmpty() && game.color.isValid(), qPrintable(game.id));
            QVERIFY(game.memory.saveBlock1Ptr && game.memory.saveBlock2Ptr && game.memory.heldKeys);
            QVERIFY(game.sprites.gfxTable && game.sprites.paletteTable && !game.sprites.modes.empty());
            ids.insert(game.id); hashes.insert(game.sha256); saves.insert(game.savePrefix);
        }
        QCOMPARE(ids.size(), static_cast<qsizetype>(games.size()));
        QCOMPARE(hashes.size(), static_cast<qsizetype>(games.size()));
        QCOMPARE(saves.size(), static_cast<qsizetype>(games.size()));
    }

    void TestGamesAreFoundByRomHash() {
        const auto* emerald = findGameBySha256("A9DEC84DFE7F62AB2220BAFAEF7479DA0929D066ECE16A6885F6226DB19085AF");
        QVERIFY(emerald != nullptr);
        QCOMPARE(emerald->id, QString("pokemon_emerald"));
        QVERIFY(!emerald->memory.runsByDefault);
        const auto* unbound = findGameBySha256("7aa25bbf568f7cfcf6ee1cf2e9e6ff637350b3d0705c2375cabb6baa7d9739f7");
        QVERIFY(unbound != nullptr);
        QCOMPARE(unbound->savePrefix, QString("unbound")); // no perder partidas ya hechas
        QVERIFY(findGameBySha256(QString(64, 'a')) == nullptr);
        QVERIFY(findGameBySha256(QString()) == nullptr);
    }

    void TestOnlyTestedGamesOfferTheCable() {
        QVERIFY(findGameById("pokemon_emerald")->link);
        QVERIFY(findGameById("pokemon_unbound")->link);
        QVERIFY(findGameById("pokemon_radical_red")->link);
    }

    void TestRadicalRedDescribesItsSelectableLooks() {
        const auto* game = findGameBySha256("679d112cdfe699c2793d82c7e7999ac9dfca9e222ad5a85d4f8f1e457cd0283f");
        QVERIFY(game != nullptr);
        QCOMPARE(game->memory.look, 0x0203B3B2u);
        QCOMPARE(game->sprites.looks.size(), size_t(12));
        QCOMPARE(game->sprites.looks[0].value, uint16_t(0x1E1));
        QCOMPARE(game->sprites.looks[0].gfx, 0x0934FD7Cu + 0xE1u * 4u);
        QCOMPARE(game->sprites.looks[3].gfx, 0x0934FCB8u);
        QVERIFY(findGameById("pokemon_emerald")->sprites.looks.empty());
    }

    void TestAnIncompleteEntryIsIgnored() {
        const auto games = parseGameCatalog(R"({"families":{},"games":[{"id":"x","name":"X","sha256":"12"}]})");
        QVERIFY(games.empty());
    }
};

QTEST_GUILESS_MAIN(CatalogTest)
#include "catalog_test.moc"
