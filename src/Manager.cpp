#include "Manager.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <format>
#include <unordered_map>
#include <any>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/view/Window.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/helpers/memory/Memory.hpp>
#include <aquamarine/output/Output.hpp>

#include "Log.hpp"
#include "PassElement.hpp"

// g_phandle is owned by main.cpp.
extern HANDLE g_phandle;

namespace season {

    namespace {
        std::string trim(std::string_view v) {
            size_t a = 0, b = v.size();
            while (a < b && std::isspace(static_cast<unsigned char>(v[a]))) ++a;
            while (b > a && std::isspace(static_cast<unsigned char>(v[b - 1]))) --b;
            return std::string{v.substr(a, b - a)};
        }

        // dataPtr() semantics differ per type (see hyprlang.hpp::CConfigValue::getValue):
        //   INT/FLOAT/VEC2 -> void* points AT the value
        //   STRING         -> void* IS the const char* (no extra deref)
        long long cfgInt(const char* name, long long fb) {
            auto* v = HyprlandAPI::getConfigValue(g_phandle, name);
            if (!v) return fb;
            void* p = v->dataPtr();
            if (!p) return fb;
            return *static_cast<Hyprlang::INT*>(p);
        }

        double cfgFloat(const char* name, double fb) {
            auto* v = HyprlandAPI::getConfigValue(g_phandle, name);
            if (!v) return fb;
            void* p = v->dataPtr();
            if (!p) return fb;
            return static_cast<double>(*static_cast<Hyprlang::FLOAT*>(p));
        }

        std::string cfgStr(const char* name, const char* fb) {
            auto* v = HyprlandAPI::getConfigValue(g_phandle, name);
            if (!v) return fb;
            void* p = v->dataPtr();
            if (!p) return fb;
            return std::string{static_cast<Hyprlang::STRING>(p)};
        }
    }

    CManager& manager() {
        static CManager s;
        return s;
    }

    void CManager::init() {
        log::info("manager_init");

        readConfig();
        recomputeAuto();

        // subscribe events. Listeners are kept in m_listeners; they
        // auto-unregister when destroyed in exit().
        auto& ev = Event::bus()->m_events;

        m_listeners.push_back(ev.window.open.listen([this](PHLWINDOW w) { onWindowOpen(w); }));
        m_listeners.push_back(ev.window.close.listen([this](PHLWINDOW w) { onWindowClose(w); }));
        m_listeners.push_back(ev.config.preReload.listen([this]() { onPreReload(); }));
        m_listeners.push_back(ev.config.reloaded.listen([this]() { onConfigReloaded(); }));
        m_listeners.push_back(ev.render.pre.listen([this](PHLMONITOR m) { onPreRender(m); }));

        // retro-attach pre-existing windows
        if (g_pCompositor) {
            for (auto& w : g_pCompositor->m_windows)
                attachIfMissing(w);
        }

        applySeasonToAll();
        applyStyleToAll();

        log::info("manager_init_done", {
            {"season",    std::string(seasonName(m_season))},
            {"tracked",   (long long)m_tracked.size()},
            {"hem",       std::string(hemisphereName(m_hemisphere))},
            {"override",  m_haveOverride},
            {"enabled",   m_globalEnabled},
        });
    }

    void CManager::exit() {
        log::info("manager_exit");

        // 1. drop listeners FIRST so no signal lands in our code post-dlclose.
        m_listeners.clear();

        // 2. flush queued pass elements to prevent UAF on next CRenderPass::clear.
        if (g_pHyprRenderer)
            g_pHyprRenderer->m_renderPass.removeAllOfType(CSeasonPassElement::PASS_NAME);

        // 3. detach decorations.
        detachAll();

        // 4. clear state.
        m_haveOverride   = false;
        m_haveLastFrame  = false;
    }

    // ------------------------------------------------------------------
    // config
    // ------------------------------------------------------------------

