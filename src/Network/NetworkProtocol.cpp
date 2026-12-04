#include <Network/NetworkProtocol.h>
#include <cstring>

namespace NetProtocol {
namespace {
    void writeU16LE(std::vector<uint8_t>& out, uint16_t v) {
        out.push_back(static_cast<uint8_t>(v & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    }

    void writeU32LE(std::vector<uint8_t>& out, uint32_t v) {
        out.push_back(static_cast<uint8_t>(v & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    }

    void writeU64LE(std::vector<uint8_t>& out, uint64_t v) {
        for (int i = 0; i < 8; ++i) {
            out.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFF));
        }
    }

    uint16_t readU16LE(const uint8_t* p) {
        return static_cast<uint16_t>(p[0]) |
               (static_cast<uint16_t>(p[1]) << 8);
    }

    uint32_t readU32LE(const uint8_t* p) {
        return static_cast<uint32_t>(p[0]) |
               (static_cast<uint32_t>(p[1]) << 8) |
               (static_cast<uint32_t>(p[2]) << 16) |
               (static_cast<uint32_t>(p[3]) << 24);
    }

    uint64_t readU64LE(const uint8_t* p) {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) {
            v |= (static_cast<uint64_t>(p[i]) << (i * 8));
        }
        return v;
    }
}

std::vector<uint8_t> serializePacket(const PacketHeader& header,
                                     const uint8_t* payload,
                                     size_t payloadSize,
                                     const std::vector<HeaderExtension>& extensions) {
    uint16_t flags = header.flags;
    size_t extBytes = 0;
    if (!extensions.empty()) {
        flags |= Flags::HasExtensions;
        extBytes = 2; // uint16_t extCount
        for (const auto& ext : extensions) {
            extBytes += 4 + ext.value.size(); // uint16_t type + uint16_t len + bytes
        }
    }

    std::vector<uint8_t> out;
    out.reserve(kBaseHeaderSize + extBytes + payloadSize);

    writeU16LE(out, header.magic);
    out.push_back(header.version);
    out.push_back(kBaseHeaderSize);
    writeU16LE(out, flags);
    writeU16LE(out, header.msgType);
    writeU32LE(out, header.sequence);
    writeU64LE(out, header.targetSceneId);
    writeU32LE(out, static_cast<uint32_t>(payloadSize));

    if (!extensions.empty()) {
        writeU16LE(out, static_cast<uint16_t>(extensions.size()));
        for (const auto& ext : extensions) {
            writeU16LE(out, ext.type);
            writeU16LE(out, static_cast<uint16_t>(ext.value.size()));
            out.insert(out.end(), ext.value.begin(), ext.value.end());
        }
    }

    if (payload && payloadSize > 0) {
        out.insert(out.end(), payload, payload + payloadSize);
    }

    return out;
}

bool deserializePacket(const uint8_t* rawData,
                       size_t rawSize,
                       DecodedPacket& outPacket) {
    if (!rawData || rawSize < kBaseHeaderSize) return false;

    PacketHeader& h = outPacket.header;
    h.magic         = readU16LE(rawData + 0);
    h.version       = rawData[2];
    h.headerSize    = rawData[3];
    h.flags         = readU16LE(rawData + 4);
    h.msgType       = readU16LE(rawData + 6);
    h.sequence      = readU32LE(rawData + 8);
    h.targetSceneId = readU64LE(rawData + 12);
    h.payloadSize   = readU32LE(rawData + 20);

    if (h.magic != kMagic) return false;
    if (h.headerSize < kBaseHeaderSize || rawSize < h.headerSize) return false;

    // 若未來版本擴大了固定標頭，舊版解析器可依 headerSize 安全跳過未知欄位
    size_t cursor = h.headerSize;
    outPacket.extensions.clear();

    if ((h.flags & Flags::HasExtensions) != 0) {
        if (cursor + 2 > rawSize) return false;
        uint16_t extCount = readU16LE(rawData + cursor);
        cursor += 2;

        outPacket.extensions.reserve(extCount);
        for (uint16_t i = 0; i < extCount; ++i) {
            if (cursor + 4 > rawSize) return false;
            HeaderExtension ext;
            ext.type = readU16LE(rawData + cursor);
            uint16_t extLen = readU16LE(rawData + cursor + 2);
            cursor += 4;
            if (cursor + extLen > rawSize) return false;
            ext.value.assign(rawData + cursor, rawData + cursor + extLen);
            cursor += extLen;
            outPacket.extensions.push_back(std::move(ext));
        }
    }

    if (cursor + h.payloadSize > rawSize) return false;
    outPacket.payload.assign(rawData + cursor, rawData + cursor + h.payloadSize);
    return true;
}
}
