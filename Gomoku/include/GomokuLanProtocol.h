#ifndef GOMOKU_LAN_PROTOCOL_H
#define GOMOKU_LAN_PROTOCOL_H

#include <Network/NetworkProtocol.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace GomokuLan {

    namespace Msg {
        constexpr uint16_t HelloWithToken    = NetProtocol::MsgType::GameCustomBase + 1;
        constexpr uint16_t TokenAssign       = NetProtocol::MsgType::GameCustomBase + 2;
        constexpr uint16_t SetTeamChoice     = NetProtocol::MsgType::GameCustomBase + 3;
        constexpr uint16_t SetReady          = NetProtocol::MsgType::GameCustomBase + 4;
        constexpr uint16_t RoomSnapshot      = NetProtocol::MsgType::GameCustomBase + 5;
        constexpr uint16_t EnterAborted      = NetProtocol::MsgType::GameCustomBase + 6;
        constexpr uint16_t MatchSnapshot     = NetProtocol::MsgType::GameCustomBase + 7;
        constexpr uint16_t CastMoveVote      = NetProtocol::MsgType::GameCustomBase + 8;
        constexpr uint16_t CastUndoVote      = NetProtocol::MsgType::GameCustomBase + 9;
        constexpr uint16_t CastSurrenderVote = NetProtocol::MsgType::GameCustomBase + 10;
        constexpr uint16_t CastLockInVote    = NetProtocol::MsgType::GameCustomBase + 11;
        constexpr uint16_t MatchSceneLoaded  = NetProtocol::MsgType::GameCustomBase + 12;
        constexpr uint16_t HeartbeatPing     = NetProtocol::MsgType::Heartbeat;
    }

    enum class MatchMode : uint8_t {
        OneVsOne   = 0,
        OneVsMany  = 1,
        ManyVsMany = 2
    };

    enum class TeamChoice : uint8_t {
        Spectator = 0,
        Black     = 1,
        White     = 2,
        Random    = 3
    };

    enum class AssignedRole : uint8_t {
        Spectator = 0,
        Black     = 1,
        White     = 2
    };

    enum class SessionPhase : uint8_t {
        Disconnected      = 0,
        Knocking          = 1,
        Authenticating    = 2,
        InRoom            = 3,
        EnteringCountdown = 4,
        InMatch           = 5,
        MatchEnded        = 6
    };

    // 總統套房開局同步階段：等待全體玩家回報場景載入完成 -> 5 秒倒數 -> 正式開始遊戲循環
    enum class MatchStartStage : uint8_t {
        WaitingPlayers = 0,
        Countdown      = 1,
        Playing        = 2
    };

    // 輕量 Little-Endian 二進位寫入器
    class ByteWriter {
    public:
        void writeU8(uint8_t v) { m_buf.push_back(v); }
        void writeU16(uint16_t v) {
            m_buf.push_back(static_cast<uint8_t>(v & 0xFF));
            m_buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        }
        void writeU32(uint32_t v) {
            for (int i = 0; i < 4; ++i) m_buf.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFF));
        }
        void writeU64(uint64_t v) {
            for (int i = 0; i < 8; ++i) m_buf.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFF));
        }
        void writeF32(float v) {
            uint32_t bits = 0;
            std::memcpy(&bits, &v, sizeof(bits));
            writeU32(bits);
        }
        void writeString(const std::string& s) {
            uint16_t len = static_cast<uint16_t>(s.size() > 65535 ? 65535 : s.size());
            writeU16(len);
            m_buf.insert(m_buf.end(), s.begin(), s.begin() + len);
        }
        std::vector<uint8_t> take() { return std::move(m_buf); }

    private:
        std::vector<uint8_t> m_buf;
    };

    // 輕量 Little-Endian 二進位讀取器
    class ByteReader {
    public:
        ByteReader(const uint8_t* data, size_t size) : m_data(data), m_size(size) {}

        bool readU8(uint8_t& out) {
            if (m_pos + 1 > m_size) return false;
            out = m_data[m_pos++];
            return true;
        }
        bool readU16(uint16_t& out) {
            if (m_pos + 2 > m_size) return false;
            out = static_cast<uint16_t>(m_data[m_pos]) |
                  (static_cast<uint16_t>(m_data[m_pos + 1]) << 8);
            m_pos += 2;
            return true;
        }
        bool readU32(uint32_t& out) {
            if (m_pos + 4 > m_size) return false;
            out = 0;
            for (int i = 0; i < 4; ++i) out |= (static_cast<uint32_t>(m_data[m_pos + i]) << (i * 8));
            m_pos += 4;
            return true;
        }
        bool readU64(uint64_t& out) {
            if (m_pos + 8 > m_size) return false;
            out = 0;
            for (int i = 0; i < 8; ++i) out |= (static_cast<uint64_t>(m_data[m_pos + i]) << (i * 8));
            m_pos += 8;
            return true;
        }
        bool readF32(float& out) {
            uint32_t bits = 0;
            if (!readU32(bits)) return false;
            std::memcpy(&out, &bits, sizeof(out));
            return true;
        }
        bool readString(std::string& out) {
            uint16_t len = 0;
            if (!readU16(len)) return false;
            if (m_pos + len > m_size) return false;
            out.assign(reinterpret_cast<const char*>(m_data + m_pos), len);
            m_pos += len;
            return true;
        }

    private:
        const uint8_t* m_data = nullptr;
        size_t m_size = 0;
        size_t m_pos = 0;
    };

} // namespace GomokuLan

#endif // GOMOKU_LAN_PROTOCOL_H
