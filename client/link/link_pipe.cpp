#include "link/link_pipe.h"

#include <algorithm>

LinkPipe::LinkPipe(int localId, int delayFrames)
    : localId_(localId), delay_(uint32_t(std::max(delayFrames, 1))) {}

std::optional<std::array<uint16_t, 2>> LinkPipe::transfer(uint16_t localWord) {
    if (!established_) return greet(localWord);

    const uint32_t slot = index_ % 9;
    const uint32_t cycle = index_ / 9;
    std::array<uint16_t, 2> data{0, 0};
    if (slot == 0) {
        // La suma de control de lo que se entregó en el ciclo anterior.
        data.fill(cycle ? sum_ : kSlaveHello);
        sum_ = 0;
        ++index_;
        return data;
    }
    if (!hasPeerCycle(cycle)) return std::nullopt;

    own_[cycle][slot - 1] = localWord;
    if (cycle >= delay_) {
        data[localId_] = own_[cycle - delay_][slot - 1];
        data[1 - localId_] = peer_[{epoch_, cycle - delay_}][slot - 1];
    }
    sum_ = uint16_t(sum_ + data[0] + data[1]);
    ++index_;
    if (slot == 8) {
        outgoing_.push_back({LinkPacket::Kind::Words, epoch_, cycle, own_[cycle]});
        if (cycle >= delay_) {
            own_.erase(cycle - delay_);
            peer_.erase({epoch_, cycle - delay_});
        }
    }
    return data;
}

std::array<uint16_t, 2> LinkPipe::greet(uint16_t localWord) {
    const uint16_t theirs = peerHello_.value_or(0xFFFF);
    if (localId_ == 1) {
        if (pendingStart_ > epoch_) {
            open(pendingStart_);
            return {kStart, localWord};
        }
        outgoing_.push_back({LinkPacket::Kind::Hello, epoch_, 0, {localWord}});
        return {theirs, localWord};
    }
    // La palabra de arranque solo viaja como aviso: repetida como saludo,
    // el secundario la vería dos veces y quedaría una transferencia atrás.
    if (localWord != kStart) {
        outgoing_.push_back({LinkPacket::Kind::Hello, epoch_, 0, {localWord}});
    } else if (peerHello_) {
        outgoing_.push_back({LinkPacket::Kind::Start, epoch_ + 1, 0, {}});
        open(epoch_ + 1);
        return {kStart, kSlaveHello};
    }
    return {localWord, theirs};
}

void LinkPipe::open(uint32_t epoch) {
    established_ = true;
    epoch_ = epoch;
    index_ = 0;
    sum_ = 0;
    own_.clear();
    peer_.erase(peer_.begin(), peer_.lower_bound({epoch, 0}));
}

void LinkPipe::receive(const LinkPacket& packet) {
    switch (packet.kind) {
    case LinkPacket::Kind::Hello:
        peerHello_ = packet.words[0];
        helloAge_ = 0;
        break;
    case LinkPacket::Kind::Start:
        pendingStart_ = packet.epoch;
        break;
    case LinkPacket::Kind::Words:
        if (packet.epoch >= epoch_) peer_[{packet.epoch, packet.cycle}] = packet.words;
        break;
    }
}

std::vector<LinkPacket> LinkPipe::takeOutgoing() { return std::exchange(outgoing_, {}); }

bool LinkPipe::handshaking() const { return !established_; }

bool LinkPipe::peerGreeting() const {
    return !established_ && (pendingStart_ > epoch_ || peerHello_.has_value());
}

bool LinkPipe::hasPeerCycle(uint32_t cycle) const {
    return cycle < delay_ || peer_.count({epoch_, cycle - delay_}) != 0;
}

bool LinkPipe::ready() const { return !established_ || hasPeerCycle((index_ + 8) / 9); }

void LinkPipe::close() {
    established_ = false;
    own_.clear();
    peerHello_.reset();
}

void LinkPipe::tickFrame() {
    if (peerHello_ && ++helloAge_ >= kHelloFrames) peerHello_.reset();
}
