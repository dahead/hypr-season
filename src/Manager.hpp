#pragma once
//
// Singleton orchestrator: holds plugin state, manages decorations,
// runs the once-per-frame particle simulation step, and owns the
// CHyprSignalListener handles.
//

#include <chrono>
#include <string>
#include <vector>

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/SharedDefs.hpp>
#include <hyprutils/signal/Listener.hpp>

#include "Decoration.hpp"
#include "Season.hpp"

namespace season {

    class CManager {
      public:
        struct STracked {
            PHLWINDOWREF       window;
            CSeasonDecoration* deco = nullptr;
        };

        void init();
        void exit();

        // event handlers
        void onWindowOpen(PHLWINDOW);
        void onWindowClose(PHLWINDOW);
        void onConfigReloaded();
        void onPreReload();
        void onPreRender(PHLMONITOR);

        // dispatcher entry points
        SDispatchResult dispatchSet(std::string args);
        SDispatchResult dispatchAuto(std::string args);
        SDispatchResult dispatchNext(std::string args);
        SDispatchResult dispatchPrev(std::string args);
        SDispatchResult dispatchToggle(std::string args);
        SDispatchResult dispatchCycle(std::string args); // alias of next

        // hyprctl handler
        std::string hyprctlStatus(eHyprCtlOutputFormat fmt, std::string args);

        // accessors
        ESeason     currentSeason()  const { return m_season; }
        bool        overrideActive() const { return m_haveOverride; }
        bool        enabled()        const { return m_globalEnabled; }
        EHemisphere hemisphere()     const { return m_hemisphere; }
        SDecoStyle  effectiveStyle() const;
        std::size_t trackedCount()   const { return m_tracked.size(); }

        // post a notification through the Hyprland API.
        void notifySeason(const char* reason);

      private:
        void readConfig();
        void recomputeAuto();
        void applySeasonToAll();
        void applyStyleToAll();
        void attachIfMissing(PHLWINDOW w);
        void detachIfPresent(PHLWINDOW w);
        void detachAll();
        void stepSimulation(double dt);

        std::vector<Hyprutils::Signal::CHyprSignalListener> m_listeners;
        std::vector<STracked>                               m_tracked;

        // resolved/effective state
        ESeason     m_season        = ESeason::Spring;
        bool        m_haveOverride  = false;
        bool        m_globalEnabled = true;

        // mirrored config
        EHemisphere m_hemisphere    = EHemisphere::North;
        SDecoStyle  m_style{};
        bool        m_globalTint   = false;
        bool        m_floatingOnly = false;
        bool        m_activeOnly   = false; // accepted but not yet enforced; reserved.

        // frame timing for particle stepping
        std::chrono::steady_clock::time_point m_lastFrame{};
        std::chrono::steady_clock::time_point m_lastStep{};
        bool                                  m_haveLastFrame = false;

        // recompute auto season at most once per real day
        int  m_lastCheckedDay   = -1;
        int  m_lastCheckedMonth = -1;
        int  m_lastCheckedYear  = -1;
    };

    CManager& manager();

}
