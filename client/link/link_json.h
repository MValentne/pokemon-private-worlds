#ifndef PPW_LINK_LINK_JSON_H
#define PPW_LINK_LINK_JSON_H

#include "link/link_pipe.h"

#include <QJsonArray>
#include <QJsonObject>

#include <cmath>

// Forma de un LinkPacket dentro de LINK_DATA.
inline QJsonObject linkPacketToJson(const LinkPacket& packet) {
    QJsonArray words;
    for (const uint16_t word : packet.words) words.append(int(word));
    return {{"kind", int(packet.kind)}, {"epoch", qint64(packet.epoch)},
            {"cycle", qint64(packet.cycle)}, {"words", words}};
}

// Los datos vienen de otro equipo: cualquier cosa rara se descarta.
inline std::optional<LinkPacket> linkPacketFromJson(const QJsonObject& object) {
    bool valid = true;
    const auto number = [&](const QJsonValue& value, double max) -> uint32_t {
        const double n = value.toDouble(-1);
        if (n < 0 || n > max || n != std::floor(n)) {
            valid = false;
            return 0;
        }
        return uint32_t(n);
    };
    LinkPacket packet;
    packet.kind = LinkPacket::Kind(number(object.value("kind"), 2));
    packet.epoch = number(object.value("epoch"), 4294967295.0);
    packet.cycle = number(object.value("cycle"), 4294967295.0);
    const QJsonArray words = object.value("words").toArray();
    if (words.size() != int(packet.words.size())) return std::nullopt;
    for (int i = 0; i < words.size(); ++i) packet.words[i] = uint16_t(number(words[i], 0xFFFF));
    if (!valid) return std::nullopt;
    return packet;
}

#endif
