#ifndef PPW_EMULATOR_LINK_CABLE_H
#define PPW_EMULATOR_LINK_CABLE_H

#include <cstdint>
#include <memory>

struct mCore;
class LinkPipe;

// Puerto serie de un núcleo GBA conectado a un LinkPipe. Se enchufa al
// construirlo y se desenchufa al destruirlo; el núcleo necesita una ROM cargada.
class LinkCable {
public:
    LinkCable(mCore* core, LinkPipe& pipe, int localId);
    ~LinkCable();
    LinkCable(const LinkCable&) = delete;
    LinkCable& operator=(const LinkCable&) = delete;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

#endif
