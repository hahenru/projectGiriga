#include "GirigaraInmonShadowMichelle.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <miniz/miniz.h>

#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/param_build.h>
#include <openssl/pkcs12.h>
#include <openssl/x509.h>

namespace {

    struct BnDeleter { void operator()(BIGNUM* bn) const noexcept { if (bn) BN_free(bn); } };
    struct BnCtxDeleter { void operator()(BN_CTX* ctx) const noexcept { if (ctx) BN_CTX_free(ctx); } };
    struct ParamBldDeleter { void operator()(OSSL_PARAM_BLD* bld) const noexcept { if (bld) OSSL_PARAM_BLD_free(bld); } };
    struct ParamDeleter { void operator()(OSSL_PARAM* params) const noexcept { if (params) OSSL_PARAM_free(params); } };
    struct EvpCtxDeleter { void operator()(EVP_PKEY_CTX* ctx) const noexcept { if (ctx) EVP_PKEY_CTX_free(ctx); } };
    struct EvpPkeyDeleter { void operator()(EVP_PKEY* pkey) const noexcept { if (pkey) EVP_PKEY_free(pkey); } };
    struct X509Deleter { void operator()(X509* cert) const noexcept { if (cert) X509_free(cert); } };
    struct X509NameDeleter { void operator()(X509_NAME* name) const noexcept { if (name) X509_NAME_free(name); } };
    struct Pkcs12Deleter { void operator()(PKCS12* p12) const noexcept { if (p12) PKCS12_free(p12); } };
    struct FileCloser { void operator()(std::FILE* fp) const noexcept { if (fp) std::fclose(fp); } };
    struct OpenSslFreeDeleter { void operator()(void* ptr) const noexcept { if (ptr != nullptr) { OPENSSL_free(ptr); } } };
    struct MzFreeDeleter { void operator()(void* ptr) const noexcept { if (ptr != nullptr) { mz_free(ptr); } } };

    using BnPtr = std::unique_ptr<BIGNUM, BnDeleter>;
    using BnCtxPtr = std::unique_ptr<BN_CTX, BnCtxDeleter>;
    using ParamBldPtr = std::unique_ptr<OSSL_PARAM_BLD, ParamBldDeleter>;
    using ParamPtr = std::unique_ptr<OSSL_PARAM, ParamDeleter>;
    using EvpCtxPtr = std::unique_ptr<EVP_PKEY_CTX, EvpCtxDeleter>;
    using EvpPkeyPtr = std::unique_ptr<EVP_PKEY, EvpPkeyDeleter>;
    using X509Ptr = std::unique_ptr<X509, X509Deleter>;
    using X509NamePtr = std::unique_ptr<X509_NAME, X509NameDeleter>;
    using Pkcs12Ptr = std::unique_ptr<PKCS12, Pkcs12Deleter>;
    using FilePtr = std::unique_ptr<std::FILE, FileCloser>;

    constexpr std::uint32_t kSigAlgRsaPkcs1V15Sha256 = 0x0103U;
    constexpr std::uint32_t kLineageMagic = 0x3eff39d1U;
    constexpr std::uint32_t kLineageVersion = 1U;
    constexpr std::uint32_t kApkSigSchemeV3BlockId = 0xf05368c0U;
    constexpr std::uint32_t kProofOfRotationAttrId = 0x3ba06f8cU;
    constexpr std::uint32_t kVerityPaddingBlockId = 0x42726577U;
    constexpr std::size_t kChunkSizeBytes = 1024U * 1024U; // 1 MiB
    constexpr std::size_t kSoAlignmentBytes = 16384U;      // 16 KiB (相容 4 KiB 與 Android 15/16 16 KiB 分頁)
    constexpr std::size_t kDefaultUncompressedAlign = 4U;

    struct KeyCertPair {
        EvpPkeyPtr pkey;
        X509Ptr cert;
    };

    void printOpenSslErrors(const std::string& context) {
        std::cerr << "[OpenSSL Error] " << context << "\n";
        ERR_print_errors_fp(stderr);
    }

    void appendUint16LE(std::vector<std::uint8_t>& buf, std::uint16_t val) {
        buf.push_back(static_cast<std::uint8_t>(val & 0xFFU));
        buf.push_back(static_cast<std::uint8_t>((val >> 8) & 0xFFU));
    }

    void appendUint32LE(std::vector<std::uint8_t>& buf, std::uint32_t val) {
        buf.push_back(static_cast<std::uint8_t>(val & 0xFFU));
        buf.push_back(static_cast<std::uint8_t>((val >> 8) & 0xFFU));
        buf.push_back(static_cast<std::uint8_t>((val >> 16) & 0xFFU));
        buf.push_back(static_cast<std::uint8_t>((val >> 24) & 0xFFU));
    }

    void appendUint64LE(std::vector<std::uint8_t>& buf, std::uint64_t val) {
        for (int i = 0; i < 8; ++i) {
            buf.push_back(static_cast<std::uint8_t>((val >> (i * 8)) & 0xFFULL));
        }
    }

    void writeUint32LEAt(std::vector<std::uint8_t>& buf, std::size_t offset, std::uint32_t val) {
        buf[offset + 0] = static_cast<std::uint8_t>(val & 0xFFU);
        buf[offset + 1] = static_cast<std::uint8_t>((val >> 8) & 0xFFU);
        buf[offset + 2] = static_cast<std::uint8_t>((val >> 16) & 0xFFU);
        buf[offset + 3] = static_cast<std::uint8_t>((val >> 24) & 0xFFU);
    }

    std::uint16_t readUint16LE(const std::uint8_t* ptr) {
        return static_cast<std::uint16_t>(ptr[0]) |
               (static_cast<std::uint16_t>(ptr[1]) << 8);
    }

    std::uint32_t readUint32LE(const std::uint8_t* ptr) {
        return static_cast<std::uint32_t>(ptr[0]) |
               (static_cast<std::uint32_t>(ptr[1]) << 8) |
               (static_cast<std::uint32_t>(ptr[2]) << 16) |
               (static_cast<std::uint32_t>(ptr[3]) << 24);
    }

    void appendLengthPrefixedBytes(std::vector<std::uint8_t>& dst, const std::uint8_t* data, std::size_t len) {
        appendUint32LE(dst, static_cast<std::uint32_t>(len));
        dst.insert(dst.end(), data, data + len);
    }

    void appendLengthPrefixedVec(std::vector<std::uint8_t>& dst, const std::vector<std::uint8_t>& src) {
        appendLengthPrefixedBytes(dst, src.data(), src.size());
    }

    bool endsWithCaseInsensitive(const std::string& str, const std::string& suffix) {
        if (str.size() < suffix.size()) return false;
        const std::size_t offset = str.size() - suffix.size();
        for (std::size_t i = 0; i < suffix.size(); ++i) {
            char a = str[offset + i];
            char b = suffix[i];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
            if (a != b) return false;
        }
        return true;
    }

    bool readWholeFile(const std::string& path, std::vector<std::uint8_t>& outBytes) {
        std::ifstream ifs(path, std::ios::binary | std::ios::ate);
        if (!ifs) {
            std::cerr << "[Error] Cannot open file for reading: " << path << "\n";
            return false;
        }
        const std::streamsize sz = ifs.tellg();
        if (sz < 0) return false;
        outBytes.resize(static_cast<std::size_t>(sz));
        ifs.seekg(0, std::ios::beg);
        if (sz > 0 && !ifs.read(reinterpret_cast<char*>(outBytes.data()), sz)) {
            std::cerr << "[Error] Failed reading file: " << path << "\n";
            return false;
        }
        return true;
    }

    bool writeWholeFile(const std::string& path, const std::vector<std::uint8_t>& bytes) {
        const std::filesystem::path outPath(path);
        if (outPath.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(outPath.parent_path(), ec);
        }
        FilePtr fp(std::fopen(path.c_str(), "wb"));
        if (!fp) {
            std::cerr << "[Error] Cannot open file for writing: " << path << "\n";
            return false;
        }
        if (!bytes.empty() && std::fwrite(bytes.data(), 1, bytes.size(), fp.get()) != bytes.size()) {
            std::cerr << "[Error] Failed writing complete file: " << path << "\n";
            return false;
        }
        return true;
    }

