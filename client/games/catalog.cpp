#include "client/games/catalog.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

// Debe estar fuera de cualquier espacio de nombres.
static void initCatalogResource() { Q_INIT_RESOURCE(catalog); }

namespace {

uint32_t number(const QJsonObject& object, const char* key) {
    const auto value = object.value(QLatin1String(key));
    if (value.isString()) return value.toString().toUInt(nullptr, 0); // "0x0850..."
    return static_cast<uint32_t>(value.toInteger(0));
}

std::vector<PlayerModeSprites> readModes(const QJsonArray& list) {
    std::vector<PlayerModeSprites> modes;
    for (const auto& value : list) {
        const auto object = value.toObject();
        PlayerModeSprites mode;
        mode.mode = object.value(QLatin1String("mode")).toString().toStdString();
        mode.maleEntry = number(object, "male");
        mode.femaleEntry = number(object, "female");
        mode.anim = number(object, "anim");
        mode.lookEntry = number(object, "look");
        mode.directional = object.value(QLatin1String("directional")).toBool(true);
        const QString stand = object.value(QLatin1String("stand")).toString();
        mode.stand = stand == QLatin1String("none") ? StandFrames::None
                     : stand == QLatin1String("anim") ? StandFrames::Anim
                                                      : StandFrames::Sheet;
        if (!mode.mode.empty()) modes.push_back(mode);
    }
    return modes;
}

// El byte alto del aspecto elige la tabla de gráficos y el bajo, la entrada.
std::vector<PlayerLook> readLooks(const QJsonObject& object) {
    const auto tables = object.value(QLatin1String("tables")).toObject();
    std::vector<PlayerLook> looks;
    for (const auto& entry : object.value(QLatin1String("values")).toArray()) {
        const uint32_t value = entry.toString().toUInt(nullptr, 0);
        const uint32_t table = number(tables, QByteArray::number(value >> 8).constData());
        if (value && table) looks.push_back({static_cast<uint16_t>(value), table + (value & 0xFFu) * 4u});
    }
    return looks;
}

} // namespace

std::vector<GameProfile> parseGameCatalog(const QByteArray& json) {
    const auto root = QJsonDocument::fromJson(json).object();
    const auto families = root.value(QLatin1String("families")).toObject();
    std::vector<GameProfile> games;
    for (const auto& value : root.value(QLatin1String("games")).toArray()) {
        const auto object = value.toObject();
        const auto text = [&](const char* key) { return object.value(QLatin1String(key)).toString(); };
        GameProfile game;
        game.id = text("id");
        game.name = text("name");
        game.version = text("version");
        game.sha256 = text("sha256").toLower();
        game.savePrefix = text("savePrefix");
        game.color = QColor(text("color"));
        if (const uint32_t step = number(object, "bikeStepMs")) game.bikeStepMs = step;
        game.link = object.value(QLatin1String("link")).toBool(false);
        const auto memory = object.value(QLatin1String("memory")).toObject();
        game.memory = {number(memory, "saveBlock1Ptr"), number(memory, "saveBlock2Ptr"),
                       number(memory, "heldKeys"), object.value(QLatin1String("runsByDefault")).toBool(false),
                       number(memory, "look")};
        const auto sprites = object.value(QLatin1String("sprites")).toObject();
        game.sprites.gfxTable = number(sprites, "gfxTable");
        game.sprites.paletteTable = number(sprites, "paletteTable");
        game.sprites.surfMountTemplate = number(sprites, "surfMountTemplate");
        game.sprites.surfMountPaletteTag = static_cast<uint16_t>(number(sprites, "surfMountPaletteTag"));
        game.sprites.surfMountFemalePaletteTag =
            static_cast<uint16_t>(number(sprites, "surfMountFemalePaletteTag"));
        game.sprites.modes = readModes(families.value(text("family")).toArray());
        game.sprites.looks = readLooks(sprites.value(QLatin1String("looks")).toObject());
        const bool complete = !game.id.isEmpty() && !game.name.isEmpty() && game.sha256.size() == 64 &&
                              !game.savePrefix.isEmpty() && game.memory.saveBlock1Ptr &&
                              game.memory.saveBlock2Ptr && game.memory.heldKeys && game.sprites.gfxTable &&
                              game.sprites.paletteTable && !game.sprites.modes.empty();
        if (complete) games.push_back(std::move(game));
    }
    return games;
}

const std::vector<GameProfile>& gameCatalog() {
    static const std::vector<GameProfile> games = [] {
        initCatalogResource();
        QFile file(QStringLiteral(":/games/catalog.json"));
        return file.open(QIODevice::ReadOnly) ? parseGameCatalog(file.readAll()) : std::vector<GameProfile>{};
    }();
    return games;
}

const GameProfile* findGameBySha256(const QString& sha256) {
    for (const auto& game : gameCatalog()) {
        if (game.sha256.compare(sha256, Qt::CaseInsensitive) == 0) return &game;
    }
    return nullptr;
}

const GameProfile* findGameById(const QString& id) {
    for (const auto& game : gameCatalog()) {
        if (game.id == id) return &game;
    }
    return nullptr;
}
