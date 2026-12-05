#ifndef GIRIGARA_INMON_SHADOW_MICHELLE_HPP
#define GIRIGARA_INMON_SHADOW_MICHELLE_HPP

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

#if defined(_WIN32) || defined(__CYGWIN__)
#ifdef GIRIGARA_BUILD_SHARED
#define GIRIGARA_EXPORT __declspec(dllexport)
#else
#define GIRIGARA_EXPORT
#endif
#else
#if defined(__GNUC__) || defined(__clang__)
#define GIRIGARA_EXPORT __attribute__((visibility("default")))
#else
#define GIRIGARA_EXPORT
#endif
#endif

extern "C++" {
    // [對應本名: genDebuggingKeystore]
    GIRIGARA_EXPORT bool 葞血邇星期天造形師(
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
        const std::string& saltPrefix) __asm__("葞血邇星期天造形師");

    // [對應本名: genReleaseKeystore]
    GIRIGARA_EXPORT bool 葞血邇星期二造形師(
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
        const std::string& saltPrefix) __asm__("葞血邇星期二造形師");

    // [對應本名: signDebugKey]
    GIRIGARA_EXPORT bool 葞血邇星期天賦形師(
        const std::string& keystorePath,
        const std::string& password,
        const std::string& keyAlias,
        const std::string& unsignedApkPath,
        const std::string& signedApkPath,
        const std::string& lineagePath,
        int rotationMinSdkVersion) __asm__("葞血邇星期天賦形師");

    // [對應本名: signReleaseKey]
    GIRIGARA_EXPORT bool 葞血邇星期二賦形師(
        const std::string& keystorePath,
        const std::string& password,
        const std::string& keyAlias,
        const std::string& unsignedApkPath,
        const std::string& signedApkPath,
        const std::string& lineagePath,
        int rotationMinSdkVersion) __asm__("葞血邇星期二賦形師");

    // [對應本名: lineageRouterGirigara]
    GIRIGARA_EXPORT bool 天堂路由器(
        const std::string& outputLineagePath,
        const std::vector<std::string>& keystorePaths,
        const std::vector<std::string>& passwords,
        const std::vector<std::string>& keyAliases,
        const std::vector<std::uint32_t>& capabilitiesFlags) __asm__("天堂路由器");
} // extern "C++"

#endif // GIRIGARA_INMON_SHADOW_MICHELLE_HPP
