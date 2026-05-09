#include "Decoration.hpp"

#include <algorithm>

#include <hyprland/src/desktop/view/Window.hpp>
#include <hyprland/src/desktop/Workspace.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/helpers/memory/Memory.hpp>

#include "PassElement.hpp"

namespace season {

    namespace {
        // window screen-space box in monitor pixel space, per KNOWLEDGE.md G3.
        Hyprutils::Math::CBox windowScreenBoxPx(PHLWINDOW win, PHLMONITOR mon) {
            using namespace Hyprutils::Math;

            Vector2D pos  = win->m_realPosition->value();
            Vector2D size = win->m_realSize->value();
            pos += win->m_floatingOffset;
            if (!win->m_pinned && win->m_workspace)
                pos += win->m_workspace->m_renderOffset->value();

            CBox b{pos.x - mon->m_position.x, pos.y - mon->m_position.y, size.x, size.y};
            b.scale(mon->m_scale);
            return b.round();
        }
    }

    CSeasonDecoration::CSeasonDecoration(PHLWINDOW w)
        : IHyprWindowDecoration(w),
          m_window(w),
          m_particles(reinterpret_cast<uint64_t>(w.get())) {}

    SDecorationPositioningInfo CSeasonDecoration::getPositioningInfo() {
        SDecorationPositioningInfo i{};
        i.policy         = DECORATION_POSITION_ABSOLUTE;
        i.edges          = 0;
        i.priority       = 10000;
        i.desiredExtents = {{0, 0}, {0, 0}};
        i.reserved       = false;
        return i;
    }

    void CSeasonDecoration::onPositioningReply(const SDecorationPositioningReply&) {
        // absolute, zero-extent: nothing to do.
    }

    void CSeasonDecoration::updateWindow(PHLWINDOW) {
        damageEntire();
    }

    void CSeasonDecoration::damageEntire() {
        auto win = m_window.lock();
        if (!win) return;
        Hyprutils::Math::CBox b{
            win->m_realPosition->value().x,
            win->m_realPosition->value().y,
            win->m_realSize->value().x,
            win->m_realSize->value().y,
        };
        if (g_pHyprRenderer)
            g_pHyprRenderer->damageBox(b);
    }

    void CSeasonDecoration::setSeason(ESeason s, const SPalette& pal) {
        if (s != m_season) {
            // season changed -> clear old particles so the new ones spawn from the top.
            m_particles.clear();
        }
        m_season  = s;
        m_palette = pal;
    }

    void CSeasonDecoration::setStyle(const SDecoStyle& st) {
        m_style = st;
    }

    void CSeasonDecoration::draw(PHLMONITOR mon, float const& a) {
        if (!g_pHyprRenderer) return;
        auto win = m_window.lock();
        if (!win || !mon) return;

        const auto box = windowScreenBoxPx(win, mon);
        if (box.w < 4 || box.h < 4) return;

        CSeasonPassElement::SData d{};
        d.bounding = box;

        const float intensity = std::clamp(m_style.intensity, 0.f, 1.5f);
        const float alphaMul  = std::clamp(a, 0.f, 1.f);

        // ---- border (4 rects: top, bottom, left, right) ------------------
        if (m_style.enableBorder && m_style.borderWidth > 0) {
            const double bw = std::max(1.0, double(m_style.borderWidth) * mon->m_scale);
            const double x  = box.x;
            const double y  = box.y;
            const double w  = box.w;
            const double h  = box.h;

            const CHyprColor pri = m_palette.primary.modifyA(
                std::clamp(m_palette.primary.a * intensity * alphaMul, 0.0, 1.0));
            const CHyprColor sec = m_palette.secondary.modifyA(
                std::clamp(m_palette.secondary.a * intensity * alphaMul * 0.85, 0.0, 1.0));

            // primary: top + bottom
            d.borders.push_back({Hyprutils::Math::CBox{x, y, w, bw}, pri, 0});
            d.borders.push_back({Hyprutils::Math::CBox{x, y + h - bw, w, bw}, pri, 0});

            // secondary: left + right (slightly inset so corners look layered)
            const double inset = bw;
            d.borders.push_back({Hyprutils::Math::CBox{x, y + inset, bw, h - 2 * inset}, sec, 0});
            d.borders.push_back({Hyprutils::Math::CBox{x + w - bw, y + inset, bw, h - 2 * inset}, sec, 0});
        }

        // ---- particles ----------------------------------------------------
        if (m_style.enableParticles) {
            const Hyprutils::Math::Vector2D winOriginPx{box.x, box.y};
            m_particles.snapshot(d.particles, m_palette, m_season,
                                 intensity, winOriginPx, mon->m_scale, alphaMul);
        }

        if (d.borders.empty() && d.particles.empty())
            return;

        g_pHyprRenderer->m_renderPass.add(
            Hyprutils::Memory::makeUnique<CSeasonPassElement>(std::move(d)));
    }

}
