#pragma once
//
// Season detection (meteorological calendar) and per-season palette.
//

#include <string>
#include <string_view>
#include <optional>

#include <hyprland/src/helpers/Color.hpp>

namespace season {

    enum class ESeason : uint8_t {
        Spring  = 0,
        Summer  = 1,
        Autumn  = 2,
        Winter  = 3,
    };

    enum class EHemisphere : uint8_t {
        North = 0,
        South = 1,
    };

    struct SPalette {
        CHyprColor primary;   // border main color
        CHyprColor secondary; // border accent (gradient end / inner stripe)
        CHyprColor particle;  // base particle color
        CHyprColor accent;    // ambient overlay tint (low alpha)
    };

    // meteorological seasons (north = spring: Mar-May, summer: Jun-Aug, ...)
    ESeason     detectSeason(int year, int month, int day, EHemisphere hem);
    ESeason     nextSeason(ESeason s);
    ESeason     prevSeason(ESeason s);

    SPalette    paletteFor(ESeason s);

    const char* seasonName(ESeason s);                         // "spring" | ...
    const char* seasonDisplay(ESeason s);                      // "Spring" | ...
    std::optional<ESeason>     seasonFromName(std::string_view); // case-insensitive

    EHemisphere hemisphereFromName(std::string_view, EHemisphere fallback);
    const char* hemisphereName(EHemisphere h);

}
