#ifndef GIRIGARA_NETWORK_NETWORK_PROTOCOL_H
#define GIRIGARA_NETWORK_NETWORK_PROTOCOL_H

#include <cstdint>
#include <cstddef>
#include <vector>

namespace NetProtocol {
    constexpr uint16_t kMagic = 0x4752; // "GR" (Girigara)
    constexpr uint8_t  kCurrentVersion = 1;
    constexpr uint8_t  kBaseHeaderSize = 24;

    // 封包旗標 Bitmask（未來可擴充壓縮、加密、TLV 擴展段等）
    namespace Flags {
        constexpr uint16_t None          = 0x0000;
        constexpr uint16_t Compressed    = 0x0001; // Payload 經 miniz 壓縮
        constexpr uint16_t Encrypted     = 0x0002; // Payload 已加密
        constexpr uint16_t HasExtensions = 0x0004; // Header 與 Payload 之間含 TLV 擴展段
    }

    // 內建系統訊息類型（0~999 保留給引擎核心，1000+ 供遊戲邏輯自訂）
    namespace MsgType {
        constexpr uint16_t None             = 0;
        constexpr uint16_t Handshake        = 1;
        constexpr uint16_t Heartbeat        = 2;
        constexpr uint16_t JoinScene        = 3;
        constexpr uint16_t LeaveScene       = 4;
        constexpr uint16_t PeerDisconnected = 5;
        constexpr uint16_t InputCommand     = 10; // Client -> Server 玩家輸入指令
        constexpr uint16_t SpiritSnapshot   = 11; // Server -> Client EchoSpirit 3D 狀態快照
        constexpr uint16_t GameCustomBase   = 1000;
    }

    // 可選 TLV 擴展欄位（當 flags & Flags::HasExtensions 時附加於基本標頭後）
    struct HeaderExtension {
        uint16_t type = 0;
        std::vector<uint8_t> value;
    };

    // 固定 24-byte 基礎線格式標頭（採用顯式 Little-Endian 序列化，不受編譯器對齊影響）
    struct PacketHeader {
        uint16_t magic = kMagic;
        uint8_t  version = kCurrentVersion;
        uint8_t  headerSize = kBaseHeaderSize;
        uint16_t flags = Flags::None;
        uint16_t msgType = MsgType::None;
        uint32_t sequence = 0;
        uint64_t targetSceneId = 0; // 0 = 全域/系統層，非 0 = 路由至指定 SceneID
        uint32_t payloadSize = 0;
    };

    struct DecodedPacket {
        PacketHeader header;
        std::vector<HeaderExtension> extensions;
        std::vector<uint8_t> payload;
    };

    std::vector<uint8_t> serializePacket(const PacketHeader& header,
                                         const uint8_t* payload,
                                         size_t payloadSize,
                                         const std::vector<HeaderExtension>& extensions = {});

    bool deserializePacket(const uint8_t* rawData,
                           size_t rawSize,
                           DecodedPacket& outPacket);
}

#endif // GIRIGARA_NETWORK_NETWORK_PROTOCOL_H
