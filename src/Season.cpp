#include "Season.hpp"

#include <algorithm>
#include <cctype>

namespace season {

    ESeason detectSeason(int /*year*/, int month, int /*day*/, EHemisphere hem) {
        // meteorological boundaries: Mar=spring, Jun=summer, Sep=autumn, Dec=winter (north).
        ESeason north;
        if      (month >= 3  && month <= 5)  north = ESeason::Spring;
        else if (month >= 6  && month <= 8)  north = ESeason::Summer;
        else if (month >= 9  && month <= 11) north = ESeason::Autumn;
        else                                 north = ESeason::Winter; // 12, 1, 2

        if (hem == EHemisphere::North)
            return north;

        // southern hemisphere is shifted by 6 months -> opposite season.
        switch (north) {
            case ESeason::Spring: return ESeason::Autumn;
            case ESeason::Summer: return ESeason::Winter;
            case ESeason::Autumn: return ESeason::Spring;
            case ESeason::Winter: return ESeason::Summer;
        }
        return north;
    }

    ESeason nextSeason(ESeason s) {
        return static_cast<ESeason>((static_cast<uint8_t>(s) + 1) % 4);
    }

    ESeason prevSeason(ESeason s) {
        return static_cast<ESeason>((static_cast<uint8_t>(s) + 3) % 4);
    }

    SPalette paletteFor(ESeason s) {
        // colors are CHyprColor(r, g, b, a) with floats 0..1.
        switch (s) {
            case ESeason::Spring:
                return SPalette{
                    .primary   = CHyprColor(0.95F, 0.65F, 0.78F, 1.0F), // pastel pink
                    .secondary = CHyprColor(0.70F, 0.90F, 0.65F, 1.0F), // pastel green
                    .particle  = CHyprColor(1.00F, 0.80F, 0.88F, 0.95F), // light petal
                    .accent    = CHyprColor(0.95F, 0.78F, 0.85F, 0.10F),
                };
            case ESeason::Summer:
                return SPalette{
                    .primary   = CHyprColor(1.00F, 0.78F, 0.25F, 1.0F), // warm gold
                    .secondary = CHyprColor(1.00F, 0.55F, 0.20F, 1.0F), // amber
                    .particle  = CHyprColor(1.00F, 0.92F, 0.55F, 0.90F), // sun glint
                    .accent    = CHyprColor(1.00F, 0.85F, 0.45F, 0.08F),
                };
            case ESeason::Autumn:
                return SPalette{
                    .primary   = CHyprColor(0.90F, 0.45F, 0.15F, 1.0F), // pumpkin
                    .secondary = CHyprColor(0.55F, 0.25F, 0.10F, 1.0F), // rust
                    .particle  = CHyprColor(0.92F, 0.55F, 0.20F, 0.95F), // leaf
                    .accent    = CHyprColor(0.85F, 0.45F, 0.20F, 0.10F),
                };
            case ESeason::Winter:
                return SPalette{
                    .primary   = CHyprColor(0.65F, 0.85F, 1.00F, 1.0F), // ice blue
                    .secondary = CHyprColor(0.90F, 0.95F, 1.00F, 1.0F), // frost white
                    .particle  = CHyprColor(0.97F, 0.99F, 1.00F, 0.95F), // snowflake
                    .accent    = CHyprColor(0.75F, 0.90F, 1.00F, 0.10F),
                };
        }
        // unreachable
        return SPalette{};
    }

    const char* seasonName(ESeason s) {
        switch (s) {
            case ESeason::Spring: return "spring";
            case ESeason::Summer: return "summer";
            case ESeason::Autumn: return "autumn";
            case ESeason::Winter: return "winter";
        }
        return "spring";
    }

    const char* seasonDisplay(ESeason s) {
        switch (s) {
            case ESeason::Spring: return "Spring";
            case ESeason::Summer: return "Summer";
            case ESeason::Autumn: return "Autumn";
            case ESeason::Winter: return "Winter";
        }
        return "Spring";
    }

    static std::string lower(std::string_view v) {
        std::string out{v};
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        return out;
    }

    std::optional<ESeason> seasonFromName(std::string_view raw) {
        const std::string s = lower(raw);
        if (s == "spring") return ESeason::Spring;
        if (s == "summer") return ESeason::Summer;
        if (s == "autumn" || s == "fall") return ESeason::Autumn;
        if (s == "winter") return ESeason::Winter;
        return std::nullopt;
    }

    EHemisphere hemisphereFromName(std::string_view raw, EHemisphere fallback) {
        const std::string s = lower(raw);
        if (s == "north" || s == "n" || s == "northern") return EHemisphere::North;
        if (s == "south" || s == "s" || s == "southern") return EHemisphere::South;
        return fallback;
    }

    const char* hemisphereName(EHemisphere h) {
        return h == EHemisphere::North ? "north" : "south";
    }

}
