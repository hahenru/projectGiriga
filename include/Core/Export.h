#ifndef GIRIGARA_CORE_EXPORT_H
#define GIRIGARA_CORE_EXPORT_H

// 純 C++23 動態庫符號匯出巨集（嚴格不使用 C ABI / extern "C"）
#if defined(_WIN32) || defined(__CYGWIN__)
    #if defined(GIRIGARA_BUILD_SHARED)
        #define GIRIGARA_API __declspec(dllexport)
    #elif defined(GIRIGARA_USE_SHARED)
        #define GIRIGARA_API __declspec(dllimport)
    #else
        #define GIRIGARA_API
    #endif
#else
    #if defined(GIRIGARA_BUILD_SHARED) || defined(GIRIGARA_USE_SHARED)
        #define GIRIGARA_API __attribute__((visibility("default")))
    #else
        #define GIRIGARA_API
    #endif
#endif

#endif // GIRIGARA_CORE_EXPORT_H
