#pragma once
//
// Pass element for season decorations (border + particle draws).
// See KNOWLEDGE.md N: in Hyprland 0.54+, anything you'd render from
// IHyprWindowDecoration::draw() must instead be queued as an
// IPassElement and run from inside its draw().
//

#include <vector>

#include <hyprland/src/render/pass/PassElement.hpp>
#include <hyprland/src/helpers/Color.hpp>
#include <hyprutils/math/Box.hpp>

#include "Particles.hpp"

namespace season {

    struct SBorderRect {
        Hyprutils::Math::CBox box;
        CHyprColor            color;
        int                   round = 0;
    };

    class CSeasonPassElement final : public IPassElement {
      public:
        struct SData {
            std::vector<SBorderRect>   borders;
            std::vector<SParticleDraw> particles;
            Hyprutils::Math::CBox      bounding{};
        };

        explicit CSeasonPassElement(SData&& d) : m_data(std::move(d)) {}

        void                              draw(const CRegion& damage) override;
        bool                              needsLiveBlur()       override { return false; }
        bool                              needsPrecomputeBlur() override { return false; }
        const char*                       passName()            override { return "SeasonPassElement"; }
        std::optional<Hyprutils::Math::CBox> boundingBox()      override;
        CRegion                           opaqueRegion()        override { return {}; }

        // stable string used to flush queued elements on plugin unload.
        static constexpr const char* PASS_NAME = "SeasonPassElement";

      private:
        SData m_data;
    };

}
