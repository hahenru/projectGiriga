#include <Platform/ApkSignatureInspector.h>

#ifdef __ANDROID__
#include <Platform/AndroidBridge.h>
#endif

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr std::uint32_t kApkSigSchemeV2BlockId  = 0x7109871aU;
constexpr std::uint32_t kApkSigSchemeV3BlockId  = 0xf05368c0U;
constexpr std::uint32_t kApkSigSchemeV31BlockId = 0x1b93ad61U;
constexpr std::uint32_t kProofOfRotationAttrId  = 0x3ba06f8cU;

constexpr std::uint32_t kSigAlgRsaPssSha256      = 0x0101U;
constexpr std::uint32_t kSigAlgRsaPssSha512      = 0x0102U;
constexpr std::uint32_t kSigAlgRsaPkcs1V15Sha256 = 0x0103U;
constexpr std::uint32_t kSigAlgRsaPkcs1V15Sha512 = 0x0104U;
constexpr std::uint32_t kSigAlgEcdsaSha256       = 0x0201U;
constexpr std::uint32_t kSigAlgEcdsaSha512       = 0x0202U;

constexpr std::size_t kChunkSizeBytes = 1024U * 1024U; // 1 MiB

// =============================================================================
// 基礎工具：Little-Endian 讀取與 Hex 編碼
// =============================================================================
std::uint16_t readU16LE(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0]) |
           (static_cast<std::uint16_t>(p[1]) << 8);
}

std::uint32_t readU32LE(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint64_t readU64LE(const std::uint8_t* p) {
    std::uint64_t v = 0;
    for (int i = 7; i >= 0; --i) {
        v = (v << 8) | static_cast<std::uint64_t>(p[i]);
    }
    return v;
}

void writeU32LE(std::uint8_t* p, std::uint32_t v) {
    p[0] = static_cast<std::uint8_t>(v & 0xFFU);
    p[1] = static_cast<std::uint8_t>((v >> 8) & 0xFFU);
    p[2] = static_cast<std::uint8_t>((v >> 16) & 0xFFU);
    p[3] = static_cast<std::uint8_t>((v >> 24) & 0xFFU);
}

std::string toUpperHex(const std::uint8_t* data, std::size_t len, bool colonSeparated = false) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(len * (colonSeparated ? 3U : 2U));
    for (std::size_t i = 0; i < len; ++i) {
        if (colonSeparated && i > 0) out.push_back(':');
        out.push_back(kHex[(data[i] >> 4) & 0x0FU]);
        out.push_back(kHex[data[i] & 0x0FU]);
    }
    return out;
}

// =============================================================================
// 純 C++23 SHA-256（FIPS 180-4，零外部依賴）
// =============================================================================
class Sha256 {
public:
    Sha256() { reset(); }

    void reset() {
        m_state = {
            0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
            0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U
        };
        m_totalBytes = 0;
        m_bufLen = 0;
    }

    void update(const std::uint8_t* data, std::size_t len) {
        m_totalBytes += len;
        std::size_t idx = 0;
        if (m_bufLen > 0) {
            const std::size_t need = 64U - m_bufLen;
            const std::size_t take = std::min(need, len);
            std::memcpy(m_buf.data() + m_bufLen, data, take);
            m_bufLen += take;
            idx += take;
            if (m_bufLen == 64U) {
                compress(m_buf.data());
                m_bufLen = 0;
            }
        }
        while (idx + 64U <= len) {
            compress(data + idx);
            idx += 64U;
        }
        if (idx < len) {
            m_bufLen = len - idx;
            std::memcpy(m_buf.data(), data + idx, m_bufLen);
        }
    }

    std::array<std::uint8_t, 32> finalize() {
        const std::uint64_t totalBits = m_totalBytes * 8ULL;
        const std::uint8_t padStart = 0x80U;
        update(&padStart, 1U);
        const std::uint8_t zero = 0x00U;
        while (m_bufLen != 56U) {
            update(&zero, 1U);
        }
        std::array<std::uint8_t, 8> lenBytes{};
        for (int i = 0; i < 8; ++i) {
            lenBytes[i] = static_cast<std::uint8_t>((totalBits >> (56 - i * 8)) & 0xFFU);
        }
        update(lenBytes.data(), 8U);

        std::array<std::uint8_t, 32> digest{};
        for (std::size_t i = 0; i < 8U; ++i) {
            digest[i * 4 + 0] = static_cast<std::uint8_t>((m_state[i] >> 24) & 0xFFU);
            digest[i * 4 + 1] = static_cast<std::uint8_t>((m_state[i] >> 16) & 0xFFU);
            digest[i * 4 + 2] = static_cast<std::uint8_t>((m_state[i] >> 8) & 0xFFU);
            digest[i * 4 + 3] = static_cast<std::uint8_t>(m_state[i] & 0xFFU);
        }
        return digest;
    }

    static std::array<std::uint8_t, 32> hash(const std::uint8_t* data, std::size_t len) {
        Sha256 h;
        h.update(data, len);
        return h.finalize();
    }

private:
    static std::uint32_t rotr(std::uint32_t x, unsigned int n) {
        return (x >> n) | (x << (32U - n));
    }

    void compress(const std::uint8_t block[64]) {
        static constexpr std::array<std::uint32_t, 64> kK = {
            0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
            0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
            0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
            0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
            0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
            0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
            0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
            0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
        };

        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(block[i * 4 + 0]) << 24) |
                   (static_cast<std::uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<std::uint32_t>(block[i * 4 + 2]) << 8) |
                   static_cast<std::uint32_t>(block[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        std::uint32_t a = m_state[0], b = m_state[1], c = m_state[2], d = m_state[3];
        std::uint32_t e = m_state[4], f = m_state[5], g = m_state[6], h = m_state[7];

        for (int i = 0; i < 64; ++i) {
            const std::uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t ch = (e & f) ^ ((~e) & g);
            const std::uint32_t temp1 = h + S1 + ch + kK[i] + w[i];
            const std::uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = S0 + maj;

            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }

        m_state[0] += a; m_state[1] += b; m_state[2] += c; m_state[3] += d;
        m_state[4] += e; m_state[5] += f; m_state[6] += g; m_state[7] += h;
    }

    std::array<std::uint32_t, 8> m_state{};
    std::array<std::uint8_t, 64> m_buf{};
    std::uint64_t m_totalBytes = 0;
    std::size_t m_bufLen = 0;
};

// =============================================================================
// 純 C++23 SHA-512（FIPS 180-4，支援 SHA-512 簽章演算法）
// =============================================================================
class Sha512 {
public:
    Sha512() { reset(); }

    void reset() {
        m_state = {
            0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
            0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL
        };
        m_totalBytes = 0;
        m_bufLen = 0;
    }

    void update(const std::uint8_t* data, std::size_t len) {
        m_totalBytes += len;
        std::size_t idx = 0;
        if (m_bufLen > 0) {
            const std::size_t need = 128U - m_bufLen;
            const std::size_t take = std::min(need, len);
            std::memcpy(m_buf.data() + m_bufLen, data, take);
            m_bufLen += take;
            idx += take;
            if (m_bufLen == 128U) {
                compress(m_buf.data());
                m_bufLen = 0;
            }
        }
        while (idx + 128U <= len) {
            compress(data + idx);
            idx += 128U;
        }
        if (idx < len) {
            m_bufLen = len - idx;
            std::memcpy(m_buf.data(), data + idx, m_bufLen);
        }
    }

