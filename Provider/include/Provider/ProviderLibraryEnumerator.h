#ifndef GIRIGARA_PROVIDER_LIBRARY_ENUMERATOR_H
#define GIRIGARA_PROVIDER_LIBRARY_ENUMERATOR_H

#ifdef GIRIGARA_PROVIDER_BUILD

#include <Core/Export.h>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

namespace GirigaraProvider {

// 僅供 Android 純動態庫提供者 APK (GIRIGARA_PROVIDER_BUILD) 匯出的遍歷函式：
// 走訪 lib/arm64-v8a/（或 Android extractNativeLibs 解壓後的原生庫目錄）下所有符合
// lib<namePrefix>*.so 的動態庫檔案。
// - namePrefix: 指定名稱前綴（例如 "fanchfe"、"akira"、"noryk"，空字串則匹配全部 lib*.so）
// - callback: 每找到一個符合條件的 .so 即呼叫 callback(fullPath, fileName)；回傳 false 可提前結束
// - searchDir: 可選搜尋目錄；為空時自動透過 dladdr 定位本 .so 所在目錄（即 provider 的 nativeLibraryDir）
// 回傳值為實際走訪到並回調的 .so 數量。
GIRIGARA_API std::size_t enumerateLibraries(
    std::string_view namePrefix,
    const std::function<bool(const std::string& fullPath, const std::string& fileName)>& callback,
    std::string_view searchDir = {}
);

} // namespace GirigaraProvider

#endif // GIRIGARA_PROVIDER_BUILD

#endif // GIRIGARA_PROVIDER_LIBRARY_ENUMERATOR_H
