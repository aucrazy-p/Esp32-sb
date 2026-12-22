#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace tt {

inline void append_json_string(std::string& json, std::string_view value)
{
    constexpr std::string_view hex = "0123456789abcdef";
    json += '"';
    for (size_t i = 0; i < value.size();) {
        const auto byte = static_cast<uint8_t>(value[i]);
        if (byte < 0x20) {
            json += "\\u00";
            json += hex[byte >> 4];
            json += hex[byte & 15];
        } else if (byte < 0x80) {
            if (byte == '"' || byte == '\\') {
                json += '\\';
            }
            json += value[i];
        } else {
            const size_t length = byte < 0xc2 ? 0 : byte < 0xe0 ? 2 : byte < 0xf0 ? 3 : byte < 0xf5 ? 4 : 0;
            if (length && i + length <= value.size()) {
                const auto tail = value.substr(i + 1, length - 1);
                const auto second = static_cast<uint8_t>(tail.front());
                if ((byte != 0xe0 || second >= 0xa0) && (byte != 0xed || second < 0xa0) &&
                    (byte != 0xf0 || second >= 0x90) && (byte != 0xf4 || second < 0x90) &&
                    std::ranges::all_of(tail, [](uint8_t next) { return (next & 0xc0) == 0x80; })) {
                    json += value.substr(i, length);
                    i += length;
                    continue;
                }
            }
            json += "\\ufffd";
        }
        ++i;
    }
    json += '"';
}

}