    std::array<std::uint8_t, 64> finalize() {
        const std::uint64_t totalBitsLo = m_totalBytes * 8ULL;
        const std::uint64_t totalBitsHi = m_totalBytes >> 61;
        const std::uint8_t padStart = 0x80U;
        update(&padStart, 1U);
        const std::uint8_t zero = 0x00U;
        while (m_bufLen != 112U) {
            update(&zero, 1U);
        }
        std::array<std::uint8_t, 16> lenBytes{};
        for (int i = 0; i < 8; ++i) {
            lenBytes[i]     = static_cast<std::uint8_t>((totalBitsHi >> (56 - i * 8)) & 0xFFU);
            lenBytes[i + 8] = static_cast<std::uint8_t>((totalBitsLo >> (56 - i * 8)) & 0xFFU);
        }
        update(lenBytes.data(), 16U);

        std::array<std::uint8_t, 64> digest{};
        for (std::size_t i = 0; i < 8U; ++i) {
            for (int b = 0; b < 8; ++b) {
                digest[i * 8 + b] = static_cast<std::uint8_t>((m_state[i] >> (56 - b * 8)) & 0xFFU);
            }
        }
        return digest;
    }

    static std::array<std::uint8_t, 64> hash(const std::uint8_t* data, std::size_t len) {
        Sha512 h;
        h.update(data, len);
        return h.finalize();
    }

private:
    static std::uint64_t rotr(std::uint64_t x, unsigned int n) {
        return (x >> n) | (x << (64U - n));
    }

    void compress(const std::uint8_t block[128]) {
        static constexpr std::array<std::uint64_t, 80> kK = {
            0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
            0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
            0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
            0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
            0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
            0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
            0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
            0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
            0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
            0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
            0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
            0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
            0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
            0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
            0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
            0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
            0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
            0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
            0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
            0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL
        };

        std::uint64_t w[80];
        for (int i = 0; i < 16; ++i) {
            std::uint64_t v = 0;
            for (int b = 0; b < 8; ++b) {
                v = (v << 8) | static_cast<std::uint64_t>(block[i * 8 + b]);
            }
            w[i] = v;
        }
        for (int i = 16; i < 80; ++i) {
            const std::uint64_t s0 = rotr(w[i - 15], 1) ^ rotr(w[i - 15], 8) ^ (w[i - 15] >> 7);
            const std::uint64_t s1 = rotr(w[i - 2], 19) ^ rotr(w[i - 2], 61) ^ (w[i - 2] >> 6);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        std::uint64_t a = m_state[0], b = m_state[1], c = m_state[2], d = m_state[3];
        std::uint64_t e = m_state[4], f = m_state[5], g = m_state[6], h = m_state[7];

        for (int i = 0; i < 80; ++i) {
            const std::uint64_t S1 = rotr(e, 14) ^ rotr(e, 18) ^ rotr(e, 41);
            const std::uint64_t ch = (e & f) ^ ((~e) & g);
            const std::uint64_t temp1 = h + S1 + ch + kK[i] + w[i];
            const std::uint64_t S0 = rotr(a, 28) ^ rotr(a, 34) ^ rotr(a, 39);
            const std::uint64_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint64_t temp2 = S0 + maj;

            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }

        m_state[0] += a; m_state[1] += b; m_state[2] += c; m_state[3] += d;
        m_state[4] += e; m_state[5] += f; m_state[6] += g; m_state[7] += h;
    }

    std::array<std::uint64_t, 8> m_state{};
    std::array<std::uint8_t, 128> m_buf{};
    std::uint64_t m_totalBytes = 0;
    std::size_t m_bufLen = 0;
};

// =============================================================================
// 輕量級大數（BigUint）— 用於純 C++ RSA 公鑰驗簽（sig^e mod n）
// =============================================================================
struct BigUint {
    std::vector<std::uint32_t> limbs; // little-endian limbs

    void trim() {
        while (!limbs.empty() && limbs.back() == 0U) {
            limbs.pop_back();
        }
    }

    bool isZero() const { return limbs.empty(); }

    std::size_t bitLength() const {
        if (limbs.empty()) return 0;
        std::uint32_t top = limbs.back();
        std::size_t bits = (limbs.size() - 1U) * 32U;
        while (top > 0) {
            ++bits;
            top >>= 1;
        }
        return bits;
    }

    bool getBit(std::size_t bitIdx) const {
        const std::size_t limbIdx = bitIdx / 32U;
        if (limbIdx >= limbs.size()) return false;
        return ((limbs[limbIdx] >> (bitIdx % 32U)) & 1U) != 0U;
    }

    static BigUint fromBigEndian(const std::uint8_t* data, std::size_t len) {
        BigUint out;
        while (len > 0 && *data == 0U) {
            ++data;
            --len;
        }
        out.limbs.assign((len + 3U) / 4U, 0U);
        for (std::size_t i = 0; i < len; ++i) {
            const std::size_t byteFromLsb = len - 1U - i;
            out.limbs[byteFromLsb / 4U] |= static_cast<std::uint32_t>(data[i]) << ((byteFromLsb % 4U) * 8U);
        }
        out.trim();
        return out;
    }

    std::vector<std::uint8_t> toBigEndianFixed(std::size_t outLen) const {
        std::vector<std::uint8_t> out(outLen, 0U);
        for (std::size_t i = 0; i < outLen; ++i) {
            const std::size_t byteFromLsb = outLen - 1U - i;
            const std::size_t limbIdx = byteFromLsb / 4U;
            if (limbIdx < limbs.size()) {
                out[i] = static_cast<std::uint8_t>((limbs[limbIdx] >> ((byteFromLsb % 4U) * 8U)) & 0xFFU);
            }
        }
        return out;
    }

    static int compare(const BigUint& a, const BigUint& b) {
        if (a.limbs.size() != b.limbs.size()) {
            return a.limbs.size() < b.limbs.size() ? -1 : 1;
        }
        for (std::size_t i = a.limbs.size(); i > 0; --i) {
            if (a.limbs[i - 1] != b.limbs[i - 1]) {
                return a.limbs[i - 1] < b.limbs[i - 1] ? -1 : 1;
            }
        }
        return 0;
    }

    void shiftLeft1AndAddBit(bool bit) {
        std::uint64_t carry = bit ? 1ULL : 0ULL;
        for (auto& limb : limbs) {
            const std::uint64_t nextCarry = (static_cast<std::uint64_t>(limb) >> 31) & 1ULL;
            limb = static_cast<std::uint32_t>((static_cast<std::uint64_t>(limb) << 1) | carry);
            carry = nextCarry;
        }
        if (carry) limbs.push_back(static_cast<std::uint32_t>(carry));
    }

    void subInPlace(const BigUint& rhs) {
        std::int64_t borrow = 0;
        for (std::size_t i = 0; i < limbs.size(); ++i) {
            const std::int64_t a = static_cast<std::int64_t>(limbs[i]);
            const std::int64_t b = (i < rhs.limbs.size()) ? static_cast<std::int64_t>(rhs.limbs[i]) : 0;
            std::int64_t diff = a - b - borrow;
            if (diff < 0) {
                diff += (1LL << 32);
                borrow = 1;
            } else {
                borrow = 0;
            }
            limbs[i] = static_cast<std::uint32_t>(diff);
        }
        trim();
    }