    bool signRsaPkcs1Sha256(EVP_PKEY* pkey, const std::vector<std::uint8_t>& data, std::vector<std::uint8_t>& outSig) {
        std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> mdCtx(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
        if (!mdCtx || EVP_DigestSignInit(mdCtx.get(), nullptr, EVP_sha256(), nullptr, pkey) <= 0) {
            printOpenSslErrors("EVP_DigestSignInit");
            return false;
        }
        std::size_t sigLen = 0;
        if (EVP_DigestSign(mdCtx.get(), nullptr, &sigLen, data.data(), data.size()) <= 0) {
            printOpenSslErrors("EVP_DigestSign(size)");
            return false;
        }
        outSig.resize(sigLen);
        if (EVP_DigestSign(mdCtx.get(), outSig.data(), &sigLen, data.data(), data.size()) <= 0) {
            printOpenSslErrors("EVP_DigestSign(data)");
            return false;
        }
        outSig.resize(sigLen);
        return true;
    }

    bool encodeX509Der(X509* cert, std::vector<std::uint8_t>& outDer) {
        unsigned char* raw = nullptr;
        const int len = i2d_X509(cert, &raw);
        if (len <= 0 || raw == nullptr) {
            printOpenSslErrors("i2d_X509");
            return false;
        }
        std::unique_ptr<unsigned char, OpenSslFreeDeleter> guard(raw);
        outDer.assign(raw, raw + len);
        return true;
    }

    bool encodeSpkiDer(EVP_PKEY* pkey, std::vector<std::uint8_t>& outSpki) {
        unsigned char* raw = nullptr;
        const int len = i2d_PUBKEY(pkey, &raw);
        if (len <= 0 || raw == nullptr) {
            printOpenSslErrors("i2d_PUBKEY");
            return false;
        }
        std::unique_ptr<unsigned char, OpenSslFreeDeleter> guard(raw);
        outSpki.assign(raw, raw + len);
        return true;
    }

    struct ZipEntryInput {
        std::string name;
        std::vector<std::uint8_t> rawData;
        bool forceStore = false;
        std::size_t alignment = 1U;
    };

    // 使用 miniz 讀取現有 APK（與選填的 staging 目錄）並重新封裝為 4B / 16KiB 對齊的確定性 ZIP
    bool packAndAlignApkBytes(
        const std::string& baseApkPath,
        const std::string& stageDirPath,
        std::vector<std::uint8_t>& outZipBytes) {

        std::map<std::string, ZipEntryInput> entries;

        // 1. 若有基礎 APK，以 miniz 讀取其中所有檔案（自動排除舊 META-INF 簽章檔）
        if (!baseApkPath.empty()) {
            mz_zip_archive reader{};
            if (!mz_zip_reader_init_file(&reader, baseApkPath.c_str(), 0)) {
                std::cerr << "[Error] miniz failed to open base APK: " << baseApkPath << "\n";
                return false;
            }
            const mz_uint numFiles = mz_zip_reader_get_num_files(&reader);
            for (mz_uint i = 0; i < numFiles; ++i) {
                mz_zip_archive_file_stat st{};
                if (!mz_zip_reader_file_stat(&reader, i, &st)) {
                    mz_zip_reader_end(&reader);
                    std::cerr << "[Error] miniz failed to stat entry " << i << "\n";
                    return false;
                }
                if (mz_zip_reader_is_file_a_directory(&reader, i)) {
                    continue;
                }
                std::string name(st.m_filename);
                std::replace(name.begin(), name.end(), '\\', '/');
                // 略過舊的 JAR v1 簽章檔
                if (name.rfind("META-INF/", 0) == 0 &&
                    (endsWithCaseInsensitive(name, ".SF") ||
                     endsWithCaseInsensitive(name, ".RSA") ||
                     endsWithCaseInsensitive(name, ".DSA") ||
                     endsWithCaseInsensitive(name, ".EC") ||
                     name == "META-INF/MANIFEST.MF")) {
                    continue;
                }

                std::size_t uncompSize = 0;
                void* rawPtr = mz_zip_reader_extract_to_heap(&reader, i, &uncompSize, 0);
                if (rawPtr == nullptr && st.m_uncomp_size > 0) {
                    mz_zip_reader_end(&reader);
                    std::cerr << "[Error] miniz failed to extract entry: " << name << "\n";
                    return false;
                }
                std::unique_ptr<void, MzFreeDeleter> guard(rawPtr);

                ZipEntryInput item;
                item.name = name;
                if (rawPtr != nullptr && uncompSize > 0) {
                    const auto* bytes = static_cast<const std::uint8_t*>(rawPtr);
                    item.rawData.assign(bytes, bytes + uncompSize);
                }
                // 保留原本不壓縮檔的 STORE 屬性（例如 resources.arsc 與 *.so）
                if (endsWithCaseInsensitive(name, ".so")) {
                    item.forceStore = true;
                    item.alignment = kSoAlignmentBytes;
                } else if (endsWithCaseInsensitive(name, ".arsc") || st.m_method == 0) {
                    item.forceStore = true;
                    item.alignment = kDefaultUncompressedAlign;
                }
                entries[name] = std::move(item);
            }
            mz_zip_reader_end(&reader);
        }

        // 2. 若提供 staging 目錄（如含 lib/arm64-v8a/*.so, classes.dex, assets/*），合併進 APK
        if (!stageDirPath.empty()) {
            const std::filesystem::path stageRoot(stageDirPath);
            if (!std::filesystem::exists(stageRoot) || !std::filesystem::is_directory(stageRoot)) {
                std::cerr << "[Error] Stage directory not found: " << stageDirPath << "\n";
                return false;
            }
            for (const auto& dirEntry : std::filesystem::recursive_directory_iterator(stageRoot)) {
                if (!dirEntry.is_regular_file()) continue;
                std::filesystem::path relPath = std::filesystem::relative(dirEntry.path(), stageRoot);
                std::string zipName = relPath.generic_string();

                ZipEntryInput item;
                item.name = zipName;
                if (!readWholeFile(dirEntry.path().string(), item.rawData)) {
                    return false;
                }
                if (endsWithCaseInsensitive(zipName, ".so")) {
                    item.forceStore = true;
                    item.alignment = kSoAlignmentBytes;
                } else if (endsWithCaseInsensitive(zipName, ".arsc")) {
                    item.forceStore = true;
                    item.alignment = kDefaultUncompressedAlign;
                }
                entries[zipName] = std::move(item);
            }
        }

        if (entries.empty()) {
            std::cerr << "[Error] No entries to pack into APK.\n";
            return false;
        }

        // 3. 寫出確定性且已對齊的 ZIP（固定時間戳 1980-01-01 00:00:00）
        struct CentralDirRecord {
            std::string name;
            std::uint16_t method = 0;
            std::uint32_t crc32 = 0;
            std::uint32_t compSize = 0;
            std::uint32_t uncompSize = 0;
            std::uint32_t localHeaderOffset = 0;
        };

        outZipBytes.clear();
        std::vector<CentralDirRecord> cdRecords;
        cdRecords.reserve(entries.size());

        constexpr std::uint16_t kFixedDosTime = 0x0000U;
        constexpr std::uint16_t kFixedDosDate = 0x0021U; // 1980-01-01

        for (const auto& [name, item] : entries) {
            const std::uint32_t crc = static_cast<std::uint32_t>(
                mz_crc32(MZ_CRC32_INIT, item.rawData.data(), item.rawData.size()));

            std::uint16_t method = 0; // STORE
            std::vector<std::uint8_t> payload;
            std::size_t align = item.alignment;

            if (!item.forceStore && !item.rawData.empty()) {
                std::size_t compLen = 0;
                // Raw DEFLATE（無 zlib header），使用標準壓縮等級
                void* compPtr = tdefl_compress_mem_to_heap(
                    item.rawData.data(), item.rawData.size(), &compLen, TDEFL_DEFAULT_MAX_PROBES);
                if (compPtr != nullptr) {
                    std::unique_ptr<void, MzFreeDeleter> guard(compPtr);
                    if (compLen < item.rawData.size()) {
                        method = 8; // DEFLATE
                        const auto* bytes = static_cast<const std::uint8_t*>(compPtr);
                        payload.assign(bytes, bytes + compLen);
                        align = 1U;
                    }
                }
            }

            if (method == 0) {
                payload = item.rawData;
                if (align < kDefaultUncompressedAlign) {
                    align = kDefaultUncompressedAlign;
                }
            }

            const std::size_t localHeaderOffset = outZipBytes.size();
            const std::size_t dataOffsetWithoutPad = localHeaderOffset + 30U + name.size();
            const std::size_t padLen = (align > 1U)
                ? ((align - (dataOffsetWithoutPad % align)) % align)
                : 0U;

            // Local File Header (30 bytes + name + extra padding)
            appendUint32LE(outZipBytes, 0x04034b50U);
            appendUint16LE(outZipBytes, 20U); // version needed: 2.0
            appendUint16LE(outZipBytes, 0U);  // general purpose bit flag
            appendUint16LE(outZipBytes, method);
            appendUint16LE(outZipBytes, kFixedDosTime);
            appendUint16LE(outZipBytes, kFixedDosDate);
            appendUint32LE(outZipBytes, crc);
            appendUint32LE(outZipBytes, static_cast<std::uint32_t>(payload.size()));
            appendUint32LE(outZipBytes, static_cast<std::uint32_t>(item.rawData.size()));
            appendUint16LE(outZipBytes, static_cast<std::uint16_t>(name.size()));
            appendUint16LE(outZipBytes, static_cast<std::uint16_t>(padLen));
            outZipBytes.insert(outZipBytes.end(), name.begin(), name.end());
            outZipBytes.insert(outZipBytes.end(), padLen, 0x00U);
            outZipBytes.insert(outZipBytes.end(), payload.begin(), payload.end());

            CentralDirRecord rec;
            rec.name = name;
            rec.method = method;
            rec.crc32 = crc;
            rec.compSize = static_cast<std::uint32_t>(payload.size());
            rec.uncompSize = static_cast<std::uint32_t>(item.rawData.size());
            rec.localHeaderOffset = static_cast<std::uint32_t>(localHeaderOffset);
            cdRecords.push_back(std::move(rec));
        }

        const std::size_t cdOffset = outZipBytes.size();
        for (const auto& rec : cdRecords) {
            appendUint32LE(outZipBytes, 0x02014b50U);
            appendUint16LE(outZipBytes, 20U); // version made by
            appendUint16LE(outZipBytes, 20U); // version needed
            appendUint16LE(outZipBytes, 0U);  // flags
            appendUint16LE(outZipBytes, rec.method);
            appendUint16LE(outZipBytes, kFixedDosTime);
            appendUint16LE(outZipBytes, kFixedDosDate);
            appendUint32LE(outZipBytes, rec.crc32);
            appendUint32LE(outZipBytes, rec.compSize);
            appendUint32LE(outZipBytes, rec.uncompSize);
            appendUint16LE(outZipBytes, static_cast<std::uint16_t>(rec.name.size()));
            appendUint16LE(outZipBytes, 0U); // extra len
            appendUint16LE(outZipBytes, 0U); // comment len
            appendUint16LE(outZipBytes, 0U); // disk number start
            appendUint16LE(outZipBytes, 0U); // internal file attrs
            appendUint32LE(outZipBytes, 0U); // external file attrs
            appendUint32LE(outZipBytes, rec.localHeaderOffset);
            outZipBytes.insert(outZipBytes.end(), rec.name.begin(), rec.name.end());
        }
        const std::size_t cdSize = outZipBytes.size() - cdOffset;

        // End of Central Directory (22 bytes)
        appendUint32LE(outZipBytes, 0x06054b50U);
        appendUint16LE(outZipBytes, 0U); // disk number
        appendUint16LE(outZipBytes, 0U); // disk with CD
        appendUint16LE(outZipBytes, static_cast<std::uint16_t>(cdRecords.size()));
        appendUint16LE(outZipBytes, static_cast<std::uint16_t>(cdRecords.size()));
        appendUint32LE(outZipBytes, static_cast<std::uint32_t>(cdSize));
        appendUint32LE(outZipBytes, static_cast<std::uint32_t>(cdOffset));
        appendUint16LE(outZipBytes, 0U); // comment length

        return true;
    }

    // 定位 ZIP EoCD 與 Central Directory Offset
    bool findZipSections(const std::vector<std::uint8_t>& zipBytes, std::size_t& outCdOffset, std::size_t& outEocdOffset) {
        if (zipBytes.size() < 22U) return false;
        const std::size_t maxComment = std::min<std::size_t>(65535U, zipBytes.size() - 22U);
        for (std::size_t commentLen = 0; commentLen <= maxComment; ++commentLen) {
            const std::size_t pos = zipBytes.size() - 22U - commentLen;
            if (readUint32LE(zipBytes.data() + pos) == 0x06054b50U) {
                const std::uint16_t actualCommentLen = readUint16LE(zipBytes.data() + pos + 20U);
                if (actualCommentLen == commentLen) {
                    outEocdOffset = pos;
                    outCdOffset = static_cast<std::size_t>(readUint32LE(zipBytes.data() + pos + 16U));
                    return outCdOffset <= outEocdOffset;
                }
            }
        }
        return false;
    }

    // APK Signature Scheme v3 專用的 1 MiB Chunked SHA-256 雜湊
    bool computeChunkedSha256(
        const std::vector<std::uint8_t>& zipBytes,
        std::size_t cdOffset,
        std::size_t eocdOffset,
        std::array<std::uint8_t, 32>& outRootDigest) {

        struct Slice {
            const std::uint8_t* ptr;
            std::size_t len;
        };
        const std::array<Slice, 3> sections = {{
            { zipBytes.data(), cdOffset },
            { zipBytes.data() + cdOffset, eocdOffset - cdOffset },
            { zipBytes.data() + eocdOffset, zipBytes.size() - eocdOffset }
        }};

        std::vector<std::uint8_t> topLevelInput;
        topLevelInput.reserve(5U + 32U * 64U);
        topLevelInput.push_back(0x5aU);
        appendUint32LE(topLevelInput, 0U); // totalChunkCount placeholder

        std::uint32_t totalChunks = 0;
        std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> mdCtx(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
        if (!mdCtx) {
            printOpenSslErrors("EVP_MD_CTX_new");
            return false;
        }

        for (const auto& sec : sections) {
            std::size_t offset = 0;
            while (offset < sec.len) {
                const std::size_t chunkLen = std::min<std::size_t>(kChunkSizeBytes, sec.len - offset);
                std::array<std::uint8_t, 5> header{};
                header[0] = 0xa5U;
                header[1] = static_cast<std::uint8_t>(chunkLen & 0xFFU);
                header[2] = static_cast<std::uint8_t>((chunkLen >> 8) & 0xFFU);
                header[3] = static_cast<std::uint8_t>((chunkLen >> 16) & 0xFFU);
                header[4] = static_cast<std::uint8_t>((chunkLen >> 24) & 0xFFU);

                std::array<std::uint8_t, 32> chunkDigest{};
                unsigned int digestLen = 0;
                if (EVP_DigestInit_ex(mdCtx.get(), EVP_sha256(), nullptr) != 1 ||
                    EVP_DigestUpdate(mdCtx.get(), header.data(), header.size()) != 1 ||
                    EVP_DigestUpdate(mdCtx.get(), sec.ptr + offset, chunkLen) != 1 ||
                    EVP_DigestFinal_ex(mdCtx.get(), chunkDigest.data(), &digestLen) != 1 ||
                    digestLen != 32U) {
                    printOpenSslErrors("Chunked SHA-256");
                    return false;
                }

                topLevelInput.insert(topLevelInput.end(), chunkDigest.begin(), chunkDigest.end());
                offset += chunkLen;
                ++totalChunks;
            }
        }

        writeUint32LEAt(topLevelInput, 1U, totalChunks);

        unsigned int rootLen = 0;
        if (EVP_Digest(topLevelInput.data(), topLevelInput.size(), outRootDigest.data(), &rootLen, EVP_sha256(), nullptr) != 1 ||
            rootLen != 32U) {
            printOpenSslErrors("Top-level SHA-256");
            return false;
        }
        return true;
    }

    class MichelleShadow_InmonGenerator_MeanwhileGirigara {
    public:
        MichelleShadow_InmonGenerator_MeanwhileGirigara() = default;

        bool generateKeystoreCore(
            const std::string& keystorePath,
            const std::string& password,
            const std::string& seed,
            const std::string& keyAlias,
            int pbkdf2Iterations,
            std::int64_t serialNumber,
            const std::string& notBeforeUtc,
            std::time_t notBeforeEpoch,
            int validDays,
            const std::string& countryCode,
            const std::string& organization,
            const std::string& commonName,
            const std::string& saltPrefix) const {

            (void)notBeforeUtc; // 統一改以 notBeforeEpoch 經 ASN1_TIME_adj 符合 RFC 5280 時間編碼

            if (seed.empty()) {
                std::cerr << "[Error] Seed must not be empty.\n";
                return false;
            }
            if (keystorePath.empty() || keyAlias.empty()) {
                std::cerr << "[Error] Keystore path and keyAlias must not be empty.\n";
                return false;
            }
            if (countryCode.size() != 2) {
                std::cerr << "[Error] countryCode must be strictly 2 ASCII letters (ISO 3166-1 alpha-2).\n";
                return false;
            }

            const std::string saltContext = saltPrefix + "::" + keyAlias + "::" + commonName;
            std::array<std::uint8_t, 64> masterMaterial{};
            if (PKCS5_PBKDF2_HMAC(seed.data(),
                                  static_cast<int>(seed.size()),
                                  reinterpret_cast<const unsigned char*>(saltContext.data()),
                                  static_cast<int>(saltContext.size()),
                                  pbkdf2Iterations,
                                  EVP_sha512(),
                                  static_cast<int>(masterMaterial.size()),
                                  masterMaterial.data()) != 1) {
                printOpenSslErrors("PKCS5_PBKDF2_HMAC");
                return false;
            }

            EvpPkeyPtr pkey = deriveDeterministicRsa2048(masterMaterial);
            if (!pkey) {
                return false;
            }

            X509Ptr cert = createSelfSignedCert(
                pkey.get(), serialNumber, notBeforeEpoch, validDays,
                countryCode, organization, commonName);
            if (!cert) {
                return false;
            }

            return writePkcs12File(keystorePath, password, keyAlias, pkey.get(), cert.get());
        }

        // 純內建 OpenSSL + miniz：自動 4B/16KiB 對齊並僅使用 APK Signature Scheme v3 簽章（不含 v2）
        bool signApkCore(
            const std::string& keystorePath,
            const std::string& password,
            const std::string& keyAlias,
            const std::string& unsignedApkPath,
            const std::string& signedApkPath,
            const std::string& lineagePath,
            int rotationMinSdkVersion) const {

            if (!std::filesystem::exists(keystorePath)) {
                std::cerr << "[Error] Keystore not found: " << keystorePath << "\n";
                return false;
            }
            if (!std::filesystem::exists(unsignedApkPath)) {
                std::cerr << "[Error] Input APK not found: " << unsignedApkPath << "\n";
                return false;
            }

            KeyCertPair kc = loadKeyAndCertFromPkcs12(keystorePath, password, keyAlias);
            if (!kc.pkey || !kc.cert) {
                return false;
            }

            // 1. 先透過 miniz 重新封裝並對齊（*.so 16KiB, *.arsc 4B，且清除舊簽章區塊）
            std::vector<std::uint8_t> alignedZip;
            if (!packAndAlignApkBytes(unsignedApkPath, "", alignedZip)) {
                return false;
            }

            std::size_t cdOffset = 0;
            std::size_t eocdOffset = 0;
            if (!findZipSections(alignedZip, cdOffset, eocdOffset)) {
                std::cerr << "[Error] Failed to locate ZIP Central Directory / EoCD.\n";
                return false;
            }

            // 2. 計算 APK Signature Scheme v3 的 1 MiB Chunked SHA-256 摘要
            std::array<std::uint8_t, 32> rootDigest{};
            if (!computeChunkedSha256(alignedZip, cdOffset, eocdOffset, rootDigest)) {
                return false;
            }

            // 3. 匯出 X.509 憑證 DER 與 SPKI 公鑰 DER
            std::vector<std::uint8_t> certDer;
            std::vector<std::uint8_t> spkiDer;
            if (!encodeX509Der(kc.cert.get(), certDer) || !encodeSpkiDer(kc.pkey.get(), spkiDer)) {
                return false;
            }

            // 4. 若提供血統書，讀取並驗證 MAGIC / VERSION，擷取 length-prefixed Proof-of-Rotation Struct
            std::vector<std::uint8_t> proofOfRotationPayload;
            if (!lineagePath.empty()) {
                std::vector<std::uint8_t> lineageBytes;
                if (!readWholeFile(lineagePath, lineageBytes)) {
                    return false;
                }
                if (lineageBytes.size() < 12U ||
                    readUint32LE(lineageBytes.data()) != kLineageMagic ||
                    readUint32LE(lineageBytes.data() + 4U) != kLineageVersion) {
                    std::cerr << "[Error] Invalid Android SigningCertificateLineage file: " << lineagePath << "\n";
                    return false;
                }
                const std::uint32_t porLen = readUint32LE(lineageBytes.data() + 8U);
                if (porLen < 4U || static_cast<std::size_t>(12U + porLen) > lineageBytes.size()) {
                    std::cerr << "[Error] Truncated Android SigningCertificateLineage payload: " << lineagePath << "\n";
                    return false;
                }
                proofOfRotationPayload.assign(
                    lineageBytes.begin() + 12,
                    lineageBytes.begin() + static_cast<std::ptrdiff_t>(12U + porLen));
            }

            // 5. 組裝 APK Signature Scheme v3 Signer（嚴格僅建構 v3，不建構 v2）
            const std::uint32_t minSdk = (rotationMinSdkVersion >= 28)
                ? static_cast<std::uint32_t>(rotationMinSdkVersion)
                : 28U;
            constexpr std::uint32_t kMaxSdk = static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());

            // 5a. signedData
            std::vector<std::uint8_t> digestEntry;
            appendUint32LE(digestEntry, kSigAlgRsaPkcs1V15Sha256);
            appendLengthPrefixedBytes(digestEntry, rootDigest.data(), rootDigest.size());

            std::vector<std::uint8_t> digestsSeq;
            appendLengthPrefixedVec(digestsSeq, digestEntry);

            std::vector<std::uint8_t> certsSeq;
            appendLengthPrefixedVec(certsSeq, certDer);

            std::vector<std::uint8_t> additionalAttrsSeq;
            if (!proofOfRotationPayload.empty()) {
                std::vector<std::uint8_t> porAttr;
                appendUint32LE(porAttr, kProofOfRotationAttrId);
                porAttr.insert(porAttr.end(), proofOfRotationPayload.begin(), proofOfRotationPayload.end());
                appendLengthPrefixedVec(additionalAttrsSeq, porAttr);
            }

            std::vector<std::uint8_t> signedData;
            appendLengthPrefixedVec(signedData, digestsSeq);
            appendLengthPrefixedVec(signedData, certsSeq);
            appendUint32LE(signedData, minSdk);
            appendUint32LE(signedData, kMaxSdk);
            appendLengthPrefixedVec(signedData, additionalAttrsSeq);

            // 5b. 對 signedData 簽章
            std::vector<std::uint8_t> signatureBytes;
            if (!signRsaPkcs1Sha256(kc.pkey.get(), signedData, signatureBytes)) {
                return false;
            }

            std::vector<std::uint8_t> sigEntry;
            appendUint32LE(sigEntry, kSigAlgRsaPkcs1V15Sha256);
            appendLengthPrefixedVec(sigEntry, signatureBytes);

            std::vector<std::uint8_t> sigsSeq;
            appendLengthPrefixedVec(sigsSeq, sigEntry);

            // 5c. 組合單一 v3 signer
            std::vector<std::uint8_t> v3Signer;
            appendLengthPrefixedVec(v3Signer, signedData);
            appendUint32LE(v3Signer, minSdk);
            appendUint32LE(v3Signer, kMaxSdk);
            appendLengthPrefixedVec(v3Signer, sigsSeq);
            appendLengthPrefixedVec(v3Signer, spkiDer);

            // 5d. 組合 v3 Block 值（signers sequence）
            std::vector<std::uint8_t> v3SignersSeq;
            appendLengthPrefixedVec(v3SignersSeq, v3Signer);

            std::vector<std::uint8_t> v3BlockValue;
            appendLengthPrefixedVec(v3BlockValue, v3SignersSeq);

            // 6. 封裝成 APK Signing Block（僅含 v3 pair + 4096-byte 對齊 padding pair）
            std::vector<std::uint8_t> pairs;
            appendUint64LE(pairs, static_cast<std::uint64_t>(4U + v3BlockValue.size()));
            appendUint32LE(pairs, kApkSigSchemeV3BlockId);
            pairs.insert(pairs.end(), v3BlockValue.begin(), v3BlockValue.end());

            // 計算 4096-byte Verity Padding（使整體 APK Signing Block 長度為 4096 倍數）
            constexpr std::size_t kSigningBlockAlign = 4096U;
            const std::size_t rawTotalSize = 8U + pairs.size() + 8U + 16U;
            const std::size_t rem = rawTotalSize % kSigningBlockAlign;
            if (rem != 0U) {
                std::size_t padTotal = kSigningBlockAlign - rem;
                if (padTotal < 12U) {
                    padTotal += kSigningBlockAlign;
                }
                const std::size_t padValueLen = padTotal - 12U; // 8 (pair_len) + 4 (pair_id)
                appendUint64LE(pairs, static_cast<std::uint64_t>(4U + padValueLen));
                appendUint32LE(pairs, kVerityPaddingBlockId);
                pairs.insert(pairs.end(), padValueLen, 0x00U);
            }

            const std::uint64_t sizeOfBlock = static_cast<std::uint64_t>(pairs.size() + 8U + 16U);
            std::vector<std::uint8_t> signingBlock;
            signingBlock.reserve(static_cast<std::size_t>(8U + sizeOfBlock));
            appendUint64LE(signingBlock, sizeOfBlock);
            signingBlock.insert(signingBlock.end(), pairs.begin(), pairs.end());
            appendUint64LE(signingBlock, sizeOfBlock);
            static constexpr char kApkSigMagic[16] = {
                'A','P','K',' ','S','i','g',' ','B','l','o','c','k',' ','4','2'
            };
            signingBlock.insert(signingBlock.end(), kApkSigMagic, kApkSigMagic + 16);

            // 7. 將 APK Signing Block 插入 ZIP Entries 與 Central Directory 之間，並更新 EoCD 的 CD Offset
            std::vector<std::uint8_t> finalApk;
            finalApk.reserve(alignedZip.size() + signingBlock.size());
            finalApk.insert(finalApk.end(), alignedZip.begin(), alignedZip.begin() + static_cast<std::ptrdiff_t>(cdOffset));
            finalApk.insert(finalApk.end(), signingBlock.begin(), signingBlock.end());
            finalApk.insert(finalApk.end(), alignedZip.begin() + static_cast<std::ptrdiff_t>(cdOffset), alignedZip.end());

            const std::size_t newCdOffset = cdOffset + signingBlock.size();
            const std::size_t newEocdOffset = eocdOffset + signingBlock.size();
            writeUint32LEAt(finalApk, newEocdOffset + 16U, static_cast<std::uint32_t>(newCdOffset));

            return writeWholeFile(signedApkPath, finalApk);
        }

        // 原生 OpenSSL 產生 100% 符合 AOSP SigningCertificateLineage v1 規範的二進位血統證書
        bool buildLineageCore(
            const std::string& outputLineagePath,
            const std::vector<std::string>& keystorePaths,
            const std::vector<std::string>& passwords,
            const std::vector<std::string>& keyAliases,
            const std::vector<std::uint32_t>& capabilitiesFlags) const {

            const std::size_t count = keystorePaths.size();
            if (count < 2 || passwords.size() != count || keyAliases.size() != count || capabilitiesFlags.size() != count) {
                std::cerr << "[Error] Lineage requires at least 2 keystores and matching vector sizes.\n";
                return false;
            }

            std::vector<KeyCertPair> keyCerts;
            keyCerts.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                KeyCertPair kc = loadKeyAndCertFromPkcs12(keystorePaths[i], passwords[i], keyAliases[i]);
                if (!kc.pkey || !kc.cert) {
                    return false;
                }
                keyCerts.push_back(std::move(kc));
            }

            // Android SigningCertificateLineage File Format (AOSP SigningCertificateLineage.java):
            // [uint32_le MAGIC = 0x3eff39d1][uint32_le FILE_VERSION = 1]
            // [uint32_le porStructLen][uint32_le POR_VERSION = 1][len-prefixed node_0][len-prefixed node_1]...
            std::vector<std::uint8_t> porStruct;
            appendUint32LE(porStruct, kLineageVersion);

            for (std::size_t i = 0; i < count; ++i) {
                std::vector<std::uint8_t> certDer;
                if (!encodeX509Der(keyCerts[i].cert.get(), certDer)) {
                    return false;
                }

                // parentSigAlg: 前一把金鑰簽署本節點所使用的演算法（創始節點為 0）
                const std::uint32_t parentSigAlg = (i == 0) ? 0U : kSigAlgRsaPkcs1V15Sha256;
                // nextSigAlg: 本節點用來簽署下一個節點的演算法（最後一個節點為 0）
                const std::uint32_t nextSigAlg = (i + 1 < count) ? kSigAlgRsaPkcs1V15Sha256 : 0U;

                // signedData = [uint32_le certDerLen][certDer][uint32_le parentSigAlg]
                std::vector<std::uint8_t> signedData;
                appendLengthPrefixedVec(signedData, certDer);
                appendUint32LE(signedData, parentSigAlg);

                // signature = 由前一把私鑰 (keyCerts[i - 1]) 對 signedData 簽章（創始節點為空）
                std::vector<std::uint8_t> sigBytes;
                if (i > 0) {
                    if (!signRsaPkcs1Sha256(keyCerts[i - 1].pkey.get(), signedData, sigBytes)) {
                        return false;
                    }
                }

                // node = [len][signedData] + [uint32_le flags] + [uint32_le nextSigAlg] + [len][signature]
                std::vector<std::uint8_t> nodeBytes;
                appendLengthPrefixedVec(nodeBytes, signedData);
                appendUint32LE(nodeBytes, capabilitiesFlags[i]);
                appendUint32LE(nodeBytes, nextSigAlg);
                appendLengthPrefixedVec(nodeBytes, sigBytes);

                appendLengthPrefixedVec(porStruct, nodeBytes);
            }

            std::vector<std::uint8_t> lineageBlob;
            appendUint32LE(lineageBlob, kLineageMagic);
            appendUint32LE(lineageBlob, kLineageVersion);
            appendLengthPrefixedVec(lineageBlob, porStruct);

            return writeWholeFile(outputLineagePath, lineageBlob);
        }

    private:
        KeyCertPair loadKeyAndCertFromPkcs12(const std::string& path, const std::string& password, const std::string& expectedAlias) const {
            KeyCertPair result;
            FilePtr fp(std::fopen(path.c_str(), "rb"));
            if (!fp) {
                std::cerr << "[Error] Cannot open PKCS12 file: " << path << "\n";
                return result;
            }

            Pkcs12Ptr p12(d2i_PKCS12_fp(fp.get(), nullptr));
            if (!p12) {
                printOpenSslErrors("d2i_PKCS12_fp");
                return result;
            }

            EVP_PKEY* rawPkey = nullptr;
            X509* rawCert = nullptr;
            STACK_OF(X509)* rawCa = nullptr;
            if (PKCS12_parse(p12.get(), password.c_str(), &rawPkey, &rawCert, &rawCa) != 1) {
                printOpenSslErrors("PKCS12_parse(" + path + ")");
                return result;
            }

            if (rawCa != nullptr) {
                sk_X509_pop_free(rawCa, X509_free);
            }

            if (rawCert != nullptr) {
                int aliasLen = 0;
                const unsigned char* aliasData = X509_alias_get0(rawCert, &aliasLen);
                if (aliasData != nullptr && aliasLen > 0) {
                    const std::string actualAlias(reinterpret_cast<const char*>(aliasData), static_cast<std::size_t>(aliasLen));
                    if (!expectedAlias.empty() && actualAlias != expectedAlias) {
                        std::cerr << "[Warning] Alias mismatch in " << path << ": expected '" << expectedAlias << "', got '" << actualAlias << "'\n";
                    }
                }
            }

            result.pkey.reset(rawPkey);
            result.cert.reset(rawCert);
            if (!result.pkey || !result.cert) {
                std::cerr << "[Error] PKCS12 file missing private key or certificate: " << path << "\n";
                result.pkey.reset();
                result.cert.reset();
            }
            return result;
        }

        BnPtr findDeterministicPrime1024(const std::array<std::uint8_t, 64>& masterMaterial,
                                         std::uint32_t domainTag,
                                         BN_CTX* bnCtx) const {
            std::array<std::uint8_t, 128> candidateBytes{};
            for (std::uint32_t block = 0; block < 2; ++block) {
                std::array<std::uint8_t, 64 + 8> input{};
                std::memcpy(input.data(), masterMaterial.data(), masterMaterial.size());
                // 明確採用 Little-Endian 編碼確保跨平台一致性
                input[64] = static_cast<std::uint8_t>(domainTag & 0xFFU);
                input[65] = static_cast<std::uint8_t>((domainTag >> 8) & 0xFFU);
                input[66] = static_cast<std::uint8_t>((domainTag >> 16) & 0xFFU);
                input[67] = static_cast<std::uint8_t>((domainTag >> 24) & 0xFFU);
                input[68] = static_cast<std::uint8_t>(block & 0xFFU);
                input[69] = static_cast<std::uint8_t>((block >> 8) & 0xFFU);
                input[70] = static_cast<std::uint8_t>((block >> 16) & 0xFFU);
                input[71] = static_cast<std::uint8_t>((block >> 24) & 0xFFU);

                unsigned int outLen = 0;
                if (EVP_Digest(input.data(), input.size(), candidateBytes.data() + (block * 64), &outLen, EVP_sha512(), nullptr) != 1) {
                    printOpenSslErrors("EVP_Digest(SHA-512)");
                    return nullptr;
                }
            }

            candidateBytes[0] |= 0xC0U;
            candidateBytes[127] |= 0x01U;

            BnPtr prime(BN_bin2bn(candidateBytes.data(), static_cast<int>(candidateBytes.size()), nullptr));
            BnPtr pMinus1(BN_new());
            if (!prime || !pMinus1) return nullptr;

            for (;;) {
                if (BN_check_prime(prime.get(), bnCtx, nullptr) == 1) {
                    // 確保 gcd(65537, prime - 1) == 1
                    if (BN_sub(pMinus1.get(), prime.get(), BN_value_one()) != 1) return nullptr;
                    if (BN_mod_word(pMinus1.get(), 65537UL) != 0UL) {
                        return prime;
                    }
                }
                if (BN_add_word(prime.get(), 2) != 1) return nullptr;
            }
        }

        EvpPkeyPtr deriveDeterministicRsa2048(const std::array<std::uint8_t, 64>& masterMaterial) const {
            BnCtxPtr bnCtx(BN_CTX_new());
            if (!bnCtx) return nullptr;

            BnPtr p = findDeterministicPrime1024(masterMaterial, 1U, bnCtx.get());
            BnPtr q = findDeterministicPrime1024(masterMaterial, 2U, bnCtx.get());
            if (!p || !q) return nullptr;

            if (BN_cmp(p.get(), q.get()) < 0) {
                BIGNUM* rawP = p.release();
                BIGNUM* rawQ = q.release();
                p.reset(rawQ);
                q.reset(rawP);
            }

            BnPtr n(BN_new()), e(BN_new()), d(BN_new());
            BnPtr p1(BN_new()), q1(BN_new()), phi(BN_new());
            BnPtr dp(BN_new()), dq(BN_new()), qinv(BN_new());
            if (!n || !e || !d || !p1 || !q1 || !phi || !dp || !dq || !qinv) return nullptr;

            BN_set_word(e.get(), 65537);
            BN_mul(n.get(), p.get(), q.get(), bnCtx.get());
            BN_sub(p1.get(), p.get(), BN_value_one());
            BN_sub(q1.get(), q.get(), BN_value_one());
            BN_mul(phi.get(), p1.get(), q1.get(), bnCtx.get());

            if (BN_mod_inverse(d.get(), e.get(), phi.get(), bnCtx.get()) == nullptr ||
                BN_mod(dp.get(), d.get(), p1.get(), bnCtx.get()) != 1 ||
                BN_mod(dq.get(), d.get(), q1.get(), bnCtx.get()) != 1 ||
                BN_mod_inverse(qinv.get(), q.get(), p.get(), bnCtx.get()) == nullptr) {
                printOpenSslErrors("RSA modular arithmetic");
                return nullptr;
            }

            ParamBldPtr bld(OSSL_PARAM_BLD_new());
            if (!bld) return nullptr;

            if (!OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_RSA_N, n.get()) ||
                !OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_RSA_E, e.get()) ||
                !OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_RSA_D, d.get()) ||
                !OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_RSA_FACTOR1, p.get()) ||
                !OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_RSA_FACTOR2, q.get()) ||
                !OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_RSA_EXPONENT1, dp.get()) ||
                !OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_RSA_EXPONENT2, dq.get()) ||
                !OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_RSA_COEFFICIENT1, qinv.get())) {
                printOpenSslErrors("OSSL_PARAM_BLD_push_BN");
                return nullptr;
            }

            ParamPtr params(OSSL_PARAM_BLD_to_param(bld.get()));
            if (!params) return nullptr;

            EvpCtxPtr ctx(EVP_PKEY_CTX_new_from_name(nullptr, "RSA", nullptr));
            if (!ctx || EVP_PKEY_fromdata_init(ctx.get()) <= 0) {
                printOpenSslErrors("EVP_PKEY_fromdata_init");
                return nullptr;
            }

            EVP_PKEY* rawKey = nullptr;
            if (EVP_PKEY_fromdata(ctx.get(), &rawKey, EVP_PKEY_KEYPAIR, params.get()) <= 0) {
                printOpenSslErrors("EVP_PKEY_fromdata");
                return nullptr;
            }

            return EvpPkeyPtr(rawKey);
        }

        X509Ptr createSelfSignedCert(
            EVP_PKEY* pkey,
            std::int64_t serialNumber,
            std::time_t notBeforeEpoch,
            int validDays,
            const std::string& countryCode,
            const std::string& organization,
            const std::string& commonName) const {

            X509Ptr cert(X509_new());
            if (!cert) {
                printOpenSslErrors("X509_new");
                return nullptr;
            }

            X509_set_version(cert.get(), 2);
            ASN1_INTEGER_set_int64(X509_get_serialNumber(cert.get()), serialNumber);

            // 依 RFC 5280 自動選擇 UTCTime（2050 前）或 GeneralizedTime（2050 後）
            ASN1_TIME_adj(X509_getm_notBefore(cert.get()), notBeforeEpoch, 0, 0);
            ASN1_TIME_adj(X509_getm_notAfter(cert.get()), notBeforeEpoch, validDays, 0);

            X509_set_pubkey(cert.get(), pkey);

            X509NamePtr name(X509_NAME_new());
            if (!name) {
                printOpenSslErrors("X509_NAME_new");
                return nullptr;
            }

            X509_NAME_add_entry_by_txt(name.get(), "C", MBSTRING_ASC,
                                       reinterpret_cast<const unsigned char*>(countryCode.c_str()), -1, -1, 0);
            if (!organization.empty()) {
                X509_NAME_add_entry_by_txt(name.get(), "O", MBSTRING_UTF8,
                                           reinterpret_cast<const unsigned char*>(organization.c_str()), -1, -1, 0);
            }
            if (!commonName.empty()) {
                X509_NAME_add_entry_by_txt(name.get(), "CN", MBSTRING_UTF8,
                                           reinterpret_cast<const unsigned char*>(commonName.c_str()), -1, -1, 0);
            }

            X509_set_subject_name(cert.get(), name.get());
            X509_set_issuer_name(cert.get(), name.get());

            if (X509_sign(cert.get(), pkey, EVP_sha256()) <= 0) {
                printOpenSslErrors("X509_sign");
                return nullptr;
            }

            return cert;
        }

        bool writePkcs12File(const std::string& keystorePath,
                             const std::string& password,
                             const std::string& alias,
                             EVP_PKEY* pkey,
                             X509* cert) const {
            const std::filesystem::path fsPath(keystorePath);
            if (fsPath.has_parent_path()) {
                std::error_code ec;
                std::filesystem::create_directories(fsPath.parent_path(), ec);
            }

            // 傳入 0, 0 使用 OpenSSL 3 預設現代演算法（AES-256-CBC / PBES2），避免 legacy RC2 報錯
            Pkcs12Ptr p12(PKCS12_create(password.c_str(),
                                        alias.c_str(),
                                        pkey,
                                        cert,
                                        nullptr,
                                        0,
                                        0,
                                        2048,
                                        1,
                                        0));
            if (!p12) {
                printOpenSslErrors("PKCS12_create");
                return false;
            }

            FilePtr fp(std::fopen(keystorePath.c_str(), "wb"));
            if (!fp) {
                std::cerr << "[Error] Cannot open file for writing: " << keystorePath << "\n";
                return false;
            }

            if (i2d_PKCS12_fp(fp.get(), p12.get()) <= 0) {
                printOpenSslErrors("i2d_PKCS12_fp");
                return false;
            }

            return true;
        }
    };

    // =========================================================================
    // 五個本名實作函數（隱藏於翻譯單元內部，透過 GCC __attribute__((alias)) 匯出中文別名）
    // =========================================================================
    extern "C++" {

        bool genDebuggingKeystore(
            const std::string& keystorePath,
            const std::string& password,
            const std::string& customSeed,
            const std::string& keyAlias,
            int pbkdf2Iterations,
            std::int64_t serialNumber,
            const std::string& notBeforeUtc,
            std::time_t notBeforeEpoch,
            int validDays,
            const std::string& countryCode,
            const std::string& organization,
            const std::string& commonName,
            const std::string& saltPrefix) {
            const MichelleShadow_InmonGenerator_MeanwhileGirigara generator;
            return generator.generateKeystoreCore(
                keystorePath, password, customSeed, keyAlias, pbkdf2Iterations,
                serialNumber, notBeforeUtc, notBeforeEpoch, validDays,
                countryCode, organization, commonName, saltPrefix);
        }

        bool genReleaseKeystore(
            const std::string& keystorePath,
            const std::string& password,
            const std::string& secretSeed,
            const std::string& keyAlias,
            int pbkdf2Iterations,
            std::int64_t serialNumber,
            const std::string& notBeforeUtc,
            std::time_t notBeforeEpoch,
            int validDays,
            const std::string& countryCode,
            const std::string& organization,
            const std::string& commonName,
            const std::string& saltPrefix) {
            const MichelleShadow_InmonGenerator_MeanwhileGirigara generator;
            return generator.generateKeystoreCore(
                keystorePath, password, secretSeed, keyAlias, pbkdf2Iterations,
                serialNumber, notBeforeUtc, notBeforeEpoch, validDays,
                countryCode, organization, commonName, saltPrefix);
        }

        bool signDebugKey(
            const std::string& keystorePath,
            const std::string& password,
            const std::string& keyAlias,
            const std::string& unsignedApkPath,
            const std::string& signedApkPath,
            const std::string& lineagePath,
            int rotationMinSdkVersion) {
            const MichelleShadow_InmonGenerator_MeanwhileGirigara generator;
            return generator.signApkCore(
                keystorePath, password, keyAlias, unsignedApkPath, signedApkPath,
                lineagePath, rotationMinSdkVersion);
        }

        bool signReleaseKey(
            const std::string& keystorePath,
            const std::string& password,
            const std::string& keyAlias,
            const std::string& unsignedApkPath,
            const std::string& signedApkPath,
            const std::string& lineagePath,
            int rotationMinSdkVersion) {
            const MichelleShadow_InmonGenerator_MeanwhileGirigara generator;
            return generator.signApkCore(
                keystorePath, password, keyAlias, unsignedApkPath, signedApkPath,
                lineagePath, rotationMinSdkVersion);
        }

        bool lineageRouterGirigara(
            const std::string& outputLineagePath,
            const std::vector<std::string>& keystorePaths,
            const std::vector<std::string>& passwords,
            const std::vector<std::string>& keyAliases,
            const std::vector<std::uint32_t>& capabilitiesFlags) {
            const MichelleShadow_InmonGenerator_MeanwhileGirigara generator;
            return generator.buildLineageCore(
                outputLineagePath, keystorePaths, passwords, keyAliases, capabilitiesFlags);
        }

    } // extern "C++"

} // namespace

