#include "PassElement.hpp"

#include <hyprland/src/render/OpenGL.hpp>

namespace season {

    void CSeasonPassElement::draw(const CRegion& /*damage*/) {
        if (!g_pHyprOpenGL)
            return;

        // borders
        for (const auto& b : m_data.borders) {
            CHyprOpenGLImpl::SRectRenderData rd{};
            rd.round         = b.round;
            rd.roundingPower = 2.0F;
            g_pHyprOpenGL->renderRect(b.box, b.color, rd);
        }

        // particles (small rounded rects approximating dots/leaves/petals)
        for (const auto& p : m_data.particles) {
            CHyprOpenGLImpl::SRectRenderData rd{};
            rd.round         = p.round;
            rd.roundingPower = 2.0F;
            g_pHyprOpenGL->renderRect(Hyprutils::Math::CBox{p.x, p.y, p.w, p.h}, p.color, rd);
        }
    }

    std::optional<Hyprutils::Math::CBox> CSeasonPassElement::boundingBox() {
        return m_data.bounding;
    }

}
