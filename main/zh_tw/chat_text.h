#pragma once

#include <cstring>
#include <string>

namespace zh_tw {
namespace detail {
#include "chat_data.inc"

// Each side occupies the same number of UTF-8 bytes, so conversion can reuse the chat buffer.
template <size_t Width, size_t N>
bool Replace(char* text, const char (&table)[N]) {
    static_assert((N - 1) % (2 * Width) == 0);
    size_t first = 0;
    size_t end = (N - 1) / (2 * Width);
    while (first < end) {
        const size_t mid = first + (end - first) / 2;
        const char* entry = table + mid * (2 * Width);
        const int order = std::memcmp(text, entry, Width);
        if (order == 0) {
            std::memcpy(text, entry + Width, Width);
            return true;
        }
        if (order < 0) {
            end = mid;
        } else {
            first = mid + 1;
        }
    }
    return false;
}
}  // namespace detail

inline void ConvertChatText(std::string& text) {
    size_t i = 0;
    while (text.size() - i >= 3) {
        const auto lead = static_cast<unsigned char>(text[i]);
        if (lead < 0xe3 || lead > 0xe9) {
            ++i;
            continue;
        }
        // Match exceptions such as 皇后 before converting individual characters.
        if (text.size() - i >= 6 && detail::Replace<6>(text.data() + i, detail::kPairs)) {
            i += 6;
        } else if (detail::Replace<3>(text.data() + i, detail::kCharacters)) {
            i += 3;
        } else {
            ++i;
        }
    }
}
}  // namespace zh_tw
