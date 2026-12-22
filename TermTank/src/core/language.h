#pragma once

#include <cstdint>

namespace tt {

enum class Language : uint8_t { Chinese, English };

struct Translation {
    Language language;

    constexpr const char* operator()(const char* chinese, const char* english) const
    {
        return language == Language::English ? english : chinese;
    }
};

}