// =============================================================================
// GCC / Clang 符號別名綁定區：將公開匯出的五個中文函數名稱直接別名到內部本名函數
// =============================================================================
extern "C++" {

    bool _girigara_internal_gen_debug(
        const std::string&, const std::string&, const std::string&, const std::string&,
        int, std::int64_t, const std::string&, std::time_t, int,
        const std::string&, const std::string&, const std::string&, const std::string&)
    __asm__("_girigara_sym_genDebuggingKeystore");

    bool _girigara_internal_gen_debug(
        const std::string& keystorePath, const std::string& password,
        const std::string& customSeed, const std::string& keyAlias,
        int pbkdf2Iterations, std::int64_t serialNumber,
        const std::string& notBeforeUtc, std::time_t notBeforeEpoch, int validDays,
        const std::string& countryCode, const std::string& organization,
        const std::string& commonName, const std::string& saltPrefix) {
        return genDebuggingKeystore(
            keystorePath, password, customSeed, keyAlias, pbkdf2Iterations,
            serialNumber, notBeforeUtc, notBeforeEpoch, validDays,
            countryCode, organization, commonName, saltPrefix);
    }

    bool _girigara_internal_gen_release(
        const std::string&, const std::string&, const std::string&, const std::string&,
        int, std::int64_t, const std::string&, std::time_t, int,
        const std::string&, const std::string&, const std::string&, const std::string&)
    __asm__("_girigara_sym_genReleaseKeystore");

    bool _girigara_internal_gen_release(
        const std::string& keystorePath, const std::string& password,
        const std::string& secretSeed, const std::string& keyAlias,
        int pbkdf2Iterations, std::int64_t serialNumber,
        const std::string& notBeforeUtc, std::time_t notBeforeEpoch, int validDays,
        const std::string& countryCode, const std::string& organization,
        const std::string& commonName, const std::string& saltPrefix) {
        return genReleaseKeystore(
            keystorePath, password, secretSeed, keyAlias, pbkdf2Iterations,
            serialNumber, notBeforeUtc, notBeforeEpoch, validDays,
            countryCode, organization, commonName, saltPrefix);
    }

    bool _girigara_internal_sign_debug(
        const std::string&, const std::string&, const std::string&,
        const std::string&, const std::string&, const std::string&, int)
    __asm__("_girigara_sym_signDebugKey");

    bool _girigara_internal_sign_debug(
        const std::string& keystorePath, const std::string& password,
        const std::string& keyAlias, const std::string& unsignedApkPath,
        const std::string& signedApkPath, const std::string& lineagePath,
        int rotationMinSdkVersion) {
        return signDebugKey(
            keystorePath, password, keyAlias, unsignedApkPath, signedApkPath,
            lineagePath, rotationMinSdkVersion);
    }

    bool _girigara_internal_sign_release(
        const std::string&, const std::string&, const std::string&,
        const std::string&, const std::string&, const std::string&, int)
    __asm__("_girigara_sym_signReleaseKey");

    bool _girigara_internal_sign_release(
        const std::string& keystorePath, const std::string& password,
        const std::string& keyAlias, const std::string& unsignedApkPath,
        const std::string& signedApkPath, const std::string& lineagePath,
        int rotationMinSdkVersion) {
        return signReleaseKey(
            keystorePath, password, keyAlias, unsignedApkPath, signedApkPath,
            lineagePath, rotationMinSdkVersion);
    }

    bool _girigara_internal_lineage_router(
        const std::string&, const std::vector<std::string>&,
        const std::vector<std::string>&, const std::vector<std::string>&,
        const std::vector<std::uint32_t>&)
    __asm__("_girigara_sym_lineageRouterGirigara");

    bool _girigara_internal_lineage_router(
        const std::string& outputLineagePath,
        const std::vector<std::string>& keystorePaths,
        const std::vector<std::string>& passwords,
        const std::vector<std::string>& keyAliases,
        const std::vector<std::uint32_t>& capabilitiesFlags) {
        return lineageRouterGirigara(
            outputLineagePath, keystorePaths, passwords, keyAliases, capabilitiesFlags);
    }

    GIRIGARA_EXPORT bool 葞血邇星期天造形師(
        const std::string&, const std::string&, const std::string&, const std::string&,
        int, std::int64_t, const std::string&, std::time_t, int,
        const std::string&, const std::string&, const std::string&, const std::string&)
    __attribute__((alias("_girigara_sym_genDebuggingKeystore")));

    GIRIGARA_EXPORT bool 葞血邇星期二造形師(
        const std::string&, const std::string&, const std::string&, const std::string&,
        int, std::int64_t, const std::string&, std::time_t, int,
        const std::string&, const std::string&, const std::string&, const std::string&)
    __attribute__((alias("_girigara_sym_genReleaseKeystore")));

    GIRIGARA_EXPORT bool 葞血邇星期天賦形師(
        const std::string&, const std::string&, const std::string&,
        const std::string&, const std::string&, const std::string&, int)
    __attribute__((alias("_girigara_sym_signDebugKey")));

    GIRIGARA_EXPORT bool 葞血邇星期二賦形師(
        const std::string&, const std::string&, const std::string&,
        const std::string&, const std::string&, const std::string&, int)
    __attribute__((alias("_girigara_sym_signReleaseKey")));

    GIRIGARA_EXPORT bool 天堂路由器(
        const std::string&, const std::vector<std::string>&,
        const std::vector<std::string>&, const std::vector<std::string>&,
        const std::vector<std::uint32_t>&)
    __attribute__((alias("_girigara_sym_lineageRouterGirigara")));

} // extern "C++"