    void CManager::readConfig() {
        const std::string mode = cfgStr("plugin:season:mode", "auto");
        const std::string hem  = cfgStr("plugin:season:hemisphere", "north");

        m_hemisphere = hemisphereFromName(hem, EHemisphere::North);

        if (mode == "auto") {
            // auto only resets the override if we weren't in an explicit override
            // applied via dispatcher. See dispatchSet/dispatchAuto.
            // If user set mode explicitly in conf, treat that as override.
            // (haveOverride stays as-is here; recomputeAuto re-derives season when not overridden.)
        } else {
            if (auto s = seasonFromName(mode)) {
                m_season       = *s;
                m_haveOverride = true;
            }
        }

        m_style.enableBorder    = cfgInt("plugin:season:enable_border_tint", 1) != 0;
        m_style.enableParticles = cfgInt("plugin:season:enable_particles",   1) != 0;
        m_style.intensity       = static_cast<float>(cfgFloat("plugin:season:intensity",        0.6));
        m_style.density         = static_cast<float>(cfgFloat("plugin:season:particle_density", 0.5));
        m_style.borderWidth     = static_cast<int>(  cfgInt(  "plugin:season:border_width",     2));

        m_globalTint   = cfgInt("plugin:season:enable_global_tint",   0) != 0;
        m_floatingOnly = cfgInt("plugin:season:affect_floating_only", 0) != 0;
        m_activeOnly   = cfgInt("plugin:season:affect_active_only",   0) != 0;

        // global enabled toggle (for the dispatcher); reads conf only on first init.
        m_globalEnabled = cfgInt("plugin:season:enabled", 1) != 0;

        // clamp
        m_style.intensity   = std::clamp(m_style.intensity, 0.0f, 1.5f);
        m_style.density     = std::clamp(m_style.density,   0.0f, 1.5f);
        m_style.borderWidth = std::clamp(m_style.borderWidth, 0, 16);
    }

    SDecoStyle CManager::effectiveStyle() const {
        SDecoStyle s = m_style;
        if (!m_globalEnabled) {
            s.enableBorder    = false;
            s.enableParticles = false;
        }
        return s;
    }

    // ------------------------------------------------------------------
    // season auto-recompute
    // ------------------------------------------------------------------

    void CManager::recomputeAuto() {
        if (m_haveOverride) return;

        std::time_t t = std::time(nullptr);
        std::tm     tm{};
#if defined(_WIN32)
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        const int y = tm.tm_year + 1900;
        const int M = tm.tm_mon + 1;
        const int D = tm.tm_mday;

        const ESeason s = detectSeason(y, M, D, m_hemisphere);
        const bool    changed = (s != m_season);

        m_season            = s;
        m_lastCheckedYear   = y;
        m_lastCheckedMonth  = M;
        m_lastCheckedDay    = D;

        if (changed) {
            log::info("season_auto", {{"season", std::string(seasonName(m_season))}});
        }
    }

    // ------------------------------------------------------------------
    // attach / detach
    // ------------------------------------------------------------------

    void CManager::attachIfMissing(PHLWINDOW w) {
        if (!w || !g_phandle) return;

        auto it = std::find_if(m_tracked.begin(), m_tracked.end(),
                               [&](const STracked& t) { return t.window.lock() == w; });
        if (it != m_tracked.end()) return;

        auto deco = Hyprutils::Memory::makeUnique<CSeasonDecoration>(w);
        auto raw  = deco.get();
        const bool ok = HyprlandAPI::addWindowDecoration(g_phandle, w, std::move(deco));
        if (!ok) {
            log::warn("attach_rejected");
            return;
        }

        raw->setStyle(effectiveStyle());
        raw->setSeason(m_season, paletteFor(m_season));
        m_tracked.push_back(STracked{w, raw});

        log::debug("attached", {{"tracked", (long long)m_tracked.size()}});
    }

    void CManager::detachIfPresent(PHLWINDOW w) {
        auto it = std::find_if(m_tracked.begin(), m_tracked.end(),
                               [&](const STracked& t) { return t.window.lock() == w; });
        if (it == m_tracked.end()) return;

        // Hyprland owns the deco; removeWindowDecoration deletes it.
        if (g_phandle && it->deco)
            HyprlandAPI::removeWindowDecoration(g_phandle, it->deco);
        m_tracked.erase(it);
    }

    void CManager::detachAll() {
        for (auto& t : m_tracked) {
            if (g_phandle && t.deco)
                HyprlandAPI::removeWindowDecoration(g_phandle, t.deco);
        }
        m_tracked.clear();
    }

    void CManager::applySeasonToAll() {
        const SPalette pal = paletteFor(m_season);
        for (auto& t : m_tracked) {
            if (t.deco) t.deco->setSeason(m_season, pal);
        }
    }

    void CManager::applyStyleToAll() {
        const auto st = effectiveStyle();
        for (auto& t : m_tracked) {
            if (t.deco) t.deco->setStyle(st);
        }
    }

    // ------------------------------------------------------------------
    // event handlers
    // ------------------------------------------------------------------

    void CManager::onWindowOpen(PHLWINDOW w) { attachIfMissing(w); }
    void CManager::onWindowClose(PHLWINDOW w) { detachIfPresent(w); }

    void CManager::onPreReload() {
        // nothing destructive here yet; placeholder for future state vectors.
    }

