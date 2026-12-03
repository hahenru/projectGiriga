#ifndef GIRIGARA_NETWORK_NETWORK_EVENT_H
#define GIRIGARA_NETWORK_NETWORK_EVENT_H

#include <Event/Event.h>
#include <Network/NetworkProtocol.h>
#include <cstdint>
#include <vector>

// 入站事件（ENet -> 引擎 EventBus，供系統層處理連線與 targetSceneId == 0 的訊息）
class NetPeerConnectedEvent : public Event {
public:
    explicit NetPeerConnectedEvent(uint32_t id) : peerId(id) {}
    uint32_t peerId = 0;
};

class NetPeerDisconnectedEvent : public Event {
public:
    explicit NetPeerDisconnectedEvent(uint32_t id) : peerId(id) {}
    uint32_t peerId = 0;
};

class NetPacketReceivedEvent : public Event {
public:
    NetPacketReceivedEvent(uint32_t peer,
                           uint8_t ch,
                           NetProtocol::PacketHeader hdr,
                           std::vector<uint8_t> data,
                           std::vector<NetProtocol::HeaderExtension> exts = {})
        : peerId(peer),
          channel(ch),
          header(hdr),
          payload(std::move(data)),
          extensions(std::move(exts)) {}

    uint32_t peerId = 0;
    uint8_t channel = 0;
    NetProtocol::PacketHeader header;
    std::vector<uint8_t> payload;
    std::vector<NetProtocol::HeaderExtension> extensions;
};

// 出站事件（任何執行緒的 Scene / EchoSpirit / UI 皆可透過 EventBus::enqueue 安全送出）
class NetSendPacketEvent : public Event {
public:
    NetSendPacketEvent(uint32_t peer,
                       uint16_t type,
                       uint64_t sceneId,
                       std::vector<uint8_t> data,
                       uint8_t ch = 0,
                       bool isReliable = true,
                       uint32_t seq = 0,
                       uint16_t packetFlags = NetProtocol::Flags::None)
        : peerId(peer),
          channel(ch),
          msgType(type),
          targetSceneId(sceneId),
          sequence(seq),
          flags(packetFlags),
          reliable(isReliable),
          payload(std::move(data)) {}

    uint32_t peerId = 0;
    uint8_t channel = 0;
    uint16_t msgType = NetProtocol::MsgType::None;
    uint64_t targetSceneId = 0;
    uint32_t sequence = 0;
    uint16_t flags = NetProtocol::Flags::None;
    bool reliable = true;
    std::vector<uint8_t> payload;
};

class NetBroadcastPacketEvent : public Event {
public:
    NetBroadcastPacketEvent(uint64_t sceneId,
                            uint16_t type,
                            std::vector<uint8_t> data,
                            uint8_t ch = 0,
                            bool isReliable = true,
                            uint32_t seq = 0,
                            uint16_t packetFlags = NetProtocol::Flags::None)
        : targetSceneId(sceneId),
          channel(ch),
          msgType(type),
          sequence(seq),
          flags(packetFlags),
          reliable(isReliable),
          payload(std::move(data)) {}

    uint64_t targetSceneId = 0; // 0 = 全服廣播；非 0 = 僅廣播給已綁定該 SceneID 的 Peer
    uint8_t channel = 0;
    uint16_t msgType = NetProtocol::MsgType::None;
    uint32_t sequence = 0;
    uint16_t flags = NetProtocol::Flags::None;
    bool reliable = true;
    std::vector<uint8_t> payload;
};

#endif // GIRIGARA_NETWORK_NETWORK_EVENT_H