// =============================================================================
// 獨立執行檔進入點 (僅在未定義 GIRIGARA_BUILD_SHARED 時編譯)
// =============================================================================
#ifndef GIRIGARA_BUILD_SHARED

int main(int argc, char* argv[]) {
    struct KeygenPreset {
        std::string keystorePath;
        std::string password;
        std::string seed;
        std::string keyAlias;
        int pbkdf2Iterations;
        std::int64_t serialNumber;
        std::string notBeforeUtc;
        std::time_t notBeforeEpoch;
        int validDays;
        std::string countryCode;
        std::string organization;
        std::string commonName;
        std::string saltPrefix;
    };

    struct SignPreset {
        std::string keystorePath;
        std::string password;
        std::string keyAlias;
        std::string unsignedApkPath;
        std::string signedApkPath;
        std::string lineagePath;
        int rotationMinSdkVersion;
    };

    struct LineagePreset {
        std::string outputLineagePath;
        std::vector<std::string> keystorePaths;
        std::vector<std::string> passwords;
        std::vector<std::string> keyAliases;
        std::vector<std::uint32_t> capabilities;
    };

    KeygenPreset sundayCreatorConfig = {
        .keystorePath     = "./build/debug_sunday.p12",
        .password         = "123456",
        .seed             = "MyLocalDevSeed_ChangeMe_2026",
        .keyAlias         = "devkey",
        .pbkdf2Iterations = 10000,
        .serialNumber     = 1,
        .notBeforeUtc     = "20260101000000Z",
        .notBeforeEpoch   = 1767225600,
        .validDays        = 10000,
        .countryCode      = "TW",
        .organization     = reinterpret_cast<const char*>(u8"ぎりがら研究組"),
        .commonName       = reinterpret_cast<const char*>(u8"現場開發觀察憑證🛠️"),
        .saltPrefix       = "Girigara-Sunday-Dev::v1"
    };

    KeygenPreset tuesdayCreatorConfig = {
        .keystorePath     = "./build/release_tuesday.p12",
        .password         = "ChangeThisStrongPassword!",
        .seed             = "",
        .keyAlias         = "releasekey",
        .pbkdf2Iterations = 600000,
        .serialNumber     = 1,
        .notBeforeUtc     = "20260101000000Z",
        .notBeforeEpoch   = 1767225600,
        .validDays        = 10000,
        .countryCode      = "TW",
        .organization     = reinterpret_cast<const char*>(u8"宏偉廣告社軟體分發專案"),
        .commonName       = reinterpret_cast<const char*>(u8"有限使用許可憑證🔐"),
        .saltPrefix       = "Girigara-Tuesday-Release::v1"
    };

    SignPreset sundayShaperConfig = {
        .keystorePath          = sundayCreatorConfig.keystorePath,
        .password              = sundayCreatorConfig.password,
        .keyAlias              = sundayCreatorConfig.keyAlias,
        .unsignedApkPath       = "./app-unsigned.apk",
        .signedApkPath         = "./app-debug-signed.apk",
        .lineagePath           = "",
        .rotationMinSdkVersion = 33
    };

    SignPreset tuesdayShaperConfig = {
        .keystorePath          = tuesdayCreatorConfig.keystorePath,
        .password              = tuesdayCreatorConfig.password,
        .keyAlias              = tuesdayCreatorConfig.keyAlias,
        .unsignedApkPath       = "./app-unsigned.apk",
        .signedApkPath         = "./app-release-signed.apk",
        .lineagePath           = "",
        .rotationMinSdkVersion = 33
    };

    LineagePreset heavenRouterConfig = {
        .outputLineagePath = "./build/lineage.bin",
        .keystorePaths     = { "./build/old_v1.p12", "./build/new_v2.p12" },
        .passwords         = { "123456", "123456" },
        .keyAliases        = { "releasekey", "releasekey" },
        .capabilities      = { 0x1FU, 0x1FU }
    };

    if (argc < 2) {
        std::cout << "Usage:\n"
                  << "  " << argv[0] << " gen-debug <keystore.p12> <password> [customSeed] [CN]\n"
                  << "  " << argv[0] << " gen-release <keystore.p12> <password> <secretSeed> [CN]\n"
                  << "  " << argv[0] << " pack <base.apk> <stage_dir> <aligned_out.apk>\n"
                  << "  " << argv[0] << " sign-debug <keystore.p12> <password> <unsigned.apk> <signed.apk> [lineage.bin]\n"
                  << "  " << argv[0] << " sign-release <keystore.p12> <password> <unsigned.apk> <signed.apk> [lineage.bin]\n"
                  << "  " << argv[0] << " lineage <out_lineage.bin> <old.p12> <old_pass> <old_alias> <new.p12> <new_pass> <new_alias>\n";
        return 1;
    }

    const std::string mode = argv[1];

    if (mode == "pack" && argc >= 5) {
        std::vector<std::uint8_t> alignedBytes;
        if (!packAndAlignApkBytes(argv[2], argv[3], alignedBytes)) {
            return 1;
        }
        return writeWholeFile(argv[4], alignedBytes) ? 0 : 1;
    }

    if (mode == "gen-debug" && argc >= 4) {
        sundayCreatorConfig.keystorePath = argv[2];
        sundayCreatorConfig.password     = argv[3];
        if (argc >= 5) sundayCreatorConfig.seed       = argv[4];
        if (argc >= 6) sundayCreatorConfig.commonName = argv[5];

        return 葞血邇星期天造形師(
            sundayCreatorConfig.keystorePath, sundayCreatorConfig.password,
            sundayCreatorConfig.seed, sundayCreatorConfig.keyAlias,
            sundayCreatorConfig.pbkdf2Iterations, sundayCreatorConfig.serialNumber,
            sundayCreatorConfig.notBeforeUtc, sundayCreatorConfig.notBeforeEpoch,
            sundayCreatorConfig.validDays, sundayCreatorConfig.countryCode,
            sundayCreatorConfig.organization, sundayCreatorConfig.commonName,
            sundayCreatorConfig.saltPrefix) ? 0 : 1;
    }

    if (mode == "gen-release" && argc >= 5) {
        tuesdayCreatorConfig.keystorePath = argv[2];
        tuesdayCreatorConfig.password     = argv[3];
        tuesdayCreatorConfig.seed         = argv[4];
        if (argc >= 6) tuesdayCreatorConfig.commonName = argv[5];

        return 葞血邇星期二造形師(
            tuesdayCreatorConfig.keystorePath, tuesdayCreatorConfig.password,
            tuesdayCreatorConfig.seed, tuesdayCreatorConfig.keyAlias,
            tuesdayCreatorConfig.pbkdf2Iterations, tuesdayCreatorConfig.serialNumber,
            tuesdayCreatorConfig.notBeforeUtc, tuesdayCreatorConfig.notBeforeEpoch,
            tuesdayCreatorConfig.validDays, tuesdayCreatorConfig.countryCode,
            tuesdayCreatorConfig.organization, tuesdayCreatorConfig.commonName,
            tuesdayCreatorConfig.saltPrefix) ? 0 : 1;
    }

    if (mode == "sign-debug" && argc >= 6) {
        sundayShaperConfig.keystorePath    = argv[2];
        sundayShaperConfig.password        = argv[3];
        sundayShaperConfig.unsignedApkPath = argv[4];
        sundayShaperConfig.signedApkPath   = argv[5];
        if (argc >= 7) sundayShaperConfig.lineagePath = argv[6];

        return 葞血邇星期天賦形師(
            sundayShaperConfig.keystorePath, sundayShaperConfig.password,
            sundayShaperConfig.keyAlias, sundayShaperConfig.unsignedApkPath,
            sundayShaperConfig.signedApkPath, sundayShaperConfig.lineagePath,
            sundayShaperConfig.rotationMinSdkVersion) ? 0 : 1;
    }

    if (mode == "sign-release" && argc >= 6) {
        tuesdayShaperConfig.keystorePath    = argv[2];
        tuesdayShaperConfig.password        = argv[3];
        tuesdayShaperConfig.unsignedApkPath = argv[4];
        tuesdayShaperConfig.signedApkPath   = argv[5];
        if (argc >= 7) tuesdayShaperConfig.lineagePath = argv[6];

        return 葞血邇星期二賦形師(
            tuesdayShaperConfig.keystorePath, tuesdayShaperConfig.password,
            tuesdayShaperConfig.keyAlias, tuesdayShaperConfig.unsignedApkPath,
            tuesdayShaperConfig.signedApkPath, tuesdayShaperConfig.lineagePath,
            tuesdayShaperConfig.rotationMinSdkVersion) ? 0 : 1;
    }

    if (mode == "lineage" && argc >= 9) {
        heavenRouterConfig.outputLineagePath = argv[2];
        heavenRouterConfig.keystorePaths     = { argv[3], argv[6] };
        heavenRouterConfig.passwords         = { argv[4], argv[7] };
        heavenRouterConfig.keyAliases        = { argv[5], argv[8] };
        heavenRouterConfig.capabilities      = { 0x1FU, 0x1FU };

        return 天堂路由器(
            heavenRouterConfig.outputLineagePath,
            heavenRouterConfig.keystorePaths,
            heavenRouterConfig.passwords,
            heavenRouterConfig.keyAliases,
            heavenRouterConfig.capabilities) ? 0 : 1;
    }

    std::cerr << "[Error] Invalid arguments for mode: " << mode << "\n";
    return 1;
}

#endif // GIRIGARA_BUILD_SHARED