    void CManager::onConfigReloaded() {
        const ESeason was = m_season;
        const bool    hadOverride = m_haveOverride;

        readConfig();
        recomputeAuto();

        applyStyleToAll();
        if (m_season != was || hadOverride != m_haveOverride)
            applySeasonToAll();

        log::info("config_reloaded", {
            {"season",   std::string(seasonName(m_season))},
            {"override", m_haveOverride},
        });
    }

    void CManager::onPreRender(PHLMONITOR /*mon*/) {
        // step the global simulation once per real frame. render.pre fires
        // once per monitor per frame; we gate on a 4 ms minimum dt so a
        // multi-monitor frame doesn't double-step.
        const auto now = std::chrono::steady_clock::now();
        if (m_haveLastFrame) {
            const double dt = std::chrono::duration<double>(now - m_lastStep).count();
            if (dt < 0.004) return;
            stepSimulation(std::min(dt, 0.05));
            m_lastStep = now;
        } else {
            m_lastStep      = now;
            m_haveLastFrame = true;
        }
        m_lastFrame = now;

        // recompute auto season if the day rolled over since last check
        if (!m_haveOverride) {
            std::time_t t = std::time(nullptr);
            std::tm     tm{};
            localtime_r(&t, &tm);
            const int D = tm.tm_mday;
            const int M = tm.tm_mon + 1;
            const int y = tm.tm_year + 1900;
            if (D != m_lastCheckedDay || M != m_lastCheckedMonth || y != m_lastCheckedYear) {
                const ESeason was = m_season;
                recomputeAuto();
                if (m_season != was) {
                    applySeasonToAll();
                    notifySeason("auto-rollover");
                }
            }
        }

        // Drive the animation. Two layers:
        //  1) damageBox on each tracked window - marks the region that
        //     actually needs repainting next frame.
        //  2) scheduleFrameForMonitor with AQ_SCHEDULE_ANIMATION_DAMAGE on
        //     each monitor that hosts a tracked window - tells Hyprland
        //     "I have an ongoing animation, please keep frames coming".
        //     Without (2), VFR/damage dedup can throttle frames to a near
        //     halt when the user is idle, causing visible stutter that
        //     resumes only on input. KNOWLEDGE.md J1 still applies (don't
        //     damageMonitor() unconditionally), so we damage WINDOW boxes,
        //     and only schedule frames on monitors that have tracked work.
        if (m_globalEnabled && m_style.enableParticles && g_pHyprRenderer && g_pCompositor) {
            // dedupe monitors so we don't pile up schedule calls on a
            // monitor that hosts many tracked windows.
            PHLMONITOR scheduledMons[8] = {};
            int        scheduledCount   = 0;
            const auto pushMon = [&](const PHLMONITOR& m) {
                if (!m) return;
                for (int i = 0; i < scheduledCount; ++i)
                    if (scheduledMons[i] == m) return;
                if (scheduledCount < 8) scheduledMons[scheduledCount++] = m;
            };

            for (auto& tr : m_tracked) {
                auto win = tr.window.lock();
                if (!win) continue;
                Hyprutils::Math::CBox b{
                    win->m_realPosition->value().x,
                    win->m_realPosition->value().y,
                    win->m_realSize->value().x,
                    win->m_realSize->value().y,
                };
                g_pHyprRenderer->damageBox(b);
                pushMon(win->m_monitor.lock());
            }

            for (int i = 0; i < scheduledCount; ++i) {
                g_pCompositor->scheduleFrameForMonitor(
                    scheduledMons[i],
                    Aquamarine::IOutput::AQ_SCHEDULE_ANIMATION_DAMAGE);
            }
        }
    }

    void CManager::stepSimulation(double dt) {
        if (!m_globalEnabled || !m_style.enableParticles) return;

        for (auto& tr : m_tracked) {
            auto win = tr.window.lock();
            if (!win || !tr.deco) continue;
            const auto sz = win->m_realSize->value();
            const float w = static_cast<float>(sz.x);
            const float h = static_cast<float>(sz.y);
            tr.deco->particles().step(dt, w, h, m_season, m_style.density);
        }
    }

    // ------------------------------------------------------------------
    // dispatchers
    // ------------------------------------------------------------------

    SDispatchResult CManager::dispatchSet(std::string args) {
        const std::string a = trim(args);
        if (a.empty() || a == "auto") return dispatchAuto({});
        const auto s = seasonFromName(a);
        if (!s) return SDispatchResult{.success = false, .error = "unknown season: " + a};

        m_season       = *s;
        m_haveOverride = true;
        applySeasonToAll();
        notifySeason("set");
        log::info("dispatch_set", {{"season", std::string(seasonName(m_season))}});
        return SDispatchResult{};
    }