    static BigUint mul(const BigUint& a, const BigUint& b) {
        if (a.isZero() || b.isZero()) return {};
        BigUint res;
        res.limbs.assign(a.limbs.size() + b.limbs.size(), 0U);
        for (std::size_t i = 0; i < a.limbs.size(); ++i) {
            std::uint64_t carry = 0;
            for (std::size_t j = 0; j < b.limbs.size(); ++j) {
                const std::uint64_t prod = static_cast<std::uint64_t>(a.limbs[i]) * b.limbs[j]
                                         + static_cast<std::uint64_t>(res.limbs[i + j])
                                         + carry;
                res.limbs[i + j] = static_cast<std::uint32_t>(prod & 0xFFFFFFFFULL);
                carry = prod >> 32;
            }
            res.limbs[i + b.limbs.size()] = static_cast<std::uint32_t>(carry);
        }
        res.trim();
        return res;
    }

    static BigUint mod(const BigUint& a, const BigUint& m) {
        if (m.isZero() || compare(a, m) < 0) return a;
        BigUint rem;
        const std::size_t bits = a.bitLength();
        for (std::size_t i = bits; i > 0; --i) {
            rem.shiftLeft1AndAddBit(a.getBit(i - 1));
            if (compare(rem, m) >= 0) {
                rem.subInPlace(m);
            }
        }
        return rem;
    }

