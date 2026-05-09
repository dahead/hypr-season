#pragma once
//
// Per-window seasonal decoration: enqueues an IPassElement each frame
// rendering a season-tinted border and a window-local particle field.
//

#include <cstdint>
#include <hyprland/src/render/decorations/IHyprWindowDecoration.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>

#include "Particles.hpp"
#include "Season.hpp"

namespace season {

    struct SDecoStyle {
        bool   enableBorder    = true;
        bool   enableParticles = true;
        float  intensity       = 0.6f;
        float  density         = 0.5f;
        int    borderWidth     = 2; // logical px
    };

    class CSeasonDecoration final : public IHyprWindowDecoration {
      public:
        explicit CSeasonDecoration(PHLWINDOW w);
        ~CSeasonDecoration() override = default;

        SDecorationPositioningInfo getPositioningInfo()                              override;
        void                       onPositioningReply(const SDecorationPositioningReply&) override;
        void                       draw(PHLMONITOR mon, float const& a)              override;
        eDecorationType            getDecorationType()                               override { return DECORATION_CUSTOM; }
        eDecorationLayer           getDecorationLayer()                              override { return DECORATION_LAYER_OVER; }
        uint64_t                   getDecorationFlags()                              override { return DECORATION_NON_SOLID; }
        std::string                getDisplayName()                                  override { return "Season"; }
        void                       updateWindow(PHLWINDOW)                           override;
        void                       damageEntire()                                    override;

        // called by manager
        void              setSeason(ESeason s, const SPalette& pal);
        void              setStyle(const SDecoStyle& st);
        ESeason           season() const { return m_season; }
        CParticleField&   particles() { return m_particles; }
        PHLWINDOWREF      window()    const { return m_window; }

      private:
        PHLWINDOWREF   m_window;
        ESeason        m_season   = ESeason::Spring;
        SPalette       m_palette  = paletteFor(ESeason::Spring);
        SDecoStyle     m_style{};
        CParticleField m_particles;
    };

}