    SDispatchResult CManager::dispatchAuto(std::string /*args*/) {
        m_haveOverride = false;
        recomputeAuto();
        applySeasonToAll();
        notifySeason("auto");
        log::info("dispatch_auto", {{"season", std::string(seasonName(m_season))}});
        return SDispatchResult{};
    }

    SDispatchResult CManager::dispatchNext(std::string /*args*/) {
        m_season       = nextSeason(m_season);
        m_haveOverride = true;
        applySeasonToAll();
        notifySeason("next");
        log::info("dispatch_next", {{"season", std::string(seasonName(m_season))}});
        return SDispatchResult{};
    }

    SDispatchResult CManager::dispatchPrev(std::string /*args*/) {
        m_season       = prevSeason(m_season);
        m_haveOverride = true;
        applySeasonToAll();
        notifySeason("prev");
        log::info("dispatch_prev", {{"season", std::string(seasonName(m_season))}});
        return SDispatchResult{};
    }

    SDispatchResult CManager::dispatchToggle(std::string /*args*/) {
        m_globalEnabled = !m_globalEnabled;
        applyStyleToAll();
        log::info("dispatch_toggle", {{"enabled", m_globalEnabled}});
        if (g_phandle) {
            HyprlandAPI::addNotificationV2(g_phandle, {
                {"text",  std::string{"Season effects "} + (m_globalEnabled ? "enabled" : "disabled")},
                {"time",  uint64_t{2000}},
                {"color", paletteFor(m_season).primary},
            });
        }
        return SDispatchResult{};
    }

    SDispatchResult CManager::dispatchCycle(std::string a) { return dispatchNext(std::move(a)); }

    // ------------------------------------------------------------------
    // hyprctl
    // ------------------------------------------------------------------

    std::string CManager::hyprctlStatus(eHyprCtlOutputFormat fmt, std::string /*args*/) {
        const SPalette pal = paletteFor(m_season);
        const char*    src = m_haveOverride ? "override" : "auto";

        if (fmt == FORMAT_JSON) {
            return std::format(
                R"({{"season":"{}","source":"{}","enabled":{},"hemisphere":"{}","tracked":{},)"
                R"("border":{},"particles":{},"intensity":{:.3f},"density":{:.3f},"border_width":{},)"
                R"("palette":{{"primary":[{:.3f},{:.3f},{:.3f},{:.3f}],"secondary":[{:.3f},{:.3f},{:.3f},{:.3f}]}}}})",
                seasonName(m_season), src, m_globalEnabled ? "true" : "false",
                hemisphereName(m_hemisphere), m_tracked.size(),
                m_style.enableBorder    ? "true" : "false",
                m_style.enableParticles ? "true" : "false",
                m_style.intensity, m_style.density, m_style.borderWidth,
                pal.primary.r, pal.primary.g, pal.primary.b, pal.primary.a,
                pal.secondary.r, pal.secondary.g, pal.secondary.b, pal.secondary.a);
        }

        return std::format(
            "season       {}\n"
            "source       {}\n"
            "enabled      {}\n"
            "hemisphere   {}\n"
            "tracked      {}\n"
            "border tint  {}\n"
            "particles    {} (density {:.2f})\n"
            "intensity    {:.2f}\n"
            "primary      {:.2f},{:.2f},{:.2f},{:.2f}\n"
            "secondary    {:.2f},{:.2f},{:.2f},{:.2f}\n",
            seasonDisplay(m_season), src, m_globalEnabled ? "yes" : "no",
            hemisphereName(m_hemisphere), m_tracked.size(),
            m_style.enableBorder    ? "on" : "off",
            m_style.enableParticles ? "on" : "off", m_style.density,
            m_style.intensity,
            pal.primary.r, pal.primary.g, pal.primary.b, pal.primary.a,
            pal.secondary.r, pal.secondary.g, pal.secondary.b, pal.secondary.a);
    }

    // ------------------------------------------------------------------
    // notifications
    // ------------------------------------------------------------------

    void CManager::notifySeason(const char* reason) {
        if (!g_phandle) return;
        const SPalette pal = paletteFor(m_season);
        const std::string text =
            std::string{"Season: "} + seasonDisplay(m_season) +
            "  (" + reason + ")";
        HyprlandAPI::addNotificationV2(g_phandle, {
            {"text",  text},
            {"time",  uint64_t{2000}},
            {"color", pal.primary},
        });
    }

}
