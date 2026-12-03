#include <Network/NetworkSystem.h>
#include <Network/NetworkProtocol.h>

NetworkSystem::NetworkSystem(ENetNode& node, EventBus& eventBus, SceneManager& sceneManager, LoggerSystem& logger)
    : m_node(node),
      m_eventBus(eventBus),
      m_sceneManager(sceneManager),
      m_logger(logger) {
    bindNodeCallbacks();
    bindEventBusHandlers();
}

NetworkSystem::~NetworkSystem() {
    m_eventBus.unsubscribeByOwner(getID());
    m_node.setOnConnect(nullptr);
    m_node.setOnDisconnect(nullptr);
    m_node.setOnReceive(nullptr);
}

void NetworkSystem::bindPeerToScene(uint32_t peerId, SceneID sceneId) {
    if (sceneId == 0) return;
    m_peerScenes[peerId].insert(sceneId);
    m_scenePeers[sceneId].insert(peerId);
}

void NetworkSystem::unbindPeerFromScene(uint32_t peerId, SceneID sceneId) {
    if (auto it = m_peerScenes.find(peerId); it != m_peerScenes.end()) {
        it->second.erase(sceneId);
        if (it->second.empty()) {
            m_peerScenes.erase(it);
        }
    }
    if (auto it = m_scenePeers.find(sceneId); it != m_scenePeers.end()) {
        it->second.erase(peerId);
        if (it->second.empty()) {
            m_scenePeers.erase(it);
        }
    }
}

void NetworkSystem::unbindPeerFromAllScenes(uint32_t peerId) {
    auto it = m_peerScenes.find(peerId);
    if (it == m_peerScenes.end()) return;

    for (SceneID sceneId : it->second) {
        if (auto sit = m_scenePeers.find(sceneId); sit != m_scenePeers.end()) {
            sit->second.erase(peerId);
            if (sit->second.empty()) {
                m_scenePeers.erase(sit);
            }
        }
    }
    m_peerScenes.erase(it);
}

bool NetworkSystem::isPeerInScene(uint32_t peerId, SceneID sceneId) const {
    auto it = m_peerScenes.find(peerId);
    if (it == m_peerScenes.end()) return false;
    return it->second.contains(sceneId);
}

void NetworkSystem::bindNodeCallbacks() {
    m_node.setOnConnect([this](uint32_t peerId) {
        handleConnect(peerId);
    });
    m_node.setOnDisconnect([this](uint32_t peerId) {
        handleDisconnect(peerId);
    });
    m_node.setOnReceive([this](uint32_t peerId, uint8_t channel, const uint8_t* data, size_t size) {
        handleReceive(peerId, channel, data, size);
    });
}

void NetworkSystem::bindEventBusHandlers() {
    m_eventBus.subscribe<NetSendPacketEvent>([this](NetSendPacketEvent& e) {
        handleSendEvent(e);
    }, getID());

    m_eventBus.subscribe<NetBroadcastPacketEvent>([this](NetBroadcastPacketEvent& e) {
        handleBroadcastEvent(e);
    }, getID());
}

void NetworkSystem::handleConnect(uint32_t peerId) {
    m_logger.info("[NetworkSystem] Peer connected: " + std::to_string(peerId));
    m_eventBus.publish(NetPeerConnectedEvent{ peerId });
}

void NetworkSystem::handleDisconnect(uint32_t peerId) {
    m_logger.info("[NetworkSystem] Peer disconnected: " + std::to_string(peerId));

    // 通知該 Peer 所在的所有場景（各自執行緒安全處理清理）
    if (auto it = m_peerScenes.find(peerId); it != m_peerScenes.end()) {
        for (SceneID sceneId : it->second) {
            SceneNetMessage msg;
            msg.peerId = peerId;
            msg.msgType = NetProtocol::MsgType::PeerDisconnected;
            m_sceneManager.routeNetMessage(sceneId, std::move(msg));
        }
    }
    unbindPeerFromAllScenes(peerId);
    m_eventBus.publish(NetPeerDisconnectedEvent{ peerId });
}

void NetworkSystem::handleReceive(uint32_t peerId, uint8_t channel, const uint8_t* data, size_t size) {
    NetProtocol::DecodedPacket decoded;
    if (!NetProtocol::deserializePacket(data, size, decoded)) {
        m_logger.warn("[NetworkSystem] Dropped malformed packet from peer " + std::to_string(peerId));
        return;
    }

    if (decoded.header.targetSceneId == 0) {
        m_eventBus.publish(NetPacketReceivedEvent{
            peerId,
            channel,
            decoded.header,
            std::move(decoded.payload),
            std::move(decoded.extensions)
        });
        return;
    }

    // 若為 Server 端且已有場景綁定表，可驗證權限；若該場景存在即投遞至其執行緒安全收件匣
    SceneNetMessage sceneMsg;
    sceneMsg.peerId = peerId;
    sceneMsg.channel = channel;
    sceneMsg.msgType = decoded.header.msgType;
    sceneMsg.sequence = decoded.header.sequence;
    sceneMsg.payload = std::move(decoded.payload);

    if (!m_sceneManager.routeNetMessage(decoded.header.targetSceneId, std::move(sceneMsg))) {
        m_logger.warn("[NetworkSystem] Target scene " + std::to_string(decoded.header.targetSceneId) + " not mounted.");
    }
}

void NetworkSystem::handleSendEvent(const NetSendPacketEvent& e) {
    NetProtocol::PacketHeader header;
    header.flags = e.flags;
    header.msgType = e.msgType;
    header.sequence = e.sequence;
    header.targetSceneId = e.targetSceneId;
    header.payloadSize = static_cast<uint32_t>(e.payload.size());

    auto bytes = NetProtocol::serializePacket(header, e.payload.data(), e.payload.size());
    m_node.send(e.peerId, e.channel, bytes.data(), bytes.size(), e.reliable);
}

void NetworkSystem::handleBroadcastEvent(const NetBroadcastPacketEvent& e) {
    NetProtocol::PacketHeader header;
    header.flags = e.flags;
    header.msgType = e.msgType;
    header.sequence = e.sequence;
    header.targetSceneId = e.targetSceneId;
    header.payloadSize = static_cast<uint32_t>(e.payload.size());

    auto bytes = NetProtocol::serializePacket(header, e.payload.data(), e.payload.size());

    if (e.targetSceneId == 0) {
        m_node.broadcast(e.channel, bytes.data(), bytes.size(), e.reliable);
        return;
    }

    auto it = m_scenePeers.find(e.targetSceneId);
    if (it == m_scenePeers.end()) return;

    for (uint32_t peerId : it->second) {
        m_node.send(peerId, e.channel, bytes.data(), bytes.size(), e.reliable);
    }
}
