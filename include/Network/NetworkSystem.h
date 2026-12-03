#ifndef GIRIGARA_NETWORK_NETWORK_SYSTEM_H
#define GIRIGARA_NETWORK_NETWORK_SYSTEM_H

#include <Core/Export.h>
#include <Core/Identifiable.h>
#include <Event/EventBus.h>
#include <Network/ENetNode.h>
#include <Network/NetworkEvent.h>
#include <Scene/SceneManager.h>
#include <System/LoggerSystem.h>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>

class GIRIGARA_API NetworkSystem : public Identifiable {
public:
    NetworkSystem(ENetNode& node, EventBus& eventBus, SceneManager& sceneManager, LoggerSystem& logger);
    ~NetworkSystem() override;

    NetworkSystem(const NetworkSystem&) = delete;
    NetworkSystem& operator=(const NetworkSystem&) = delete;

    // 多對多路由綁定（支援單一 Peer 同時訂閱/觀察多個場景）
    void bindPeerToScene(uint32_t peerId, SceneID sceneId);
    void unbindPeerFromScene(uint32_t peerId, SceneID sceneId);
    void unbindPeerFromAllScenes(uint32_t peerId);
    bool isPeerInScene(uint32_t peerId, SceneID sceneId) const;

private:
    void bindNodeCallbacks();
    void bindEventBusHandlers();

    void handleConnect(uint32_t peerId);
    void handleDisconnect(uint32_t peerId);
    void handleReceive(uint32_t peerId, uint8_t channel, const uint8_t* data, size_t size);

    void handleSendEvent(const NetSendPacketEvent& e);
    void handleBroadcastEvent(const NetBroadcastPacketEvent& e);

    ENetNode& m_node;
    EventBus& m_eventBus;
    SceneManager& m_sceneManager;
    LoggerSystem& m_logger;

    std::unordered_map<uint32_t, std::unordered_set<SceneID>> m_peerScenes;
    std::unordered_map<SceneID, std::unordered_set<uint32_t>> m_scenePeers;
};

#endif // GIRIGARA_NETWORK_NETWORK_SYSTEM_H