    static BigUint powMod(const BigUint& base, const BigUint& exp, const BigUint& modVal) {
        if (modVal.isZero()) return {};
        BigUint result;
        result.limbs.push_back(1U);
        BigUint cur = mod(base, modVal);
        const std::size_t expBits = exp.bitLength();
        for (std::size_t i = 0; i < expBits; ++i) {
            if (exp.getBit(i)) {
                result = mod(mul(result, cur), modVal);
            }
            cur = mod(mul(cur, cur), modVal);
        }
        return result;
    }
};

// =============================================================================
// ASN.1 DER 解析器與 X.509 憑證結構提取
// =============================================================================
struct DerSpan {
    const std::uint8_t* ptr = nullptr;
    std::size_t len = 0;
};

struct DerElement {
    std::uint8_t tag = 0;
    DerSpan full{};    // 包含 tag + length + value
    DerSpan content{}; // 僅 value
};

bool readDerElement(DerSpan& cursor, DerElement& out) {
    if (cursor.len < 2U) return false;
    const std::uint8_t* start = cursor.ptr;
    out.tag = cursor.ptr[0];
    std::size_t pos = 1U;
    std::size_t contentLen = 0;

    const std::uint8_t firstLen = cursor.ptr[pos++];
    if ((firstLen & 0x80U) == 0U) {
        contentLen = firstLen;
    } else {
        const std::size_t numLenBytes = firstLen & 0x7FU;
        if (numLenBytes == 0U || numLenBytes > 4U || pos + numLenBytes > cursor.len) {
            return false;
        }
        for (std::size_t i = 0; i < numLenBytes; ++i) {
            contentLen = (contentLen << 8) | cursor.ptr[pos++];
        }
    }
    if (pos + contentLen > cursor.len) return false;

    out.content = { cursor.ptr + pos, contentLen };
    out.full = { start, pos + contentLen };
    cursor.ptr += (pos + contentLen);
    cursor.len -= (pos + contentLen);
    return true;
}

std::string decodeOid(DerSpan content) {
    if (content.len == 0U) return {};
    std::ostringstream oss;
    const std::uint8_t first = content.ptr[0];
    const std::uint32_t arc0 = std::min<std::uint32_t>(first / 40U, 2U);
    const std::uint32_t arc1 = first - arc0 * 40U;
    oss << arc0 << '.' << arc1;

    std::uint64_t val = 0;
    for (std::size_t i = 1U; i < content.len; ++i) {
        val = (val << 7) | (content.ptr[i] & 0x7FU);
        if ((content.ptr[i] & 0x80U) == 0U) {
            oss << '.' << val;
            val = 0;
        }
    }
    return oss.str();
}

std::string oidToDnAttrName(const std::string& oid) {
    if (oid == "2.5.4.3")  return "CN";
    if (oid == "2.5.4.6")  return "C";
    if (oid == "2.5.4.7")  return "L";
    if (oid == "2.5.4.8")  return "ST";
    if (oid == "2.5.4.9")  return "STREET";
    if (oid == "2.5.4.10") return "O";
    if (oid == "2.5.4.11") return "OU";
    if (oid == "2.5.4.5")  return "SERIALNUMBER";
    if (oid == "0.9.2342.19200300.100.1.25") return "DC";
    if (oid == "0.9.2342.19200300.100.1.1")  return "UID";
    if (oid == "1.2.840.113549.1.9.1")       return "EMAILADDRESS";
    return oid;
}

std::string escapeRfc2253Value(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const char ch = raw[i];
        const bool special = (ch == ',' || ch == '+' || ch == '"' || ch == '\\' ||
                              ch == '<' || ch == '>' || ch == ';');
        const bool edgeSpace = (ch == ' ' && (i == 0 || i + 1 == raw.size()));
        const bool leadingHash = (ch == '#' && i == 0);
        if (special || edgeSpace || leadingHash) {
            out.push_back('\\');
        }
        out.push_back(ch);
    }
    return out;
}

std::string decodeAsn1String(const DerElement& elem) {
    if (elem.tag == 0x1EU && (elem.content.len % 2U == 0U)) {
        // BMPString (UTF-16BE) -> UTF-8
        std::string out;
        for (std::size_t i = 0; i + 1U < elem.content.len; i += 2U) {
            const std::uint16_t cp = (static_cast<std::uint16_t>(elem.content.ptr[i]) << 8) | elem.content.ptr[i + 1U];
            if (cp < 0x80U) {
                out.push_back(static_cast<char>(cp));
            } else if (cp < 0x800U) {
                out.push_back(static_cast<char>(0xC0U | (cp >> 6)));
                out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
            } else {
                out.push_back(static_cast<char>(0xE0U | (cp >> 12)));
                out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
                out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
            }
        }
        return out;
    }
    return std::string(reinterpret_cast<const char*>(elem.content.ptr), elem.content.len);
}

// 依照 X500Principal.RFC2253 規則（反向輸出 RDN Sequence）
std::string parseX500NameRfc2253(DerSpan nameContent) {
    std::vector<std::string> rdns;
    while (nameContent.len > 0) {
        DerElement rdnSet;
        if (!readDerElement(nameContent, rdnSet) || rdnSet.tag != 0x31U) break;
        DerSpan setCur = rdnSet.content;
        std::string rdnStr;
        while (setCur.len > 0) {
            DerElement avaSeq;
            if (!readDerElement(setCur, avaSeq) || avaSeq.tag != 0x30U) break;
            DerSpan avaCur = avaSeq.content;
            DerElement oidEl, valEl;
            if (!readDerElement(avaCur, oidEl) || oidEl.tag != 0x06U) continue;
            if (!readDerElement(avaCur, valEl)) continue;
            if (!rdnStr.empty()) rdnStr.push_back('+');
            rdnStr += oidToDnAttrName(decodeOid(oidEl.content));
            rdnStr.push_back('=');
            rdnStr += escapeRfc2253Value(decodeAsn1String(valEl));
        }
        if (!rdnStr.empty()) rdns.push_back(std::move(rdnStr));
    }

    std::string out;
    for (std::size_t i = rdns.size(); i > 0; --i) {
        if (!out.empty()) out.push_back(',');
        out += rdns[i - 1U];
    }
    return out;
}

std::string parseAsn1TimeUtc(const DerElement& elem) {
    std::string s(reinterpret_cast<const char*>(elem.content.ptr), elem.content.len);
    if (elem.tag == 0x17U && s.size() >= 13U) {
        // UTCTime: YYMMDDHHMMSSZ
        const int yy = std::stoi(s.substr(0, 2));
        const int yyyy = (yy >= 50) ? (1900 + yy) : (2000 + yy);
        return std::to_string(yyyy) + "-" + s.substr(2, 2) + "-" + s.substr(4, 2) + " "
             + s.substr(6, 2) + ":" + s.substr(8, 2) + ":" + s.substr(10, 2) + " UTC";
    }
    if (elem.tag == 0x18U && s.size() >= 15U) {
        // GeneralizedTime: YYYYMMDDHHMMSSZ
        return s.substr(0, 4) + "-" + s.substr(4, 2) + "-" + s.substr(6, 2) + " "
             + s.substr(8, 2) + ":" + s.substr(10, 2) + ":" + s.substr(12, 2) + " UTC";
    }
    return s;
}

std::string sigAlgOidToJavaName(const std::string& oid) {
    if (oid == "1.2.840.113549.1.1.5")  return "SHA1withRSA";
    if (oid == "1.2.840.113549.1.1.11") return "SHA256withRSA";
    if (oid == "1.2.840.113549.1.1.12") return "SHA384withRSA";
    if (oid == "1.2.840.113549.1.1.13") return "SHA512withRSA";
    if (oid == "1.2.840.113549.1.1.10") return "RSASSA-PSS";
    if (oid == "1.2.840.10045.4.3.2")   return "SHA256withECDSA";
    if (oid == "1.2.840.10045.4.3.3")   return "SHA384withECDSA";
    if (oid == "1.2.840.10045.4.3.4")   return "SHA512withECDSA";
    if (oid == "1.3.101.112")           return "Ed25519";
    return oid;
}

std::string formatSerialUpperHex(DerSpan content) {
    const std::uint8_t* p = content.ptr;
    std::size_t n = content.len;
    while (n > 1U && *p == 0U) {
        ++p;
        --n;
    }
    std::string hex = toUpperHex(p, n, false);
    // 移除最高位元組的前導 '0'（與 Java BigInteger.toString(16) 對齊）
    std::size_t firstNonZero = hex.find_first_not_of('0');
    if (firstNonZero == std::string::npos) return "0";
    return hex.substr(firstNonZero);
}

struct ParsedX509Key {
    bool isRsa = false;
    BigUint rsaModulus;
    BigUint rsaExponent;
    DerSpan spkiFull{};
};

bool parseX509Certificate(const std::vector<std::uint8_t>& certDer,
                          ApkCertificateInfo& outInfo,
                          ParsedX509Key& outKey) {
    DerSpan rootCur{ certDer.data(), certDer.size() };
    DerElement certSeq;
    if (!readDerElement(rootCur, certSeq) || certSeq.tag != 0x30U) return false;

    DerSpan certCur = certSeq.content;
    DerElement tbsSeq, sigAlgSeq, sigValBits;
    if (!readDerElement(certCur, tbsSeq) || tbsSeq.tag != 0x30U) return false;
    if (!readDerElement(certCur, sigAlgSeq) || sigAlgSeq.tag != 0x30U) return false;
    if (!readDerElement(certCur, sigValBits)) return false;

    DerSpan tbsCur = tbsSeq.content;
    DerElement nextEl;
    if (!readDerElement(tbsCur, nextEl)) return false;

    int version = 1;
    DerElement serialEl;
    if (nextEl.tag == 0xA0U) {
        DerSpan verCur = nextEl.content;
        DerElement verInt;
        if (readDerElement(verCur, verInt) && verInt.tag == 0x02U && verInt.content.len == 1U) {
            version = static_cast<int>(verInt.content.ptr[0]) + 1;
        }
        if (!readDerElement(tbsCur, serialEl) || serialEl.tag != 0x02U) return false;
    } else {
        if (nextEl.tag != 0x02U) return false;
        serialEl = nextEl;
    }

    DerElement tbsSigAlgSeq, issuerSeq, validitySeq, subjectSeq, spkiSeq;
    if (!readDerElement(tbsCur, tbsSigAlgSeq) || tbsSigAlgSeq.tag != 0x30U) return false;
    if (!readDerElement(tbsCur, issuerSeq)    || issuerSeq.tag != 0x30U)    return false;
    if (!readDerElement(tbsCur, validitySeq)  || validitySeq.tag != 0x30U)  return false;
    if (!readDerElement(tbsCur, subjectSeq)   || subjectSeq.tag != 0x30U)   return false;
    if (!readDerElement(tbsCur, spkiSeq)      || spkiSeq.tag != 0x30U)      return false;

    // Signature Algorithm OID
    std::string sigAlgName = "Unknown";
    {
        DerSpan saCur = sigAlgSeq.content;
        DerElement saOid;
        if (readDerElement(saCur, saOid) && saOid.tag == 0x06U) {
            sigAlgName = sigAlgOidToJavaName(decodeOid(saOid.content));
        }
    }

    // Validity (notBefore, notAfter)
    std::string notBefore, notAfter;
    {
        DerSpan vCur = validitySeq.content;
        DerElement nbEl, naEl;
        if (readDerElement(vCur, nbEl)) notBefore = parseAsn1TimeUtc(nbEl);
        if (readDerElement(vCur, naEl)) notAfter  = parseAsn1TimeUtc(naEl);
    }

    // SubjectPublicKeyInfo
    outKey.spkiFull = spkiSeq.full;
    std::string keyAlgName = "Unknown";
    std::size_t keyBits = 0;
    {
        DerSpan spkiCur = spkiSeq.content;
        DerElement algIdSeq, pubKeyBits;
        if (readDerElement(spkiCur, algIdSeq) && algIdSeq.tag == 0x30U &&
            readDerElement(spkiCur, pubKeyBits) && pubKeyBits.tag == 0x03U && pubKeyBits.content.len > 1U) {
            DerSpan algCur = algIdSeq.content;
            DerElement algOidEl, algParamEl;
            std::string algOid;
            if (readDerElement(algCur, algOidEl) && algOidEl.tag == 0x06U) {
                algOid = decodeOid(algOidEl.content);
            }
            if (algOid == "1.2.840.113549.1.1.1") {
                keyAlgName = "RSA";
                DerSpan rsaCur{ pubKeyBits.content.ptr + 1U, pubKeyBits.content.len - 1U };
                DerElement rsaSeq;
                if (readDerElement(rsaCur, rsaSeq) && rsaSeq.tag == 0x30U) {
                    DerSpan rkCur = rsaSeq.content;
                    DerElement modEl, expEl;
                    if (readDerElement(rkCur, modEl) && modEl.tag == 0x02U &&
                        readDerElement(rkCur, expEl) && expEl.tag == 0x02U) {
                        outKey.isRsa = true;
                        outKey.rsaModulus = BigUint::fromBigEndian(modEl.content.ptr, modEl.content.len);
                        outKey.rsaExponent = BigUint::fromBigEndian(expEl.content.ptr, expEl.content.len);
                        keyBits = outKey.rsaModulus.bitLength();
                    }
                }
            } else if (algOid == "1.2.840.10045.2.1") {
                keyAlgName = "EC";
                if (readDerElement(algCur, algParamEl) && algParamEl.tag == 0x06U) {
                    const std::string curveOid = decodeOid(algParamEl.content);
                    if (curveOid == "1.2.840.10045.3.1.7") keyBits = 256;
                    else if (curveOid == "1.3.132.0.34")   keyBits = 384;
                    else if (curveOid == "1.3.132.0.35")   keyBits = 521;
                }
            } else if (algOid == "1.2.840.10040.4.1") {
                keyAlgName = "DSA";
            } else if (algOid == "1.3.101.112") {
                keyAlgName = "Ed25519";
                keyBits = 256;
            } else if (!algOid.empty()) {
                keyAlgName = algOid;
            }
        }
    }

    const auto sha256 = Sha256::hash(certDer.data(), certDer.size());

    outInfo.subjectDn = parseX500NameRfc2253(subjectSeq.content);
    outInfo.issuerDn  = parseX500NameRfc2253(issuerSeq.content);
    outInfo.fingerprintSha256 = toUpperHex(sha256.data(), sha256.size(), true);
    if (keyBits > 0) {
        outInfo.publicKeyAndAlgorithm = keyAlgName + " (" + std::to_string(keyBits) + "-bit) / " + sigAlgName;
    } else {
        outInfo.publicKeyAndAlgorithm = keyAlgName + " / " + sigAlgName;
    }
    outInfo.validity = notBefore + " ~ " + notAfter;
    outInfo.versionAndSerial = "v" + std::to_string(version) + " / " + formatSerialUpperHex(serialEl.content);
    outInfo.rawBytesHex = "(" + std::to_string(certDer.size()) + " bytes) "
                        + toUpperHex(certDer.data(), certDer.size(), false);
    return true;
}

// =============================================================================
// RSA PKCS#1 v1.5 驗簽（支援 SHA-256 與 SHA-512）
// =============================================================================
bool verifyRsaPkcs1V15(const ParsedX509Key& key,
                       std::uint32_t sigAlgId,
                       const std::vector<std::uint8_t>& signedData,
                       const std::vector<std::uint8_t>& signatureBytes) {
    if (!key.isRsa || key.rsaModulus.isZero() || key.rsaExponent.isZero()) return false;
    const std::size_t k = (key.rsaModulus.bitLength() + 7U) / 8U;
    if (signatureBytes.size() != k || k < 64U) return false;

    const BigUint sigInt = BigUint::fromBigEndian(signatureBytes.data(), signatureBytes.size());
    if (BigUint::compare(sigInt, key.rsaModulus) >= 0) return false;

    const BigUint emInt = BigUint::powMod(sigInt, key.rsaExponent, key.rsaModulus);
    const std::vector<std::uint8_t> em = emInt.toBigEndianFixed(k);

    std::vector<std::uint8_t> digestInfo;
    if (sigAlgId == kSigAlgRsaPkcs1V15Sha256) {
        static constexpr std::array<std::uint8_t, 19> kPrefix = {
            0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01,
            0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20
        };
        const auto h = Sha256::hash(signedData.data(), signedData.size());
        digestInfo.insert(digestInfo.end(), kPrefix.begin(), kPrefix.end());
        digestInfo.insert(digestInfo.end(), h.begin(), h.end());
    } else if (sigAlgId == kSigAlgRsaPkcs1V15Sha512) {
        static constexpr std::array<std::uint8_t, 19> kPrefix = {
            0x30, 0x51, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01,
            0x65, 0x03, 0x04, 0x02, 0x03, 0x05, 0x00, 0x04, 0x40
        };
        const auto h = Sha512::hash(signedData.data(), signedData.size());
        digestInfo.insert(digestInfo.end(), kPrefix.begin(), kPrefix.end());
        digestInfo.insert(digestInfo.end(), h.begin(), h.end());
    } else {
        return false;
    }

    if (k < digestInfo.size() + 11U) return false;
    if (em[0] != 0x00U || em[1] != 0x01U) return false;
    const std::size_t psLen = k - digestInfo.size() - 3U;
    if (psLen < 8U) return false;
    for (std::size_t i = 0; i < psLen; ++i) {
        if (em[2U + i] != 0xFFU) return false;
    }
    if (em[2U + psLen] != 0x00U) return false;
    return std::memcmp(em.data() + 3U + psLen, digestInfo.data(), digestInfo.size()) == 0;
}

// =============================================================================
// APK Signature Scheme v2/v3 二進位區塊解析與 1 MiB 分塊雜湊驗證
// =============================================================================
bool readLenPrefixed(const std::uint8_t*& cur, std::size_t& rem, std::vector<std::uint8_t>& out) {
    if (rem < 4U) return false;
    const std::uint32_t len = readU32LE(cur);
    cur += 4U;
    rem -= 4U;
    if (len > rem) return false;
    out.assign(cur, cur + len);
    cur += len;
    rem -= len;
    return true;
}

struct ParsedApkSigner {
    std::vector<std::uint8_t> signedData;
    std::vector<std::uint8_t> certDer;
    std::vector<std::uint8_t> spkiDer;
    std::vector<std::uint8_t> proofOfRotation;
    std::vector<std::pair<std::uint32_t, std::vector<std::uint8_t>>> digests;
    std::vector<std::pair<std::uint32_t, std::vector<std::uint8_t>>> signatures;
};

std::string formatCapabilitiesMask(std::uint32_t mask) {
    char hexBuf[16];
    std::snprintf(hexBuf, sizeof(hexBuf), "0x%02X", mask);
    std::string flags;
    auto addFlag = [&](std::uint32_t bit, const char* name) {
        if ((mask & bit) != 0U) {
            if (!flags.empty()) flags.push_back('|');
            flags += name;
        }
    };
    addFlag(0x01U, "INSTALLED_DATA");
    addFlag(0x02U, "SHARED_USER_ID");
    addFlag(0x04U, "PERMISSION");
    addFlag(0x08U, "ROLLBACK");
    addFlag(0x10U, "AUTH");
    if (flags.empty()) flags = "NONE";
    return std::string(hexBuf) + " (" + flags + ")";
}

bool parseAndVerifyProofOfRotation(const std::vector<std::uint8_t>& porBytes,
                                   const std::vector<std::uint8_t>& activeCertDer,
                                   std::string& outChain,
                                   std::string& outCaps) {
    if (porBytes.size() < 4U) return false;
    const std::uint8_t* cur = porBytes.data();
    std::size_t rem = porBytes.size();
    const std::uint32_t version = readU32LE(cur);
    cur += 4U;
    rem -= 4U;
    if (version != 1U) return false;

    std::string chain;
    std::string caps;
    ParsedX509Key prevKey;
    std::uint32_t prevNextSigAlg = 0U;
    std::vector<std::uint8_t> lastCertDer;
    std::size_t nodeIdx = 0U;

    while (rem > 0U) {
        std::vector<std::uint8_t> nodeBytes;
        if (!readLenPrefixed(cur, rem, nodeBytes)) return false;

        const std::uint8_t* np = nodeBytes.data();
        std::size_t nr = nodeBytes.size();
        std::vector<std::uint8_t> nodeSignedData;
        if (!readLenPrefixed(np, nr, nodeSignedData) || nr < 8U) return false;
        const std::uint32_t flags = readU32LE(np);
        const std::uint32_t nextSigAlg = readU32LE(np + 4U);
        np += 8U;
        nr -= 8U;
        std::vector<std::uint8_t> nodeSig;
        if (!readLenPrefixed(np, nr, nodeSig)) return false;

        // signedData = [len][certDer][uint32_le parentSigAlg]
        const std::uint8_t* sp = nodeSignedData.data();
        std::size_t sr = nodeSignedData.size();
        std::vector<std::uint8_t> certDer;
        if (!readLenPrefixed(sp, sr, certDer) || sr < 4U) return false;
        const std::uint32_t parentSigAlg = readU32LE(sp);

        ApkCertificateInfo nodeCertInfo;
        ParsedX509Key nodeKey;
        if (!parseX509Certificate(certDer, nodeCertInfo, nodeKey)) return false;

        if (nodeIdx > 0U) {
            if (parentSigAlg != prevNextSigAlg) return false;
            if ((parentSigAlg == kSigAlgRsaPkcs1V15Sha256 || parentSigAlg == kSigAlgRsaPkcs1V15Sha512)) {
                if (!verifyRsaPkcs1V15(prevKey, parentSigAlg, nodeSignedData, nodeSig)) {
                    return false;
                }
            }
        }

        if (nodeIdx > 0U) {
            chain += " -> ";
            caps  += " -> ";
        }
        const std::string tag = "[#" + std::to_string(nodeIdx + 1U) + "] ";
        chain += tag + nodeCertInfo.subjectDn + " (" + nodeCertInfo.fingerprintSha256 + ")";
        caps  += tag + formatCapabilitiesMask(flags);

        prevKey = std::move(nodeKey);
        prevNextSigAlg = nextSigAlg;
        lastCertDer = std::move(certDer);
        ++nodeIdx;
    }

    if (nodeIdx < 2U || lastCertDer != activeCertDer) return false;
    outChain = std::move(chain);
    outCaps  = std::move(caps);
    return true;
}

bool parseSchemeBlock(const std::vector<std::uint8_t>& blockValue, bool isV3, ParsedApkSigner& outSigner) {
    const std::uint8_t* cur = blockValue.data();
    std::size_t rem = blockValue.size();

    std::vector<std::uint8_t> signersSeq;
    if (!readLenPrefixed(cur, rem, signersSeq) || signersSeq.empty()) return false;

    const std::uint8_t* sCur = signersSeq.data();
    std::size_t sRem = signersSeq.size();
    std::vector<std::uint8_t> signerBytes;
    if (!readLenPrefixed(sCur, sRem, signerBytes)) return false;

    const std::uint8_t* p = signerBytes.data();
    std::size_t r = signerBytes.size();
    if (!readLenPrefixed(p, r, outSigner.signedData)) return false;
    if (isV3) {
        if (r < 8U) return false; // minSdk + maxSdk
        p += 8U;
        r -= 8U;
    }
    std::vector<std::uint8_t> sigsSeq;
    if (!readLenPrefixed(p, r, sigsSeq)) return false;
    if (!readLenPrefixed(p, r, outSigner.spkiDer)) return false;

    // 解析 signatures
    {
        const std::uint8_t* sp = sigsSeq.data();
        std::size_t sr = sigsSeq.size();
        while (sr > 0) {
            std::vector<std::uint8_t> entry;
            if (!readLenPrefixed(sp, sr, entry) || entry.size() < 8U) return false;
            const std::uint8_t* ep = entry.data();
            std::size_t er = entry.size();
            const std::uint32_t algId = readU32LE(ep);
            ep += 4U; er -= 4U;
            std::vector<std::uint8_t> sigVal;
            if (!readLenPrefixed(ep, er, sigVal)) return false;
            outSigner.signatures.emplace_back(algId, std::move(sigVal));
        }
    }

    // 解析 signedData -> digests & certificates
    {
        const std::uint8_t* sd = outSigner.signedData.data();
        std::size_t sdr = outSigner.signedData.size();
        std::vector<std::uint8_t> digestsSeq, certsSeq;
        if (!readLenPrefixed(sd, sdr, digestsSeq)) return false;
        if (!readLenPrefixed(sd, sdr, certsSeq)) return false;

        const std::uint8_t* dp = digestsSeq.data();
        std::size_t dr = digestsSeq.size();
        while (dr > 0) {
            std::vector<std::uint8_t> entry;
            if (!readLenPrefixed(dp, dr, entry) || entry.size() < 8U) return false;
            const std::uint8_t* ep = entry.data();
            std::size_t er = entry.size();
            const std::uint32_t algId = readU32LE(ep);
            ep += 4U; er -= 4U;
            std::vector<std::uint8_t> digVal;
            if (!readLenPrefixed(ep, er, digVal)) return false;
            outSigner.digests.emplace_back(algId, std::move(digVal));
        }

        const std::uint8_t* cp = certsSeq.data();
        std::size_t cr = certsSeq.size();
        if (!readLenPrefixed(cp, cr, outSigner.certDer) || outSigner.certDer.empty()) {
            return false;
        }

        // 若為 v3，繼續解析 minSdk(4B) + maxSdk(4B) + additionalAttributes（擷取 0x3ba06f8c 血統證書）
        if (isV3 && sdr >= 8U) {
            sd += 8U;
            sdr -= 8U;
            std::vector<std::uint8_t> attrsSeq;
            if (readLenPrefixed(sd, sdr, attrsSeq)) {
                const std::uint8_t* ap = attrsSeq.data();
                std::size_t ar = attrsSeq.size();
                while (ar > 0U) {
                    std::vector<std::uint8_t> attrEntry;
                    if (!readLenPrefixed(ap, ar, attrEntry) || attrEntry.size() < 4U) break;
                    const std::uint32_t attrId = readU32LE(attrEntry.data());
                    if (attrId == kProofOfRotationAttrId) {
                        outSigner.proofOfRotation.assign(attrEntry.begin() + 4, attrEntry.end());
                    }
                }
            }
        }
    }

    return true;
}

bool computeApkChunkedDigest(std::ifstream& file,
                             std::uint64_t signingBlockOffset,
                             std::uint64_t cdOffset,
                             std::uint64_t eocdOffset,
                             std::uint64_t fileSize,
                             bool useSha512,
                             std::vector<std::uint8_t>& outRootDigest) {
    if (signingBlockOffset > cdOffset || cdOffset > eocdOffset || eocdOffset + 22ULL > fileSize) {
        return false;
    }

    // 準備修正後的 EoCD（將 cd_offset 還原為 signingBlockOffset）
    const std::size_t eocdSize = static_cast<std::size_t>(fileSize - eocdOffset);
    std::vector<std::uint8_t> patchedEocd(eocdSize);
    file.seekg(static_cast<std::streamoff>(eocdOffset), std::ios::beg);
    file.read(reinterpret_cast<char*>(patchedEocd.data()), static_cast<std::streamsize>(eocdSize));
    if (!file) return false;
    writeU32LE(patchedEocd.data() + 16U, static_cast<std::uint32_t>(signingBlockOffset));

    std::vector<std::uint8_t> topLevel;
    topLevel.reserve(5U + 64U * 64U);
    topLevel.push_back(0x5aU);
    topLevel.resize(5U, 0U);

    std::uint32_t totalChunks = 0;
    std::vector<std::uint8_t> ioBuf(kChunkSizeBytes);

    auto hashFileRange = [&](std::uint64_t start, std::uint64_t length) -> bool {
        file.seekg(static_cast<std::streamoff>(start), std::ios::beg);
        std::uint64_t remaining = length;
        while (remaining > 0) {
            const std::size_t chunkLen = static_cast<std::size_t>(std::min<std::uint64_t>(kChunkSizeBytes, remaining));
            file.read(reinterpret_cast<char*>(ioBuf.data()), static_cast<std::streamsize>(chunkLen));
            if (!file) return false;

            std::array<std::uint8_t, 5> hdr{};
            hdr[0] = 0xa5U;
            writeU32LE(hdr.data() + 1U, static_cast<std::uint32_t>(chunkLen));

            if (useSha512) {
                Sha512 h;
                h.update(hdr.data(), hdr.size());
                h.update(ioBuf.data(), chunkLen);
                const auto d = h.finalize();
                topLevel.insert(topLevel.end(), d.begin(), d.end());
            } else {
                Sha256 h;
                h.update(hdr.data(), hdr.size());
                h.update(ioBuf.data(), chunkLen);
                const auto d = h.finalize();
                topLevel.insert(topLevel.end(), d.begin(), d.end());
            }
            remaining -= chunkLen;
            ++totalChunks;
        }
        return true;
    };

    // Section 1: [0, signingBlockOffset)
    if (!hashFileRange(0ULL, signingBlockOffset)) return false;
    // Section 2: [cdOffset, eocdOffset)
    if (!hashFileRange(cdOffset, eocdOffset - cdOffset)) return false;
    // Section 3: patched EoCD
    {
        std::size_t offset = 0;
        while (offset < patchedEocd.size()) {
            const std::size_t chunkLen = std::min<std::size_t>(kChunkSizeBytes, patchedEocd.size() - offset);
            std::array<std::uint8_t, 5> hdr{};
            hdr[0] = 0xa5U;
            writeU32LE(hdr.data() + 1U, static_cast<std::uint32_t>(chunkLen));
            if (useSha512) {
                Sha512 h;
                h.update(hdr.data(), hdr.size());
                h.update(patchedEocd.data() + offset, chunkLen);
                const auto d = h.finalize();
                topLevel.insert(topLevel.end(), d.begin(), d.end());
            } else {
                Sha256 h;
                h.update(hdr.data(), hdr.size());
                h.update(patchedEocd.data() + offset, chunkLen);
                const auto d = h.finalize();
                topLevel.insert(topLevel.end(), d.begin(), d.end());
            }
            offset += chunkLen;
            ++totalChunks;
        }
    }

    writeU32LE(topLevel.data() + 1U, totalChunks);
    if (useSha512) {
        const auto root = Sha512::hash(topLevel.data(), topLevel.size());
        outRootDigest.assign(root.begin(), root.end());
    } else {
        const auto root = Sha256::hash(topLevel.data(), topLevel.size());
        outRootDigest.assign(root.begin(), root.end());
    }
    return true;
}

bool isSha512SigAlg(std::uint32_t algId) {
    return algId == kSigAlgRsaPkcs1V15Sha512 ||
           algId == kSigAlgRsaPssSha512 ||
           algId == kSigAlgEcdsaSha512;
}

bool isSha256SigAlg(std::uint32_t algId) {
    return algId == kSigAlgRsaPkcs1V15Sha256 ||
           algId == kSigAlgRsaPssSha256 ||
           algId == kSigAlgEcdsaSha256;
}

std::string findSelfApkPathFromProcMaps() {
#if defined(__linux__) || defined(__ANDROID__)
    std::ifstream maps("/proc/self/maps");
    if (!maps.is_open()) return {};

    std::string fallbackApk;
    std::string line;
    while (std::getline(maps, line)) {
        const std::size_t pathPos = line.find('/');
        if (pathPos == std::string::npos) continue;
        std::string path = line.substr(pathPos);
        if (path.size() < 4U || path.compare(path.size() - 4U, 4U, ".apk") != 0) continue;
        // 排除系統 framework APK，優先找 /data/app/ 下的 base.apk
        if (path.find("/data/app/") != std::string::npos) {
            if (path.ends_with("/base.apk")) {
                return path;
            }
            if (fallbackApk.empty()) {
                fallbackApk = path;
            }
        }
    }
    return fallbackApk;
#else
    return {};
#endif
}

#ifdef __ANDROID__
ApkCertificateInfo parseJavaReport(const std::string& report) {
    ApkCertificateInfo info;
    if (report.empty()) return info;
    std::istringstream iss(report);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string val = line.substr(eq + 1);
        if (key == "available")           info.available = (val == "1");
        else if (key == "subject")        info.subjectDn = val;
        else if (key == "issuer")         info.issuerDn = val;
        else if (key == "fingerprint")    info.fingerprintSha256 = val;
        else if (key == "key_alg")        info.publicKeyAndAlgorithm = val;
        else if (key == "validity")       info.validity = val;
        else if (key == "version_serial") info.versionAndSerial = val;
        else if (key == "raw_bytes")      info.rawBytesHex = val;
        else if (key == "lineage_chain")  info.lineageChain = val;
        else if (key == "error")          info.errorMessage = val;
    }
    return info;
}
#endif

} // namespace

