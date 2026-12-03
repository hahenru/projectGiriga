#ifndef GOMOKU_EXPORT_H
#define GOMOKU_EXPORT_H

// 純 C++23 符號匯出巨集（不使用 C ABI）
#if defined(_WIN32) || defined(__CYGWIN__)
    #if defined(GOMOKU_BUILD_SHARED)
        #define GOMOKU_API __declspec(dllexport)
    #else
        #define GOMOKU_API __declspec(dllimport)
    #endif
#else
    #define GOMOKU_API __attribute__((visibility("default")))
#endif

#endif // GOMOKU_EXPORT_H
