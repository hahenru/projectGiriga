#include "GirigaraInmonShadowMichelle.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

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

    void printOpenSslErrors(const std::string& context) {
        std::cerr << "[OpenSSL Error] " << context << "\n";
        ERR_print_errors_fp(stderr);
    }

    std::string shellQuote(const std::string& arg) {
        #ifdef _WIN32
        std::string escaped = "\"";
        for (char c : arg) {
            if (c == '\"') escaped += "\\\"";
            else escaped += c;
        }
        escaped += "\"";
        return escaped;
        #else
        std::string escaped = "'";
        for (char c : arg) {
            if (c == '\'') escaped += "'\\''";
            else escaped += c;
        }
        escaped += "'";
        return escaped;
        #endif
    }

    void appendUint32LE(std::vector<std::uint8_t>& buf, std::uint32_t val) {
        buf.push_back(static_cast<std::uint8_t>(val & 0xFFU));
        buf.push_back(static_cast<std::uint8_t>((val >> 8) & 0xFFU));
        buf.push_back(static_cast<std::uint8_t>((val >> 16) & 0xFFU));
        buf.push_back(static_cast<std::uint8_t>((val >> 24) & 0xFFU));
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
                                          pkey.get(), serialNumber, notBeforeUtc, notBeforeEpoch, validDays,
                                                                          countryCode, organization, commonName);
                                      if (!cert) {
                                          return false;
                                      }

                                      return writePkcs12File(keystorePath, password, keyAlias, pkey.get(), cert.get());
            }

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

                    const std::filesystem::path outPath(signedApkPath);
                    if (outPath.has_parent_path()) {
                        std::error_code ec;
                        std::filesystem::create_directories(outPath.parent_path(), ec);
                    }

                    std::string cmd = "apksigner sign";
                    cmd += " --ks " + shellQuote(keystorePath);
                    cmd += " --ks-type PKCS12";
                    cmd += " --ks-key-alias " + shellQuote(keyAlias);
                    cmd += " --ks-pass " + shellQuote("pass:" + password);

                    if (!lineagePath.empty()) {
                        if (!std::filesystem::exists(lineagePath)) {
                            std::cerr << "[Error] Lineage file not found: " << lineagePath << "\n";
                            return false;
                        }
                        cmd += " --lineage " + shellQuote(lineagePath);
                        if (rotationMinSdkVersion >= 28) {
                            cmd += " --rotation-min-sdk-version " + std::to_string(rotationMinSdkVersion);
                        }
                    }

                    cmd += " --out " + shellQuote(signedApkPath);
                    cmd += " " + shellQuote(unsignedApkPath);

                    const int rc = std::system(cmd.c_str());
                    if (rc != 0) {
                        std::cerr << "[Error] apksigner failed with exit code: " << rc << "\n";
                        return false;
                    }
                    return true;
                }

                // 原生 OpenSSL 產生 Android APK Signature Scheme v3 SigningCertificateLineage 二進位血統檔案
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

                        std::vector<EvpPkeyPtr> keys;
                        keys.reserve(count);
                        for (std::size_t i = 0; i < count; ++i) {
                            EvpPkeyPtr k = loadPrivateKeyFromPkcs12(keystorePaths[i], passwords[i], keyAliases[i]);
                            if (!k) {
                                return false;
                            }
                            keys.push_back(std::move(k));
                        }

                        // Android SigningCertificateLineage Binary Format (Magic: 0x3eff39d1, Version: 1)
                        std::vector<std::uint8_t> lineageBlob;
                        appendUint32LE(lineageBlob, 0x3eff39d1U);
                        appendUint32LE(lineageBlob, 1U);
                        appendUint32LE(lineageBlob, static_cast<std::uint32_t>(count));

                        for (std::size_t i = 0; i < count; ++i) {
                            // 匯出 X.509 SubjectPublicKeyInfo (DER)
                            unsigned char* spkiRaw = nullptr;
                            const int spkiLen = i2d_PUBKEY(keys[i].get(), &spkiRaw);
                            if (spkiLen <= 0 || spkiRaw == nullptr) {
                                printOpenSslErrors("i2d_PUBKEY");
                                return false;
                            }
                            std::unique_ptr<unsigned char, OpenSslFreeDeleter> spkiGuard(spkiRaw);

                            // 建構 signedData 區塊: [uint32_t spkiLen][spkiBytes][uint32_t flags]
                            std::vector<std::uint8_t> signedData;
                            appendUint32LE(signedData, static_cast<std::uint32_t>(spkiLen));
                            signedData.insert(signedData.end(), spkiRaw, spkiRaw + spkiLen);
                            appendUint32LE(signedData, capabilitiesFlags[i]);

                            // 寫入 [uint32_t signedDataLen][signedData]
                            appendUint32LE(lineageBlob, static_cast<std::uint32_t>(signedData.size()));
                            lineageBlob.insert(lineageBlob.end(), signedData.begin(), signedData.end());

                            if (i == 0) {
                                // 創始節點無前驅簽章: signatureAlgorithm = 0, signatureLen = 0
                                appendUint32LE(lineageBlob, 0U);
                                appendUint32LE(lineageBlob, 0U);
                            } else {
                                // 使用前一把私鑰 (keys[i - 1]) 對目前節點的 signedData 進行 RSA PKCS#1 v1.5 SHA-256 (0x0103) 確定性簽章
                                EvpCtxPtr mdCtxCtx;
                                std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> mdCtx(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
                                if (!mdCtx || EVP_DigestSignInit(mdCtx.get(), nullptr, EVP_sha256(), nullptr, keys[i - 1].get()) <= 0) {
                                    printOpenSslErrors("EVP_DigestSignInit");
                                    return false;
                                }

                                std::size_t sigLen = 0;
                                if (EVP_DigestSign(mdCtx.get(), nullptr, &sigLen, signedData.data(), signedData.size()) <= 0) {
                                    printOpenSslErrors("EVP_DigestSign(size)");
                                    return false;
                                }

                                std::vector<std::uint8_t> sigBytes(sigLen);
                                if (EVP_DigestSign(mdCtx.get(), sigBytes.data(), &sigLen, signedData.data(), signedData.size()) <= 0) {
                                    printOpenSslErrors("EVP_DigestSign(data)");
                                    return false;
                                }
                                sigBytes.resize(sigLen);

                                // 0x0103 = SIGNATURE_RSA_PKCS1_V1_5_WITH_SHA256
                                appendUint32LE(lineageBlob, 0x0103U);
                                appendUint32LE(lineageBlob, static_cast<std::uint32_t>(sigBytes.size()));
                                lineageBlob.insert(lineageBlob.end(), sigBytes.begin(), sigBytes.end());
                            }
                        }

                        const std::filesystem::path outPath(outputLineagePath);
                        if (outPath.has_parent_path()) {
                            std::error_code ec;
                            std::filesystem::create_directories(outPath.parent_path(), ec);
                        }

                        FilePtr fp(std::fopen(outputLineagePath.c_str(), "wb"));
                        if (!fp) {
                            std::cerr << "[Error] Cannot open lineage output file: " << outputLineagePath << "\n";
                            return false;
                        }
                        if (std::fwrite(lineageBlob.data(), 1, lineageBlob.size(), fp.get()) != lineageBlob.size()) {
                            std::cerr << "[Error] Failed writing complete lineage blob.\n";
                            return false;
                        }
                        return true;
                    }

    private:
        EvpPkeyPtr loadPrivateKeyFromPkcs12(const std::string& path, const std::string& password, const std::string& expectedAlias) const {
            FilePtr fp(std::fopen(path.c_str(), "rb"));
            if (!fp) {
                std::cerr << "[Error] Cannot open PKCS12 file: " << path << "\n";
                return nullptr;
            }

            Pkcs12Ptr p12(d2i_PKCS12_fp(fp.get(), nullptr));
            if (!p12) {
                printOpenSslErrors("d2i_PKCS12_fp");
                return nullptr;
            }

            EVP_PKEY* rawPkey = nullptr;
            X509* rawCert = nullptr;
            STACK_OF(X509)* rawCa = nullptr;
            if (PKCS12_parse(p12.get(), password.c_str(), &rawPkey, &rawCert, &rawCa) != 1) {
                printOpenSslErrors("PKCS12_parse(" + path + ")");
                return nullptr;
            }

            if (rawCert != nullptr) {
                int aliasLen = 0;
                const unsigned char* aliasData = X509_alias_get0(rawCert, &aliasLen);
                if (aliasData != nullptr && aliasLen > 0) {
                    const std::string actualAlias(reinterpret_cast<const char*>(aliasData), static_cast<std::size_t>(aliasLen));
                    if (actualAlias != expectedAlias) {
                        std::cerr << "[Warning] Alias mismatch in " << path << ": expected '" << expectedAlias << "', got '" << actualAlias << "'\n";
                    }
                }
                X509_free(rawCert);
            }
            if (rawCa != nullptr) {
                sk_X509_pop_free(rawCa, X509_free);
            }

            return EvpPkeyPtr(rawPkey);
        }

        BnPtr findDeterministicPrime1024(const std::array<std::uint8_t, 64>& masterMaterial,
                                         std::uint32_t domainTag,
                                         BN_CTX* bnCtx) const {
                                             std::array<std::uint8_t, 128> candidateBytes{};
                                             for (std::uint32_t block = 0; block < 2; ++block) {
                                                 std::array<std::uint8_t, 64 + 8> input{};
                                                 std::memcpy(input.data(), masterMaterial.data(), masterMaterial.size());
                                                 std::memcpy(input.data() + 64, &domainTag, sizeof(domainTag));
                                                 std::memcpy(input.data() + 68, &block, sizeof(block));

                                                 unsigned int outLen = 0;
                                                 if (EVP_Digest(input.data(), input.size(), candidateBytes.data() + (block * 64), &outLen, EVP_sha512(), nullptr) != 1) {
                                                     printOpenSslErrors("EVP_Digest(SHA-512)");
                                                     return nullptr;
                                                 }
                                             }

                                             candidateBytes[0] |= 0xC0U;
                                             candidateBytes[127] |= 0x01U;

                                             BnPtr prime(BN_bin2bn(candidateBytes.data(), static_cast<int>(candidateBytes.size()), nullptr));
                                             if (!prime) return nullptr;

                                             while (BN_check_prime(prime.get(), bnCtx, nullptr) != 1) {
                                                 if (BN_add_word(prime.get(), 2) != 1) return nullptr;
                                             }
                                             return prime;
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
                                             const std::string& notBeforeUtc,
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

                                                 ASN1_TIME_set_string(X509_getm_notBefore(cert.get()), notBeforeUtc.c_str());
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

                                                                      Pkcs12Ptr p12(PKCS12_create(password.c_str(),
                                                                                                  alias.c_str(),
                                                                                                  pkey,
                                                                                                  cert,
                                                                                                  nullptr,
                                                                                                  NID_pbe_WithSHA1And3_Key_TripleDES_CBC,
                                                                                                  NID_pbe_WithSHA1And40BitRC2_CBC,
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
// 注意：GCC alias 屬性需指定目標函數的實際符號（此處使用組譯標籤或 Mangled Name）
// 為確保在 Linux ELF 與 Windows MinGW PE-COFF 皆 100% 精準解析，
// 透過 __asm__ 標籤強制統一內部符號名稱，再由 __attribute__((alias)) 綁定並匯出。
// =============================================================================
extern "C++" {

    // 透過宣告內部 asm 標籤使 alias 跨平台（Linux/MinGW）完全一致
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

                        // 正式生成 GCC 別名並匯出動態庫符號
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
// 所有可控參數集中於此處的指定初始化列表 (Designated Initializers) 並附完整說明
// =============================================================================
#ifndef GIRIGARA_BUILD_SHARED

int main(int argc, char* argv[]) {
    // 僅限 main() 內部使用的參數配置模板（不對外暴露於 .hpp）
    struct KeygenPreset {
        std::string keystorePath;      // [必填] 輸出的 PKCS#12 (.p12) 金鑰庫路徑（如 "./keys/dev.p12"）
        std::string password;          // [必填] 金鑰庫保護密碼（Java Keytool 規定至少 6 個字元，建議 16~64 字元）
        std::string seed;              // [必填] 確定性私鑰衍生種子（不可為空；相同種子+參數永遠產出同一把 RSA-2048）
        std::string keyAlias;          // [必填] 金鑰庫別名（預設可設 "devkey" 或 "releasekey"，簽章時須與此一致）
        int pbkdf2Iterations;          // [必填] PBKDF2-HMAC-SHA512 迭代次數（Debug 建議 10000 追求速度；Release 建議 600000 抗暴力破解）
        std::int64_t serialNumber;     // [必填] X.509 憑證序號（確定性自簽憑證設為 1 即可，正整數）
        std::string notBeforeUtc;      // [必填] 憑證生效起始時間（固定 15 碼 UTC 格式 YYYYMMDDHHMMSSZ，例如 "20260101000000Z"）
        std::time_t notBeforeEpoch;    // [必填] 對應 notBeforeUtc 的 Unix Timestamp（2026-01-01 00:00:00 UTC = 1767225600）
        int validDays;                 // [必填] 憑證有效天數（10000 天 ≈ 27.38 年，到期日 2053-05-19，符合 Google Play 2033 年後規範）
        std::string countryCode;       // [必填] 國家代碼 C（嚴格限制 2 碼 ISO 3166-1 alpha-2 大寫英文字母，如 "TW"、"JP"）
        std::string organization;      // [選填] 組織名稱 O（支援 UTF-8 繁體中文與 Emoji，RFC 5280 上限 64 字元，建議 20 中文字內）
        std::string commonName;        // [必填] 擁有者名稱 CN（支援 UTF-8 繁體中文與 Emoji，RFC 5280 上限 64 字元，建議 20 中文字內）
        std::string saltPrefix;        // [必填] Salt 前綴上下文（會與 keyAlias、commonName 組合，用於隔離不同專案或環境的金鑰空間）
    };

    struct SignPreset {
        std::string keystorePath;      // [必填] 用於簽章的 PKCS#12 (.p12) 檔案路徑
        std::string password;          // [必填] 金鑰庫保護密碼
        std::string keyAlias;          // [必填] 欲使用的金鑰別名（須與生成時一致）
        std::string unsignedApkPath;   // [必填] 未簽章（或僅 zipalign 過）的輸入 APK 路徑
        std::string signedApkPath;     // [必填] 簽章完成後的輸出 APK 路徑
        std::string lineagePath;       // [選填] v3 金鑰輪替血統證書路徑（若未進行金鑰輪替，設為空字串 "" 即可）
        int rotationMinSdkVersion;     // [選填] v3.1 指定新金鑰生效的最低 Android API 等級（例如 33 代表 Android 13；設為 0 則由 apksigner 預設）
    };

    struct LineagePreset {
        std::string outputLineagePath;              // [必填] 輸出的二進位血統證書路徑（如 "./keys/lineage.bin"）
        std::vector<std::string> keystorePaths;     // [必填] 依時間順序排列的金鑰庫路徑陣列：[0]=創始舊金鑰, [1]=第一代新金鑰, [2]=第二代新金鑰...
        std::vector<std::string> passwords;         // [必填] 對應每把金鑰庫的密碼陣列（長度須與 keystorePaths 完全一致）
        std::vector<std::string> keyAliases;        // [必填] 對應每把金鑰庫的別名陣列（長度須與 keystorePaths 完全一致）
        std::vector<std::uint32_t> capabilities;    // [必填] 舊金鑰授予新金鑰的權限位元遮罩陣列（0x1F = 31 代表全權限繼承：INSTALLED_DATA | SHARED_USER_ID | PERMISSION | ROLLBACK | AUTH）
    };

    // -------------------------------------------------------------------------
    // 1. 星期天造形師 (Debug Keystore) 預設參數列表
    // -------------------------------------------------------------------------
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
        .organization     = reinterpret_cast<const char*>(u8"吉里加拉開發實驗室"),
        .commonName       = reinterpret_cast<const char*>(u8"本機開發測試憑證 🛠️"),
        .saltPrefix       = "Girigara-Sunday-Dev::v1"
    };

    // -------------------------------------------------------------------------
    // 2. 星期二造形師 (Release Keystore) 預設參數列表
    // -------------------------------------------------------------------------
    KeygenPreset tuesdayCreatorConfig = {
        .keystorePath     = "./build/release_tuesday.p12",
        .password         = "ChangeThisStrongPassword!",
        .seed             = "", // 執行 gen-release 時由命令列第 4 參數注入機密種子
        .keyAlias         = "releasekey",
        .pbkdf2Iterations = 600000,
        .serialNumber     = 1,
        .notBeforeUtc     = "20260101000000Z",
        .notBeforeEpoch   = 1767225600,
        .validDays        = 10000,
        .countryCode      = "TW",
        .organization     = reinterpret_cast<const char*>(u8"ProjectGirigara 專案組"),
        .commonName       = reinterpret_cast<const char*>(u8"Hahenru 正式發布憑證 🚀"),
        .saltPrefix       = "Girigara-Tuesday-Release::v1"
    };

    // -------------------------------------------------------------------------
    // 3. 星期天 / 星期二 賦形師 (APK 簽章) 預設參數列表
    // -------------------------------------------------------------------------
    SignPreset sundayShaperConfig = {
        .keystorePath          = sundayCreatorConfig.keystorePath,
        .password              = sundayCreatorConfig.password,
        .keyAlias              = sundayCreatorConfig.keyAlias,
        .unsignedApkPath       = "./app-unsigned.apk",
        .signedApkPath         = "./app-debug-signed.apk",
        .lineagePath           = "", // 填入 "./keys/lineage.bin" 即可啟用 v3/v3.1 金鑰輪替簽章
        .rotationMinSdkVersion = 0   // 設為 33 可讓 Android 13+ 用新金鑰、舊系統維持舊金鑰
    };

    SignPreset tuesdayShaperConfig = {
        .keystorePath          = tuesdayCreatorConfig.keystorePath,
        .password              = tuesdayCreatorConfig.password,
        .keyAlias              = tuesdayCreatorConfig.keyAlias,
        .unsignedApkPath       = "./app-unsigned.apk",
        .signedApkPath         = "./app-release-signed.apk",
        .lineagePath           = "",
        .rotationMinSdkVersion = 0
    };

    // -------------------------------------------------------------------------
    // 4. 天堂路由器 (v3 SigningCertificateLineage 血統證書) 預設參數列表
    // -------------------------------------------------------------------------
    LineagePreset heavenRouterConfig = {
        .outputLineagePath = "./build/lineage.bin",
        .keystorePaths     = { "./build/old_v1.p12", "./build/new_v2.p12" },
        .passwords         = { "123456", "123456" },
        .keyAliases        = { "releasekey", "releasekey" },
        .capabilities      = { 0x1FU, 0x1FU } // 0x1F = 完整繼承所有舊簽章權限與資料
    };

    // -------------------------------------------------------------------------
    // 5. 命令列分派與呼叫五個中文別名函數
    // -------------------------------------------------------------------------
    if (argc < 2) {
        std::cout << "Usage:\n"
        << "  " << argv[0] << " gen-debug <keystore.p12> <password> [customSeed] [CN]\n"
        << "  " << argv[0] << " gen-release <keystore.p12> <password> <secretSeed> [CN]\n"
        << "  " << argv[0] << " sign-debug <keystore.p12> <password> <unsigned.apk> <signed.apk> [lineage.bin]\n"
        << "  " << argv[0] << " sign-release <keystore.p12> <password> <unsigned.apk> <signed.apk> [lineage.bin]\n"
        << "  " << argv[0] << " lineage <out_lineage.bin> <old.p12> <old_pass> <old_alias> <new.p12> <new_pass> <new_alias>\n";
        return 1;
    }

    const std::string mode = argv[1];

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
