#ifndef GIRIGARA_PLATFORM_APK_SIGNATURE_INSPECTOR_H
#define GIRIGARA_PLATFORM_APK_SIGNATURE_INSPECTOR_H

#include <Core/Export.h>
#include <string>

struct ApkCertificateInfo {
    bool available = false;
    std::string sourcePath;            // 已讀取的 APK 檔案路徑（原生端）
    std::string signatureScheme;       // e.g. "APK Signature Scheme v3" / "v2"
    std::string subjectDn;             // 主體識別名稱
    std::string issuerDn;              // 簽發者識別名稱
    std::string fingerprintSha256;     // 憑證指紋 (SHA-256)
    std::string publicKeyAndAlgorithm; // 公鑰與演算法資訊
    std::string validity;              // 有效期限 (UTC)
    std::string versionAndSerial;      // 版本與序號
    std::string rawBytesHex;           // 原始位元組 (DER Hex)
    std::string lineageChain;          // 血統證書憑證鏈（舊 -> 新）
    std::string lineageCapabilities;   // 血統證書各節點權限遮罩（僅 C++ 直讀 0x3ba06f8c 可得）
    bool integrityVerified = false;    // 1 MiB 分塊雜湊 + 密碼學驗簽完整通過
    std::string errorMessage;
};

class GIRIGARA_API ApkSignatureInspector {
public:
    // 直接透過 /proc/self/maps 尋找目前行程安裝的 base.apk，並以純 C++ 讀取簽章與執行 1 MiB 分塊完整性驗證
    static ApkCertificateInfo inspectSelfApkNative();

    // 直接讀取指定路徑的 APK 檔案，解析 APK Signature Scheme v3/v2 憑證與執行 1 MiB 分塊完整性驗證
    static ApkCertificateInfo inspectApkFile(const std::string& apkPath);

    // 透過 Android 官方 PackageManager API（JNI -> GirigaraSignatureInspector.java）讀取簽章憑證資訊
    static ApkCertificateInfo inspectSelfApkJava();
};

#endif // GIRIGARA_PLATFORM_APK_SIGNATURE_INSPECTOR_H