ApkCertificateInfo ApkSignatureInspector::inspectSelfApkNative() {
    const std::string apkPath = findSelfApkPathFromProcMaps();
    if (apkPath.empty()) {
        ApkCertificateInfo info;
        info.errorMessage = "未在 /proc/self/maps 找到已安裝的 APK";
        return info;
    }
    return inspectApkFile(apkPath);
}

ApkCertificateInfo ApkSignatureInspector::inspectApkFile(const std::string& apkPath) {
    ApkCertificateInfo info;
    info.sourcePath = apkPath;

    std::ifstream file(apkPath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        info.errorMessage = "無法開啟 APK 檔案";
        return info;
    }
    const std::streamoff endPos = file.tellg();
    if (endPos < 22) {
        info.errorMessage = "APK 檔案過小";
        return info;
    }
    const std::uint64_t fileSize = static_cast<std::uint64_t>(endPos);

    // 1. 搜尋 ZIP EoCD（檔案尾端最多 65557 bytes）
    const std::size_t searchLen = static_cast<std::size_t>(std::min<std::uint64_t>(fileSize, 65557ULL));
    std::vector<std::uint8_t> tail(searchLen);
    file.seekg(static_cast<std::streamoff>(fileSize - searchLen), std::ios::beg);
    file.read(reinterpret_cast<char*>(tail.data()), static_cast<std::streamsize>(searchLen));
    if (!file) {
        info.errorMessage = "讀取 APK 尾端失敗";
        return info;
    }

    std::uint64_t eocdOffset = 0;
    std::uint64_t cdOffset = 0;
    bool foundEocd = false;
    for (std::size_t i = searchLen - 22U; ; --i) {
        if (tail[i] == 0x50U && tail[i + 1] == 0x4bU && tail[i + 2] == 0x05U && tail[i + 3] == 0x06U) {
            const std::uint16_t commentLen = readU16LE(tail.data() + i + 20U);
            if (i + 22U + commentLen == searchLen) {
                eocdOffset = (fileSize - searchLen) + i;
                cdOffset = readU32LE(tail.data() + i + 16U);
                foundEocd = true;
                break;
            }
        }
        if (i == 0U) break;
    }
    if (!foundEocd || cdOffset < 32ULL || cdOffset > eocdOffset) {
        info.errorMessage = "找不到合法的 ZIP EoCD / Central Directory";
        return info;
    }

    // 2. 檢查 Central Directory 前方的 APK Signing Block 尾端（8B size + 16B magic）
    std::array<std::uint8_t, 24> sigFooter{};
    file.seekg(static_cast<std::streamoff>(cdOffset - 24ULL), std::ios::beg);
    file.read(reinterpret_cast<char*>(sigFooter.data()), 24);
    if (!file || std::memcmp(sigFooter.data() + 8U, "APK Sig Block 42", 16U) != 0) {
        info.errorMessage = "找不到 APK Signing Block（未簽署或僅含 v1）";
        return info;
    }

    const std::uint64_t blockSizeFooter = readU64LE(sigFooter.data());
    if (blockSizeFooter < 24ULL || blockSizeFooter + 8ULL > cdOffset) {
        info.errorMessage = "APK Signing Block 長度異常";
        return info;
    }

    const std::uint64_t signingBlockOffset = cdOffset - (blockSizeFooter + 8ULL);
    std::vector<std::uint8_t> signingBlock(static_cast<std::size_t>(blockSizeFooter + 8ULL));
    file.seekg(static_cast<std::streamoff>(signingBlockOffset), std::ios::beg);
    file.read(reinterpret_cast<char*>(signingBlock.data()), static_cast<std::streamsize>(signingBlock.size()));
    if (!file) {
        info.errorMessage = "讀取 APK Signing Block 失敗";
        return info;
    }

    const std::uint64_t blockSizeHeader = readU64LE(signingBlock.data());
    if (blockSizeHeader != blockSizeFooter) {
        info.errorMessage = "APK Signing Block 頭尾長度不一致";
        return info;
    }

    // 3. 掃描 APK Signing Block ID-Value Pairs（優先 v3 / v3.1，其次 v2）
    std::vector<std::uint8_t> v31Block, v3Block, v2Block;
    std::size_t pos = 8U;
    const std::size_t pairsEnd = signingBlock.size() - 24U;
    while (pos + 12U <= pairsEnd) {
        const std::uint64_t pairLen = readU64LE(signingBlock.data() + pos);
        pos += 8U;
        if (pairLen < 4ULL || pos + pairLen > pairsEnd) break;
        const std::uint32_t id = readU32LE(signingBlock.data() + pos);
        const std::size_t valLen = static_cast<std::size_t>(pairLen - 4ULL);
        const std::uint8_t* valPtr = signingBlock.data() + pos + 4U;

        if (id == kApkSigSchemeV31BlockId)     v31Block.assign(valPtr, valPtr + valLen);
        else if (id == kApkSigSchemeV3BlockId) v3Block.assign(valPtr, valPtr + valLen);
        else if (id == kApkSigSchemeV2BlockId) v2Block.assign(valPtr, valPtr + valLen);

        pos += static_cast<std::size_t>(pairLen);
    }

    ParsedApkSigner signer;
    bool parsedScheme = false;
    if (!v31Block.empty() && parseSchemeBlock(v31Block, true, signer)) {
        info.signatureScheme = "APK Signature Scheme v3.1";
        parsedScheme = true;
    } else if (!v3Block.empty() && parseSchemeBlock(v3Block, true, signer)) {
        info.signatureScheme = "APK Signature Scheme v3";
        parsedScheme = true;
    } else if (!v2Block.empty() && parseSchemeBlock(v2Block, false, signer)) {
        info.signatureScheme = "APK Signature Scheme v2";
        parsedScheme = true;
    }

    if (!parsedScheme) {
        info.errorMessage = "無法解析 APK Signature Scheme v2/v3 區塊";
        return info;
    }

    // 4. 解析 X.509 DER 憑證（抽出 7 大欄位與公鑰）
    ParsedX509Key x509Key;
    if (!parseX509Certificate(signer.certDer, info, x509Key)) {
        info.errorMessage = "解析 X.509 憑證失敗";
        return info;
    }
    info.available = true;

    // 5. 完整完整性驗證：
    //    (a) 確認憑證內 SubjectPublicKeyInfo 與 signer.spkiDer 一致
    const bool spkiMatches =
        (x509Key.spkiFull.len == signer.spkiDer.size()) &&
        (std::memcmp(x509Key.spkiFull.ptr, signer.spkiDer.data(), signer.spkiDer.size()) == 0);
    if (!spkiMatches) {
        info.errorMessage = "憑證公鑰與 Signer SPKI 不一致";
        return info;
    }

    //    (b) 驗證 signedData 的密碼學簽章（RSA PKCS#1 v1.5 SHA-256 / SHA-512）
    bool sigVerified = false;
    std::uint32_t verifiedAlgId = 0;
    for (const auto& [algId, sigBytes] : signer.signatures) {
        if ((algId == kSigAlgRsaPkcs1V15Sha256 || algId == kSigAlgRsaPkcs1V15Sha512) &&
            verifyRsaPkcs1V15(x509Key, algId, signer.signedData, sigBytes)) {
            sigVerified = true;
            verifiedAlgId = algId;
            break;
        }
    }
    if (!sigVerified) {
        info.errorMessage = "signedData 密碼學簽章驗證未通過";
        return info;
    }

    //    (c) 以 1 MiB 分塊重算整個 APK 內容摘要，與 signedData 內的 digests 比對
    bool digestMatched = false;
    std::vector<std::uint8_t> cachedSha256, cachedSha512;
    for (const auto& [algId, expectedDigest] : signer.digests) {
        if (algId != verifiedAlgId) continue;
        if (isSha256SigAlg(algId)) {
            if (cachedSha256.empty() &&
                !computeApkChunkedDigest(file, signingBlockOffset, cdOffset, eocdOffset, fileSize, false, cachedSha256)) {
                break;
            }
            if (cachedSha256 == expectedDigest) {
                digestMatched = true;
                break;
            }
        } else if (isSha512SigAlg(algId)) {
            if (cachedSha512.empty() &&
                !computeApkChunkedDigest(file, signingBlockOffset, cdOffset, eocdOffset, fileSize, true, cachedSha512)) {
                break;
            }
            if (cachedSha512 == expectedDigest) {
                digestMatched = true;
                break;
            }
        }
    }

    //    (d) 若存在血統證書 (0x3ba06f8c)，解析並驗證整條父子節點簽章鏈
    bool lineageOk = true;
    if (!signer.proofOfRotation.empty()) {
        lineageOk = parseAndVerifyProofOfRotation(
            signer.proofOfRotation, signer.certDer,
            info.lineageChain, info.lineageCapabilities);
    }

    if (digestMatched && lineageOk) {
        info.integrityVerified = true;
    } else if (!lineageOk) {
        info.errorMessage = "血統證書 (0x3ba06f8c) 驗證失敗";
    } else {
        info.errorMessage = "APK 1 MiB 分塊雜湊不符（檔案可能已遭竄改）";
    }
    return info;
}

ApkCertificateInfo ApkSignatureInspector::inspectSelfApkJava() {
#ifdef __ANDROID__
    const std::string report = AndroidBridge::instance().inspectAppSignatureInfo();
    return parseJavaReport(report);
#else
    ApkCertificateInfo info;
    info.errorMessage = "非 Android 平台";
    return info;
#endif
}
