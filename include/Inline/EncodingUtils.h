#ifndef GIRIGARA_INLINE_ENCODING_UTILS_H
#define GIRIGARA_INLINE_ENCODING_UTILS_H

#include <cstddef>
#include <string>

namespace EncodingUtils {

    inline std::string utf32ToUtf8(const std::u32string& str) {
        std::string out;
        for (char32_t cp : str) {
            if (cp <= 0x7F) {
                out.push_back(static_cast<char>(cp));
            } else if (cp <= 0x7FF) {
                out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            } else if (cp <= 0xFFFF) {
                out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            } else if (cp <= 0x10FFFF) {
                out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            }
        }
        return out;
    }

    inline std::u32string utf8ToUtf32(const std::string& str) {
        std::u32string out;
        size_t i = 0;
        while (i < str.size()) {
            unsigned char c = static_cast<unsigned char>(str[i]);
            char32_t cp = 0;
            size_t bytes = 0;

            if (c < 0x80) {
                cp = c;
                bytes = 1;
            } else if ((c & 0xE0) == 0xC0) {
                cp = c & 0x1F;
                bytes = 2;
            } else if ((c & 0xF0) == 0xE0) {
                cp = c & 0x0F;
                bytes = 3;
            } else if ((c & 0xF8) == 0xF0) {
                cp = c & 0x07;
                bytes = 4;
            } else {
                i++;
                continue;
            }

            if (i + bytes > str.size()) break;

            for (size_t j = 1; j < bytes; ++j) {
                cp = (cp << 6) | (static_cast<unsigned char>(str[i + j]) & 0x3F);
            }
            out.push_back(cp);
            i += bytes;
        }
        return out;
    }

} // namespace EncodingUtils

#endif // GIRIGARA_INLINE_ENCODING_UTILS_H
